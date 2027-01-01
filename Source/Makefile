SRC = vm.c core/CPU.c core/MMU.c core/cp15.c core/icache.c core/mem.c
HDR = $(wildcard *.h) $(wildcard core/*.h)
FLAGS = -std=gnu11 -O3 -fwrapv -fno-strict-aliasing
all: vm WinCE.tns
vm: $(SRC) $(HDR)
	$(CC) $(FLAGS) -flto $(SRC) -lz -o $@
WinCE.elf: $(SRC) $(HDR)
	nspire-gcc -flto -marm $(FLAGS) $(SRC) -lz -o $@
WinCE.tns: WinCE.elf
	genzehn --input $< --output $@.zehn --name "WinCE"
	make-prg $@.zehn $@
