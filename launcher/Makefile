# Build from the top-level Makefile, which puts the toolchain on PATH.
PSPDEV ?= $(HOME)/pspdev

TARGET = launcher
OBJS = main.o

CFLAGS = -Os -G0 -Wall
ASFLAGS = $(CFLAGS)

# KUBridge comes from psp-cfw-sdk (https://github.com/pspdev/psp-cfw-sdk)
LIBS = -lpspkubridge

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = UMD-USB Bridge

PSPSDK = $(PSPDEV)/psp/sdk
include $(PSPSDK)/lib/build.mak
