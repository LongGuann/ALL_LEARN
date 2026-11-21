.DEFAULT_GOAL := all

CC := gcc
CPPFLAGS := -I.
CFLAGS := -Wall -Wextra -g
LDFLAGS := 
LDLIBS :=

TARGET := build/hello
SRCS := main.c add.c
OBJS := $(patsubst %.c,build/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(OBJS) Makefile
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@

build/%.o: %.c Makefile | build
	$(CC) $(CPPFLAGS) -MMD -MP -c $< -o $@

build:
	mkdir -p $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build

-include $(DEPS)


