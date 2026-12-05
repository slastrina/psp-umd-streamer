/*
 * Phase-1 launcher: a user-mode EBOOT that loads umdusb.prx into kernel
 * space through ARK's KUBridge, then stays alive (game mode must stay alive
 * or the kernel module is unloaded with it).
 *
 * Dev escape hatches back to the XMB (umdusb.prx draws over the HOME menu):
 *   - hold START + SELECT
 *   - HOME -> Quit (exit callback)
 * Exiting the game reboots the kernel, which also tears down umdusb.prx.
 */

#include <pspkernel.h>
#include <pspctrl.h>
#include <string.h>
#include <kubridge.h>

PSP_MODULE_INFO("UMDUSB Launcher", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);

static int exit_callback(int arg1, int arg2, void *common)
{
    (void)arg1; (void)arg2; (void)common;
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("umdusb_exit", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

int main(int argc, char *argv[])
{
    SceUID th = sceKernelCreateThread("umdusb_cb", callback_thread, 0x11, 0x1000, 0, NULL);
    if (th >= 0)
        sceKernelStartThread(th, 0, NULL);

    /* argv[0] = ".../PSP/GAME/UMDUSB/EBOOT.PBP" -> keep the directory part. */
    char dir[128] = "ms0:/PSP/GAME/UMDUSB/";
    if (argc > 0 && argv[0]) {
        const char *slash = strrchr(argv[0], '/');
        size_t n = slash ? (size_t)(slash - argv[0] + 1) : 0;
        if (n > 0 && n < sizeof(dir)) {
            memcpy(dir, argv[0], n);
            dir[n] = '\0';
        }
    }

    char prx[160];
    strcpy(prx, dir);
    strcat(prx, "umdusb.prx");

    SceUID mod = kuKernelLoadModule(prx, 0, NULL);
    if (mod >= 0)
        sceKernelStartModule(mod, strlen(dir) + 1, dir, NULL, NULL);

    /* umdusb.prx owns the screen. Poll for the START+SELECT escape combo. */
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    SceCtrlData pad;
    for (;;) {
        sceCtrlPeekBufferPositive(&pad, 1);
        if ((pad.Buttons & (PSP_CTRL_START | PSP_CTRL_SELECT)) ==
            (PSP_CTRL_START | PSP_CTRL_SELECT))
            sceKernelExitGame();
        sceKernelDelayThread(100 * 1000);
    }
    return 0;
}
