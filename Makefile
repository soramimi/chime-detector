
NAME=chime-detector

PICO_SDK_PATH ?= $(HOME)/pico/pico-sdk
PICO ?= $(shell ./findpico.rb)

all:
	-mkdir build
	cd build; NAME=$(NAME) PICO_SDK_PATH=$(PICO_SDK_PATH) cmake ..; make

pico_w:
	NAME=blink cmake -S . -B build/pico_w -DPICO_BOARD=pico_w -DPICO_SDK_PATH="$(PICO_SDK_PATH)"
	NAME=blink cmake --build build/pico_w

pico2:
	-mkdir build
	cd build; NAME=$(NAME) PICO_SDK_PATH=$(PICO_SDK_PATH) cmake .. -DPICO_PLATFORM=rp2350 -DPICO_BOARD=pico2 ; make

run:
	sudo cp build/$(NAME).uf2 /mnt/pico
	sudo sync

clean:
	rm -fr build

mnt:
	-mkdir -p /mnt/pico
	-sudo ln -s /dev/disk/by-path/$(PICO) /dev/pico
	sudo mount /dev/pico /mnt/pico
	ls /mnt/pico

usb:
	ls -l /dev/disk/by-path/ | grep -e "pci-.*-usb-.*-scsi-.*-part1"

config_w:
	python3 tools/configure.py build/pico_w/blink.uf2 --output firmware.uf2

run_w:
	sudo cp firmware.uf2 /mnt/pico
	sudo sync
