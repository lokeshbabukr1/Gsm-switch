# GSM Switch Rev D.6 firmware - CH32V003F4P6
#   make            build build/gsm_switch_d6.bin / .hex / .elf
#   make test       run the PC simulator tests (no hardware needed)
#   make flash      program with a WCH-LinkE (needs minichlink in PATH)
# Toolchain: clang + ld.lld (LLVM 15+). Register headers: ch32fun (cloned into ./ch32fun).

CH32FUN_REPO = https://github.com/cnlohr/ch32fun.git
CH32FUN_REV  = 7aa092b39a60824f7926e0b2a02f4453c1709628
CH32FUN     ?= ch32fun/ch32fun

CC      = clang
OBJCOPY = llvm-objcopy
SIZE    = llvm-size
ARCH    = --target=riscv32-unknown-elf -march=rv32ec -mabi=ilp32e
CFLAGS  = $(ARCH) -Oz -std=gnu11 -Wall -Wextra -Wno-unused-parameter -ffreestanding -fno-builtin \
          -nostdlib -ffunction-sections -fdata-sections -fno-common \
          -Isrc -Isrc/libc_min -I$(CH32FUN)
LDFLAGS = $(ARCH) -nostdlib -fuse-ld=lld -Wl,-T,src/link.ld -Wl,--gc-sections -Wl,--relax-gp -Wl,-Map,build/gsm_switch_d6.map
LIBGCC  = $(CH32FUN)/../misc/libgcc.a

SRC = src/main.c src/app.c src/at.c src/modem.c src/proto.c src/store.c src/util.c src/hal_ch32v003.c
OBJ = $(SRC:src/%.c=build/%.o) build/startup.o

all: build/gsm_switch_d6.bin

$(CH32FUN)/ch32fun.h:
	rm -rf ch32fun && mkdir ch32fun && cd ch32fun && git init -q && \
	  git fetch -q --depth 1 $(CH32FUN_REPO) $(CH32FUN_REV) && git checkout -q FETCH_HEAD

src/secrets.h:
	@echo "src/secrets.h missing - copy src/secrets.example.h to src/secrets.h and fill it in"; exit 1

build/%.o: src/%.c src/*.h src/secrets.h $(CH32FUN)/ch32fun.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/startup.o: src/startup.S
	@mkdir -p build
	$(CC) $(ARCH) -c $< -o $@

build/gsm_switch_d6.elf: $(OBJ) src/link.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(LIBGCC)
	$(SIZE) -A $@ | grep -E "^\.(init|text|data|bss)"

build/gsm_switch_d6.bin: build/gsm_switch_d6.elf
	$(OBJCOPY) -O binary $< $@
	$(OBJCOPY) -O ihex $< build/gsm_switch_d6.hex
	@python3 tools/report_size.py $< || true

test:
	$(MAKE) -C test run

flash: build/gsm_switch_d6.bin
	minichlink -w $< flash -b

clean:
	rm -rf build
	-$(MAKE) -C test clean

.PHONY: all test flash clean
