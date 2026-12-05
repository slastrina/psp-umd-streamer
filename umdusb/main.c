/*
 * umdusb.prx: kernel module that turns the PSP into a USB drive for its UMD.
 *
 * USB: our own mass-storage device (psp_msc, Bulk-Only Transport on the USB
 * bus driver) connects once and stays connected. Media come and go like a
 * card reader: insert a UMD and the host sees a read-only FAT volume built by
 * vfat_core (UMD9660.ISO + EXTRAS/ with metadata.json and artwork); eject it
 * and the host sees "no medium". No Memory Stick is involved.
 *
 * Two ways to start:
 *   - Launcher: the EBOOT in launcher/ loads us in game mode (development).
 *   - Plugin:   ARK loads us at boot from PLUGINS.TXT (ms0:/SEPLUGINS or
 *               flash0:/), runlevel "vsh". We stop the XMB (vsh_module) from
 *               starting and run headless.
 *
 * Buttons in plugin mode (all optional; the device works with none):
 *   ESCAPE_BUTTON held at power-on -> do nothing, normal XMB boots
 *   UPDATE_BUTTON held at power-on -> start in update mode
 *   UPDATE_BUTTON pressed          -> cycle: bridge -> Memory Stick (if
 *                                     inserted) -> flash0..3 -> bridge
 *   SELECT                         -> show/hide diagnostics
 * Update mode exposes the Memory Stick (via Sony's own USB storage driver)
 * or an internal flash partition read-write; power cycle after changes.
 */

#include <pspkernel.h>
#include <pspsdk.h>
#include <pspumd.h>
#include <pspusb.h>
#include <pspusbstor.h>
#include <pspctrl.h>
#include <pspinit.h>
#include <psppower.h>
#include <systemctrl.h>
#include <string.h>
#include <stdio.h>

#include "psp_msc.h"
#include "media.h"
#include "vfat_core.h"
#include "ui.h"
#include "installer.h"

PSP_MODULE_INFO("UMDUSB", PSP_MODULE_KERNEL, 1, 0);

#define POLL_US              250 * 1000
#define UMD_READY_TIMEOUT_US 20 * 1000 * 1000
#define ERR_ALREADY_LOADED   0x80020139     /* SCE_KERNEL_ERROR_EXCLUSIVE_LOAD */
#define SONY_STOR_PID        0x1C8

#define UPDATE_BUTTON        PSP_CTRL_HOME  /* tentative: the one button kept on the board */
#define ESCAPE_BUTTON        PSP_CTRL_LTRIGGER

static int g_plugin_mode;   /* loaded by ARK at boot instead of the launcher */
static int g_start_update;  /* UPDATE_BUTTON held at power-on */
static char g_basedir[128]; /* launcher: folder holding our EBOOT and umdusb.prx */

/* State + formatted detail line on the status screen (no-op when headless). */
#define uif(st, ...) do { char _b[64]; snprintf(_b, sizeof(_b), __VA_ARGS__); ui_state(st, _b); } while (0)

/* ----------------------------------------------------------------- modules */

static int load_start(const char *path)
{
    SceUID id = sceKernelLoadModule(path, 0, NULL);
    if (id == (SceUID)ERR_ALREADY_LOADED)
        return 0;
    if (id < 0)
        return id;
    int st;
    int ret = sceKernelStartModule(id, 0, NULL, &st, NULL);
    return ret < 0 ? ret : 0;
}

/* Sony's USB storage stack: only used for Memory Stick update mode, so a
 * failure to load just disables that mode. */
static int g_have_sony_stor;

static void load_modules(void)
{
    static const char *mods[] = {
        "flash0:/kd/semawm.prx",
        "flash0:/kd/usbstor.prx",
        "flash0:/kd/usbstormgr.prx",
        "flash0:/kd/usbstorms.prx",
    };
    g_have_sony_stor = 1;
    for (unsigned i = 0; i < sizeof(mods) / sizeof(mods[0]); i++)
        if (load_start(mods[i]) < 0)
            g_have_sony_stor = 0;
}

/* ---------------------------------------------------------------- UMD side */

static int disc_present(void)
{
    return (sceUmdGetDriveStat() & PSP_UMD_PRESENT) != 0;
}

static int disc_mount(void)
{
    int r = sceUmdActivate(1, "disc0:");
    if (r < 0)
        return r;
    r = sceUmdWaitDriveStatWithTimer(PSP_UMD_READY, UMD_READY_TIMEOUT_US);
    if (r < 0) {
        sceUmdDeactivate(1, "disc0:");
        return r;
    }
    return 0;
}

static void disc_unmount(void)
{
    sceUmdDeactivate(1, "disc0:");
}

/* ---------------------------------------------------------------- USB side */

static int g_usb_sony;      /* Sony's USBStor_Driver active instead of ours */

