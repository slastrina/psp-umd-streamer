PSPDEV ?= $(HOME)/pspdev
export PSPDEV
export PATH := $(PSPDEV)/bin:$(PATH)

DIST = dist/PSP/GAME/UMDUSB
# Shown on the status screen. CI passes the tag; locally use git describe.
VERSION ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo dev)
export VERSION

all:
	$(MAKE) -C umdusb
	$(MAKE) -C launcher
	mkdir -p $(DIST)
	cp launcher/EBOOT.PBP umdusb/umdusb.prx $(DIST)/
	@echo "Copy dist/PSP to the Memory Stick root."

test:
	mkdir -p test/build
	test/run.sh
	cc -std=c99 -Wall -Wextra -O2 -o test/build/host_scsi test/host_scsi.c umdusb/msc_scsi.c && test/build/host_scsi
	test/png_test.sh

# Release zip: launcher build, flash0 install files, headless module.
package:
	scripts/package.sh $(VERSION)

preview:
	test/ui_preview.sh $(DISC)

clean:
	$(MAKE) -C umdusb clean
	$(MAKE) -C launcher clean
	rm -rf dist

.PHONY: all clean test preview package
