KDIR          ?= /lib/modules/$(shell uname -r)/build
OVERLAY_DIR   := $(CURDIR)/../overlay
DTS           := $(wildcard $(OVERLAY_DIR)/*.dts)
DTBO          := $(DTS:.dts=.dtbo)
BOOT_OVERLAYS ?= /boot/firmware/overlays

.PHONY: all modules dtbo overlay-install clean

all: modules dtbo

modules:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

dtbo: $(DTBO)

%.dtbo: %.dts
	dtc -@ -Wno-unit_address_vs_reg -I dts -O dtb -o $@ $<

overlay-install: dtbo
	sudo cp $(DTBO) $(BOOT_OVERLAYS)/

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
	rm -f $(DTBO)