/*
 * ui: status screen. XMB-style: the disc's PIC1 dimmed as the backdrop, its
 * ICON0 with title/ID/region/size, a status bar (mode + USB state), a state
 * panel with live throughput, and a hint bar. Compiled out in HEADLESS builds.
 */
#ifndef UI_H
#define UI_H

enum ui_state {
    UI_STARTING,     /* loading modules */
    UI_NO_DISC,      /* waiting for a UMD */
    UI_SPINNING,     /* disc inserted, spinning up / reading */
    UI_READY,        /* disc exposed over USB */
    UI_BAD,          /* disc unreadable / attach failed */
    UI_UPDATE,       /* flash0 exposed read-write */
    UI_FATAL,        /* can't continue */
};

#ifndef UMDUSB_NO_DISPLAY
void ui_init(int plugin_mode);
void ui_state(enum ui_state st, const char *detail);   /* detail may be NULL */
void ui_load_art(void);    /* disc0: is mounted: read ICON0/PIC1, rebuild backdrop */
void ui_clear_art(void);
void ui_tick(void);        /* call every loop: status bar + throughput */
void ui_debug(const char *l1, const char *l2);   /* diagnostics lines above the hint bar */
void ui_toggle_debug(void);  /* show/hide them (SELECT) */
void ui_set_flash(int part); /* which flash partition update mode shows */
void ui_note(const char *detail);  /* replace the state panel's detail line */
#else
static inline void ui_init(int p) { (void)p; }
static inline void ui_state(enum ui_state s, const char *d) { (void)s; (void)d; }
static inline void ui_load_art(void) { }
static inline void ui_clear_art(void) { }
static inline void ui_tick(void) { }
static inline void ui_debug(const char *a, const char *b) { (void)a; (void)b; }
static inline void ui_toggle_debug(void) { }
static inline void ui_set_flash(int p) { (void)p; }
static inline void ui_note(const char *d) { (void)d; }
#endif

#endif
