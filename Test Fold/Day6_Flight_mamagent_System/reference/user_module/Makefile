CC = gcc
CPPFLAGS = -I. -I../../inc
CFLAGS = -std=gnu11 -Wall -Wextra -Werror -g
FLIGHT_SOURCE = ../../src/flight.c
HEADERS = user.h $(wildcard ../../inc/*.h)
WRAP = -Wl,--wrap=malloc -Wl,--wrap=free

.PHONY: all run test asan clean
all: build/demo build/tests

build:
	mkdir -p build

build/demo: user.c example_main.c $(FLIGHT_SOURCE) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) user.c example_main.c $(FLIGHT_SOURCE) -o $@

build/tests: user.c tests.c $(FLIGHT_SOURCE) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) user.c tests.c $(FLIGHT_SOURCE) $(WRAP) -o $@

run: build/demo
	TZ=Asia/Singapore ./build/demo

test: build/tests
	TZ=Asia/Singapore ./build/tests

build/tests_asan: user.c tests.c $(FLIGHT_SOURCE) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer user.c tests.c $(FLIGHT_SOURCE) $(WRAP) -o $@

asan: build/tests_asan
	TZ=Asia/Singapore ./build/tests_asan

clean:
	rm -rf build
