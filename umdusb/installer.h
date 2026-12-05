/*
 * installer: put umdusb.prx into flash0 and register it with ARK, or take it
 * out again. Used by the Memory Stick (EBOOT) version so nobody needs a
 * separate flash0 tool for the first install.
 */
#ifndef INSTALLER_H
#define INSTALLER_H

#define INSTALL_PRX     "flash0:/kd/umdusb.prx"
#define INSTALL_PLUGINS "flash0:/PLUGINS.TXT"
#define INSTALL_LINE    "vsh, flash0:/kd/umdusb.prx, on"

int installer_installed(void);                  /* 1 if INSTALL_PRX exists */
int installer_install(const char *src_prx);     /* 0 or negative error */
int installer_uninstall(void);

#endif
