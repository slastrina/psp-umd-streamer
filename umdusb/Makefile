# Build from the top-level Makefile, which puts the toolchain on PATH.
PSPDEV ?= $(HOME)/pspdev

TARGET = umdusb
OBJS = main.o psp_msc.o msc_scsi.o media.o vfat_core.o png_mini.o ui.o installer.o

BUILD_PRX = 1
PRX_EXPORTS = exports.exp

USE_KERNEL_LIBS = 1

INCDIR =
CFLAGS = -Os -G0 -Wall -fno-pic
VERSION ?= dev
CFLAGS += -DUMDUSB_VERSION='"$(VERSION)"'
# Headless build (phase 2 / no LCD): make HEADLESS=1
ifeq ($(HEADLESS),1)
CFLAGS += -DUMDUSB_NO_DISPLAY
else
LIBS += -lpspdebug -lpspdisplay_driver -lpspge_driver
endif
ASFLAGS = $(CFLAGS)

LIBDIR =
LDFLAGS = -nostartfiles
LIBS += -lpspsystemctrl_kernel -lpspusb -lpspusbstor -lpspusbbus_driver -lpspumd -lpsppower_driver
# Kernel-safe C library (vsnprintf, string functions); replaces old USE_KERNEL_LIBC.
LIBS += -lansic

PSPSDK = $(PSPDEV)/psp/sdk
include $(PSPSDK)/lib/build_prx.mak