static int usb_init(void)
{
    int r = msc_register();
    if (r < 0)
        return r;
    sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0);
    if ((r = sceUsbStart(MSC_DRIVER_NAME, 0, 0)) < 0)
        return r;
    return sceUsbActivate(MSC_PID);
}

/* Memory Stick update mode: hand the bus to Sony's storage driver. */
static int usb_use_sony(void)
{
    if (g_usb_sony)
        return 0;
    sceUsbDeactivate(MSC_PID);
    sceUsbStop(MSC_DRIVER_NAME, 0, 0);
    int r = sceUsbStart(PSP_USBSTOR_DRIVERNAME, 0, 0);
    if (r >= 0)
        r = sceUsbActivate(SONY_STOR_PID);
    if (r < 0) {                                       /* back to ours */
        sceUsbStop(PSP_USBSTOR_DRIVERNAME, 0, 0);
        sceUsbStart(MSC_DRIVER_NAME, 0, 0);
        sceUsbActivate(MSC_PID);
        return r;
    }
    g_usb_sony = 1;
    return 0;
}

static void usb_use_ours(void)
{
    if (!g_usb_sony)
        return;
    sceUsbDeactivate(SONY_STOR_PID);
    sceUsbStop(PSP_USBSTOR_DRIVERNAME, 0, 0);
    sceUsbStart(MSC_DRIVER_NAME, 0, 0);
    sceUsbActivate(MSC_PID);
    g_usb_sony = 0;
}

static u32 buttons(void)
{
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    sceCtrlPeekBufferPositive(&pad, 1);
    return pad.Buttons;
}

/* ------------------------------------------------------------ update mode */

/* Targets in HOME order: TGT_MS (if a stick is in), then flash0-3. */
#define TGT_MS    (-1)
#define TGT_START (-2)
static int g_target = TGT_START;

static int next_target(int from)
{
    if (from == TGT_START && g_have_sony_stor && media_ms_present())
        return TGT_MS;
    for (int p = (from < 0 ? 0 : from + 1); p < 4; p++)
        if (media_flash_available(p))
            return p;
    return TGT_START;
}

static int enter_target(int t)
{
    ui_clear_art();
    g_target = t;
    int r = t == TGT_MS ? usb_use_sony() : media_flash_attach(t);
    if (r < 0) {
        if (t == TGT_MS) uif(UI_BAD, "Memory Stick failed: %08X", r);
        else             uif(UI_BAD, "flash%d failed: %08X", t, r);
        g_target = TGT_START;
        return r;
    }
    ui_set_flash(t);
    if (t == TGT_MS) ui_state(UI_UPDATE, "Memory Stick is on USB. Eject it there before switching.");
    else             uif(UI_UPDATE, "flash%d is on USB. Eject it there before switching.", t);
    return 0;
}

static void leave_target(void)
{
    if (g_target == TGT_MS)
        usb_use_ours();
    else
        media_detach();                        /* reassigns flashN: */
    g_target = TGT_START;
}

/* --------------------------------------------------- flash0 installer */

/* Launcher only: hold TRIANGLE 3 s to install to flash0, SQUARE 3 s to
 * uninstall. Holding (not pressing) keeps it from happening by accident. */
#define HOLD_US 3000000

static void installer_buttons(u32 now)
{
    static u32 since, which;
    static int done;
    u32 btn = (now & PSP_CTRL_TRIANGLE) ? PSP_CTRL_TRIANGLE
            : (now & PSP_CTRL_SQUARE)   ? PSP_CTRL_SQUARE : 0;
    if (!btn || btn != which) {
        if (which && !done)
            ui_note(installer_installed() ? "Installed in flash0" : NULL);
        which = btn;
        since = sceKernelGetSystemTimeLow();
        done = 0;
        return;
    }
    if (done)
        return;
    u32 held = sceKernelGetSystemTimeLow() - since;
    int install = btn == PSP_CTRL_TRIANGLE;
    if (held < HOLD_US) {
        char m[64];
        snprintf(m, sizeof(m), "Keep holding to %s flash0... %u",
                 install ? "install to" : "remove from", (unsigned)((HOLD_US - held) / 1000000 + 1));
        ui_note(m);
        return;
    }
    done = 1;
    ui_note(install ? "Installing to flash0..." : "Removing from flash0...");
    char src[160];
    snprintf(src, sizeof(src), "%sumdusb.prx", g_basedir);
    int r = install ? installer_install(src) : installer_uninstall();
    char m[64];
    if (r < 0)
        snprintf(m, sizeof(m), "%s failed: %08X", install ? "Install" : "Removal", (unsigned)r);
    else
        snprintf(m, sizeof(m), install ? "Installed. Reboot to start straight into it."
                                       : "Removed from flash0. Reboot.");
    ui_note(m);
}

/* -------------------------------------------------------------- main loop */

enum { ST_NO_DISC, ST_READY, ST_BAD_DISC, ST_UPDATE };

