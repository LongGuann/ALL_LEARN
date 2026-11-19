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
BUILD_DIR ?= build
BIN ?= demo
HOST ?= 0

# 自动收集 ui/ 及任意层级子目录，不依赖导出的 filelist.txt 或 CMakeLists.txt。
UI_DIR := ui
UI_DIRS := $(sort $(shell find $(UI_DIR) -type d))
UI_SRCS := $(sort $(shell find $(UI_DIR) -type f -name '*.c'))
APP_DIRS := $(sort $(shell find app -type d))
APP_SRCS := $(sort $(shell find app -type f -name '*.c'))

CFLAGS ?= -O2 -g0
CFLAGS += -fno-strict-aliasing -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
CPPFLAGS += -I. $(addprefix -I,$(UI_DIRS) $(APP_DIRS)) -DLV_CONF_INCLUDE_SIMPLE -DLV_DRV_CONF_INCLUDE_SIMPLE
# The board uses an older Buildroot libc. Avoid host libc version dependencies.
LDFLAGS ?= -static
LDLIBS += -lm -pthread
ifeq ($(HOST),1)
ENTRY_SRC := tools/simulator.c
LDLIBS += -lX11
else
ENTRY_SRC := main.c
endif

ifeq ($(wildcard lvgl/lvgl.mk),)
$(error Missing lvgl sources: populate the lvgl directory with LVGL 8.2)
endif
ifeq ($(wildcard lv_drivers/lv_drivers.mk),)
$(error Missing lv_drivers sources: populate lv_drivers with the matching 8.2 drivers)
endif

include $(LVGL_DIR)/lvgl/lvgl.mk
include $(LVGL_DIR)/lv_drivers/lv_drivers.mk

# 界面、组件、事件、图片和字体只要导出为 .c，就会自动编译并链接。
# .h 通过 -MMD -MP 记录依赖；工程元数据和原始图片不作为 C 源码编译。
CSRCS += $(ENTRY_SRC) mouse_cursor_icon.c $(UI_SRCS) $(APP_SRCS)
# 只为 UI 源码加载版本兼容头，重新导出时无需修改生成文件。
$(addprefix $(BUILD_DIR)/,$(UI_SRCS:.c=.o)): CPPFLAGS += -include squareline_compat.h
CSRCS := $(sort $(patsubst ./%,%,$(CSRCS)))
# Demos and examples are disabled in lv_conf.h; keep them out of the build.
CSRCS := $(filter-out lvgl/demos/%,$(CSRCS))
CSRCS := $(filter-out lvgl/examples/%,$(CSRCS))
ASRCS := $(sort $(patsubst ./%,%,$(ASRCS)))
OBJS := $(addprefix $(BUILD_DIR)/,$(CSRCS:.c=.o) $(ASRCS:.S=.o))
DEPS := $(OBJS:.o=.d)

.PHONY: all default clean print-ui simulator preview check check-backend fonts
all: $(BIN)
default: all

# 查看本次 make 自动识别到的全部 UI 源文件。
print-ui:
	@printf '%s\n' $(UI_SRCS)

# Host and ARM objects are isolated; never reuse cross-compiler object files.
simulator:
	@$(MAKE) HOST=1 CC=gcc BUILD_DIR=build-host BIN=ink-simulator LDFLAGS= all

preview: simulator
	@./ink-simulator --render previews
	@python3 tools/contact_sheet.py

check: simulator
	@./ink-simulator --self-test

check-backend: simulator
	@python3 backend/test_backend.py

fonts:
	@python3 tools/build_fonts.py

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
