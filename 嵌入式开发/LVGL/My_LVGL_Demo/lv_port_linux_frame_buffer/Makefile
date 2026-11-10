# RK3568 / LVGL 8.2 framebuffer build.
.DEFAULT_GOAL := all

CROSS_COMPILE ?= aarch64-linux-gnu-
# GNU Make defines CC=cc internally, so CC ?= ... does not select a cross compiler.
ifneq ($(filter default undefined,$(origin CC)),)
CC := $(CROSS_COMPILE)gcc
endif

# Use relative paths: the project directory may contain spaces.
LVGL_DIR_NAME ?= lvgl
LVGL_DIR ?= .
BUILD_DIR := build
BIN := demo

CFLAGS ?= -O2 -g0
CFLAGS += -fno-strict-aliasing -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
CPPFLAGS += -I. -DLV_CONF_INCLUDE_SIMPLE -DLV_DRV_CONF_INCLUDE_SIMPLE
# The board uses an older Buildroot libc. Avoid host libc version dependencies.
LDFLAGS ?= -static
LDLIBS += -lm

ifeq ($(wildcard lvgl/lvgl.mk),)
$(error Missing lvgl sources: populate the lvgl directory with LVGL 8.2)
endif
ifeq ($(wildcard lv_drivers/lv_drivers.mk),)
$(error Missing lv_drivers sources: populate lv_drivers with the matching 8.2 drivers)
endif

include $(LVGL_DIR)/lvgl/lvgl.mk
include $(LVGL_DIR)/lv_drivers/lv_drivers.mk

CSRCS += main.c mouse_cursor_icon.c $(wildcard ui/*.c)
CSRCS := $(sort $(patsubst ./%,%,$(CSRCS)))
# Demos and examples are disabled in lv_conf.h; keep them out of the build.
CSRCS := $(filter-out lvgl/demos/%,$(CSRCS))
CSRCS := $(filter-out lvgl/examples/%,$(CSRCS))
ASRCS := $(sort $(patsubst ./%,%,$(ASRCS)))
OBJS := $(addprefix $(BUILD_DIR)/,$(CSRCS:.c=.o) $(ASRCS:.S=.o))
DEPS := $(OBJS:.o=.d)

.PHONY: all default clean
all: $(BIN)
default: all

$(BIN): $(OBJS)
	@echo "LD $@"
	@$(CC) $(LDFLAGS) -o "$@" $(OBJS) $(LDLIBS)

$(BUILD_DIR)/%.o: %.c Makefile
	@mkdir -p "$(@D)"
	@echo "CC $<"
	@$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c "$<" -o "$@"

$(BUILD_DIR)/%.o: %.S Makefile
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c "$<" -o "$@"

-include $(DEPS)

clean:
	rm -rf -- "$(BUILD_DIR)" "$(BIN)"
