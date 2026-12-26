# make STOCK=/path/to/DT71APP115.hex   -> DT71E4.HEX
CROSS ?= arm-none-eabi-
CFLAGS = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Os -Wall -Wdouble-promotion \
         -ffreestanding -fno-tree-loop-distribute-patterns -nostdlib
STOCK ?= DT71APP115.hex

DT71E4.HEX: esr.bin build.py
	python3 build.py "$(STOCK)" esr.bin $@
esr.bin: esr.c esr.ld
	$(CROSS)gcc $(CFLAGS) -T esr.ld -Wl,-e,esr_hook -o esr.elf esr.c -lgcc
	$(CROSS)objcopy -O binary esr.elf $@
nomount: nomount.swift
	swiftc -O $< -o $@
sim: sim.c esr.c
	cc -O2 -Wall -I. sim.c -o $@ -lm
test: sim
	@for i in 0 1 2 3 4 5 6 7; do ./sim $$i > sim$$i.log & done; wait; cat sim?.log; ! grep -h '^problems' sim?.log | grep -v ': 0$$'
clean:
	rm -f esr.elf esr.bin sim sim?.log nomount DT71E4.HEX
.PHONY: test clean