static int main_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;

    if (g_plugin_mode)
        sceKernelDelayThread(1000 * 1000);   /* let the boot sequence finish */

    ui_init(g_plugin_mode);
    ui_state(UI_STARTING, "Starting USB...");

    load_modules();
    media_init();
    int r = usb_init();
    if (r < 0) {
        uif(UI_FATAL, "USB driver failed to start: %08X", r);
        sceKernelSleepThread();
        return 0;
    }

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

    int state = ST_NO_DISC;
    ui_state(UI_NO_DISC, NULL);
    if (g_start_update) {
        int t = next_target(TGT_START);
        if (t != TGT_START && enter_target(t) == 0)
            state = ST_UPDATE;
    }

    u32 prev = buttons();
    for (;;) {
        u32 now = buttons();
        int update_pressed = g_plugin_mode && (now & ~prev & UPDATE_BUTTON);
        if (!g_plugin_mode)
            installer_buttons(now);
        if ((now & ~prev & PSP_CTRL_SELECT) && !(now & PSP_CTRL_START))
            ui_toggle_debug();
        prev = now;

        if (update_pressed) {
            int from = state == ST_UPDATE ? g_target : TGT_START;
            if (state == ST_UPDATE) {
                leave_target();
            } else if (state == ST_READY) {
                media_detach();
                disc_unmount();
            } else if (state == ST_BAD_DISC) {
                disc_unmount();
            }
            int t = next_target(from);
            if (t != TGT_START && enter_target(t) == 0) {
                state = ST_UPDATE;
            } else {
                state = ST_NO_DISC;
                ui_state(UI_NO_DISC, from == TGT_START ? NULL : "Left update mode");
            }
        }

        int present = state != ST_UPDATE && disc_present();

        if (state == ST_NO_DISC && present) {
            ui_state(UI_SPINNING, "Spinning up...");
            if ((r = disc_mount()) < 0) {
                uif(UI_BAD, "Disc not readable (%08X). Eject to retry.", r);
                state = ST_BAD_DISC;
            } else {
                ui_load_art();
                if ((r = media_umd_attach()) < 0) {
                    uif(UI_BAD, "Couldn't read the disc (%08X). Eject to retry.", r);
                    ui_clear_art();
                    disc_unmount();
                    state = ST_BAD_DISC;
                } else {
                    state = ST_READY;
                    ui_state(UI_READY, "Shared over USB as a drive");
                }
            }
        } else if (state == ST_READY && !present) {
            media_detach();
            disc_unmount();
            ui_clear_art();
            state = ST_NO_DISC;
            ui_state(UI_NO_DISC, "Disc removed");
        } else if (state == ST_BAD_DISC && !present) {
            state = ST_NO_DISC;
            ui_clear_art();
            ui_state(UI_NO_DISC, NULL);
        }

        /* Keep the screen on and the PSP awake: with no XMB running, nothing
         * else resets the idle timers, and this runs on USB power anyway. */
        scePowerTick(PSP_POWER_TICK_ALL);

        ui_tick();
        {
            char d1[96], d2[96];
            msc_debug(d1, d2, sizeof(d1));
            ui_debug(d1, d2);
        }

        sceKernelDelayThread(POLL_US);
    }
    return 0;
}

/* ------------------------------------------------------ plugin plumbing */

static STMOD_HANDLER g_prev_handler;

/* Stop the XMB: neuter vsh_module's entry point (same trick ARK uses for its
 * launcher mode), so the system boots into us alone. */
static int on_module_start(SceModule *mod)
{
    if (strcmp(mod->modname, "vsh_module") == 0) {
        u32 *entry = (u32 *)mod->entry_addr;
        entry[0] = 0x03E00008;   /* jr   $ra        */
        entry[1] = 0x00001021;   /* move $v0, $zero */
        sctrlFlushCache();
    }
    return g_prev_handler ? g_prev_handler(mod) : 0;
}

int module_start(SceSize args, void *argp)
{
    /* The launcher passes the folder it was started from. */
    if (args > 0 && args < sizeof(g_basedir) && argp) {
        memcpy(g_basedir, argp, args);
        g_basedir[sizeof(g_basedir) - 1] = 0;
    } else {
        strcpy(g_basedir, "ms0:/PSP/GAME/UMDUSB/");
    }

    if (sceKernelInitKeyConfig() == PSP_INIT_KEYCONFIG_VSH) {
        /* Loaded by ARK at boot. */
        u32 b = buttons();
        if (b & ESCAPE_BUTTON)
            return 0;                        /* escape hatch: normal XMB */
        g_plugin_mode = 1;
        g_start_update = (b & UPDATE_BUTTON) != 0;
        g_prev_handler = sctrlHENSetStartModuleHandler(on_module_start);
    }

    SceUID th = sceKernelCreateThread("umdusb_main", main_thread, 0x20, 0x4000, 0, NULL);
    if (th >= 0)
        sceKernelStartThread(th, 0, NULL);
    return 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args; (void)argp;
    return 0;
}
