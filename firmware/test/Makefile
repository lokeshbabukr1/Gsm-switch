# PC simulation tests: real firmware sources + test/sim.c (HAL + fake A7670C)
CC ?= cc
CFLAGS = -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -DHOST_TEST -I. -I../src -fsanitize=address,undefined
SRC = ../src/main.c ../src/app.c ../src/at.c ../src/modem.c ../src/proto.c ../src/store.c ../src/util.c sim.c test_main.c

sim_test: $(SRC) ../src/*.h sim.h test_secrets.h test_ca_cert.h
	$(CC) $(CFLAGS) -o $@ $(SRC)

run: sim_test
	./sim_test

clean:
	rm -f sim_test
.PHONY: run clean
