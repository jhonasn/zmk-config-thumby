BOARD ?= nice_nano_v2
SHIELD ?= thumby

BUILD_DIR := build
CONFIG_DIR := $(CURDIR)/config

.PHONY: flash send build clean firmware pristine source complete

build:
	west build -s zmk/app \
		-b $(BOARD) \
		-d $(BUILD_DIR) \
		-- \
		-DZMK_CONFIG="$(CONFIG_DIR)" \
		-DSHIELD=$(SHIELD) \
		-DZMK_EXTRA_MODULES="$(CURDIR)"

debug:
	west build -s zmk/app \
		-b $(BOARD) \
		-d $(BUILD_DIR) \
		-S zmk-usb-logging \
		-- \
		-DZMK_CONFIG="$(CONFIG_DIR)" \
		-DSHIELD=$(SHIELD) \
		-DZMK_EXTRA_MODULES="$(CURDIR)"

send:
	cp build/zephyr/zmk.uf2 /run/media/**/NICENANO/

flash: build send

pristine:
	west build -t pristine -d $(BUILD_DIR)

clean: pristine
	rm -f thumby.uf2

source:
	mv ~/Projects/zmk-config-thumby/build ~/Projects/zmk/
	mv ~/Projects/zmk-config-thumby/modules ~/Projects/zmk/
	mv ~/Projects/zmk-config-thumby/zephyr ~/Projects/zmk/
	mv ~/Projects/zmk-config-thumby/zmk ~/Projects/zmk/
	mv ~/Projects/zmk-config-thumby/zmk-unicode ~/Projects/zmk/

complete:
	mv ~/Projects/zmk/build/ ~/Projects/zmk-config-thumby/
	mv ~/Projects/zmk/modules/ ~/Projects/zmk-config-thumby/
	mv ~/Projects/zmk/zephyr/ ~/Projects/zmk-config-thumby/
	mv ~/Projects/zmk/zmk/ ~/Projects/zmk-config-thumby/
	mv ~/Projects/zmk/zmk-unicode/ ~/Projects/zmk-config-thumby/
