# =============================================================================
# LVGL PC 模拟器 Makefile —— 逐行注释版
#
# 来源：LVGL 官方 PC 模拟工程（lv_port_pc_* / lv_sim_* 一类）
# 作用：把 lvgl 源码、lv_drivers 驱动、鼠标图标和 main.c 编译、链接成 demo。
#
# 使用方法：把本文件放到工程根目录并命名为 Makefile，然后在该目录执行
#     make           编译并链接
#     make clean     删除编译产物
#     若保留本文件名：make -f LVGL_Makefile_注释版.mk
#
# 全文分五段：
#   1. 编译器与路径变量
#   2. 编译 / 链接选项
#   3. 源文件清单（由 lvgl.mk、lv_drivers.mk 填充）
#   4. 源文件名 -> 目标文件名（.c -> .o）
#   5. 构建规则：all / %.o / default / clean
#
# 另外：原文件的 CFLAGS 把同一组选项重复写了两遍（重复开关以最后出现的为准，
# 效果完全相同）。本注释版合并为一份，编译行为不变。
# =============================================================================


# -----------------------------------------------------------------------------
# 1. 编译器与路径
# -----------------------------------------------------------------------------

# 使用的 C 编译器。?= 表示“变量尚未定义时才赋值”：
# 环境变量里设置了 CC，或命令行写了 make CC=clang，都以外部值为准。
# 注意：make 内置了默认值 CC = cc，所以这里的 ?= 实际不会生效，编译用的是 cc
# （实测链接命令显示的就是 cc）。cc 通常是 gcc 的软链接，效果一样；
# 想强制指定就改成 CC = gcc，或执行 make CC=gcc。
CC ?= gcc

# lvgl 源码目录的名字，默认 lvgl。
# 本意是支持把 lvgl 目录改名，但下面 include 处又写死了 lvgl/（见该处注释），
# 所以这个变量实际没有参与路径拼接，属于原文件的遗留不一致。
LVGL_DIR_NAME ?= lvgl

# 工程根目录，这里取“执行 make 时所在的目录”。
# ${shell pwd}：make 的 shell 函数，调用 shell 执行 pwd，把输出替换到这里。
# ${...} 和 $(...) 在 make 里等价，都是引用变量/调用函数。
# 注意：必须在工程根目录执行 make，否则 LVGL_DIR 指向别处，所有源码路径都会错。
# 更可靠、也不启动子进程的写法是 make 内置变量 $(CURDIR)。
LVGL_DIR ?= ${shell pwd}


# -----------------------------------------------------------------------------
# 2. 编译选项（CFLAGS）与链接选项（LDFLAGS）
# -----------------------------------------------------------------------------

# CFLAGS 是传给 gcc 的编译选项；?= 允许从外部整体覆盖。
# 陷阱：make CFLAGS="-O2" 会把这整串（含 -I$(LVGL_DIR)/）全部替换掉，
#       头文件目录就丢了；只想追加选项时应写 make CFLAGS+="..."
#
# 原文件是一整行，这里用 \ 续行并把说明放在上方。
# \ 加换行在变量定义中会被替换成一个空格，所以展开后与原写法完全等价。
#
#   [优化 / 调试 / 头文件路径]
#   -O3                  最高级别优化，优先运行速度
#   -g0                  不生成调试信息，减小体积
#   -I$(LVGL_DIR)/       把工程根目录加入头文件搜索路径，因此代码里可以写
#                        #include "lvgl/lvgl.h" 这种以工程根为基准的相对路径
#
#   [总体警告等级]
#   -Wall -Wextra        打开常用的绝大多数警告
#
#   [具体警告开关]
#   -Wshadow                     局部变量遮蔽外层同名变量时警告
#   -Wundef                      #if 里判断未定义宏时警告
#   -Wmissing-prototypes         定义全局函数却没有前置原型声明时警告
#   -Wpointer-arith              对 void*/函数指针做算术运算时警告
#   -Wuninitialized              变量未初始化就使用
#   -Wmaybe-uninitialized        变量可能未初始化就使用（编译器推测）
#   -Wtype-limits                无符号数和 0 比较这类恒真/恒假比较
#   -Wsizeof-pointer-memaccess   把 sizeof(指针) 当大小传给 memcpy 等函数时警告
#   -Wunreachable-code           不可达代码（GCC 实际忽略这个开关，模板遗留）
#   -Wreturn-type                函数返回类型和 return 不匹配
#   -Wmultichar                  多字符常量（如 'ab'）警告
#   -Wformat-security            printf(变量) 这种把变量直接当格式串的安全隐患
#   -Wdouble-promotion           float 被隐式提升为 double（嵌入式性能敏感）
#   -Wclobbered                  可能被 longjmp 破坏的局部变量
#   -Wdeprecated                 使用了标注为废弃的接口
#   -Wempty-body                 if/while 后面直接跟分号形成空语句
#   -Wshift-negative-value       对负数做左移（未定义行为）
#   -Wstack-usage=2048           单个函数栈帧可能超过 2048 字节就警告
#                                （面向嵌入式的小栈；PC 上偏严格）
#
#   [关闭某些警告]
#   -Wno-discarded-qualifiers    忽略强制转换丢掉 const/volatile 的警告
#   -Wno-unused-parameter        不警告未使用的函数参数（回调签名固定，常见）
#   -Wno-unused-function         不警告未使用的 static 函数
#   -Wno-unused-value            不警告“算了结果却没用”的表达式
#   -Wno-missing-field-initializers  结构体只初始化部分字段时不警告，
#                                    LVGL 大量使用这种写法
#   -Wno-format-nonliteral       格式串不是字面量时不警告（日志宏会拼接格式串）
#   -Wno-cast-qual               忽略强制转换去掉限定符的警告
#   -Wno-switch-default          关闭“switch 没有 default 分支”的警告
#   -Wno-ignored-qualifiers      忽略“返回值上的类型限定符无意义”的警告
#   -Wno-sign-compare            不警告有符号/无符号数之间的比较
#
#   [其它]
#   -fno-strict-aliasing         关闭严格别名优化；LVGL 里有大量指针/联合体
#                                类型双关的写法，开启严格别名优化容易被优化坏
#   -Wno-error=strict-prototypes 无参数的旧式原型 func() 只警告、不升级为错误
#   -Wno-error=cpp               #warning 等预处理诊断不升级为错误
#   -Wno-error=pedantic          -pedantic 的警告不升级为错误
#   -Wno-error=missing-prototypes 缺原型只警告、不升级为错误
#
#   注意：原文件并没有开 -Werror，所以所有 -Wno-error=xxx 目前都不起作用，
#         只是模板里预留的写法；一旦加上 -Werror，它们才有意义。
CFLAGS ?= -O3 -g0 -I$(LVGL_DIR)/ \
	-Wall -Wextra \
	-Wshadow -Wundef -Wmissing-prototypes -Wpointer-arith \
	-fno-strict-aliasing -Wuninitialized -Wmaybe-uninitialized \
	-Wno-unused-parameter -Wno-unused-function -Wno-missing-field-initializers \
	-Wtype-limits -Wsizeof-pointer-memaccess -Wno-format-nonliteral \
	-Wno-cast-qual -Wunreachable-code -Wno-switch-default -Wreturn-type \
	-Wmultichar -Wformat-security -Wno-ignored-qualifiers \
	-Wno-error=strict-prototypes -Wno-error=cpp -Wno-error=pedantic \
	-Wno-sign-compare -Wno-error=missing-prototypes \
	-Wdouble-promotion -Wclobbered -Wdeprecated -Wempty-body \
	-Wshift-negative-value -Wstack-usage=2048 -Wno-unused-value \
	-Wno-discarded-qualifiers

# LDFLAGS：链接选项。
# -lm 链接数学库 libm（LVGL 的缓动、圆弧计算用到 sin、cos、fabs 等）。
# 链接命令里它必须放在 .o 文件之后：GNU ld 从左到右解析，库要放在使用它的
# 目标文件后面，否则符号会报“未定义”。
LDFLAGS ?= -lm

# 最终生成的可执行文件名，后面链接时用 -o demo。
BIN = demo


# -----------------------------------------------------------------------------
# 3. 源文件清单
# -----------------------------------------------------------------------------

# 程序入口源文件。LVGL 模拟器的 main.c 负责初始化显示/输入驱动、
# 创建界面、进入 lv_timer_handler() 主循环，是整个工程里唯一需要手写的文件。
MAINSRC = ./main.c

# include 是 make 的指令：把另一个文件的文本原样读进来参与解析。
# lvgl/lvgl.mk 里是一长串 “CSRCS += lvgl/src/.../xxx.c”，
# 包含进来后 CSRCS 就收集了 lvgl 的全部源文件。文件找不到时 make 直接报错。
# 注意：这里写死了 lvgl/，并没有使用上面的 $(LVGL_DIR_NAME)；
#       如果把 lvgl 目录改名，这一行要改成
#       include $(LVGL_DIR)/$(LVGL_DIR_NAME)/lvgl.mk
include $(LVGL_DIR)/lvgl/lvgl.mk

# 同理，收集 PC 端驱动程序（显示、鼠标、键盘、触摸等）的源文件清单。
# 具体编译哪些驱动由 lv_drv_conf.h 里的开关决定，未启用的驱动不会加进 CSRCS。
include $(LVGL_DIR)/lv_drivers/lv_drivers.mk

# 追加鼠标光标的图标数据文件（图片转换成的 C 数组），
# 模拟器里那个鼠标指针就是用这份数据画出来的。
CSRCS +=$(LVGL_DIR)/mouse_cursor_icon.c


# -----------------------------------------------------------------------------
# 4. 源文件名 -> 目标文件名
# -----------------------------------------------------------------------------

# 目标文件的后缀，默认 .o；允许外部覆盖（某些工具链用 .obj）。
OBJEXT ?= .o

# 下面三行是 make 的“替换引用” $(变量:旧后缀=新后缀)：
# 把列表里每个以旧后缀结尾的元素替换成新后缀，得到对应的 .o 文件列表。
# 例如 lvgl/src/core/lv_obj.c 会变成 lvgl/src/core/lv_obj.o。

# 汇编源文件 .S -> .o（本工程通常没有汇编，列表为空）
AOBJS = $(ASRCS:.S=$(OBJEXT))

# 所有 C 源文件 .c -> .o
COBJS = $(CSRCS:.c=$(OBJEXT))

# ./main.c -> ./main.o
MAINOBJ = $(MAINSRC:.c=$(OBJEXT))

# 汇总所有源文件，仅作参考；后面的规则并没有直接使用 SRCS。
SRCS = $(ASRCS) $(CSRCS) $(MAINSRC)

# 汇总除 main 之外的目标文件，同样后面没有直接使用（链接时是逐个列出的）。
OBJS = $(AOBJS) $(COBJS)

# 原文件的一句提示注释：main.c 单独编成 MAINOBJ，最后和其它目标文件一起链接。
## MAINOBJ -> OBJFILES

# 建议新增的一行（原文件没有）：声明这些目标不对应真实文件，
# 防止目录里恰好存在名为 all/default/clean 的文件时，make 误判“已是最新”而跳过。
.PHONY: all default clean


# -----------------------------------------------------------------------------
# 5. 构建规则
# -----------------------------------------------------------------------------

# 默认目标。
# Makefile 里第一个出现的目标就是“默认目标”，裸执行 make 时构建它。
# 这里 all 依赖 default，自己没有命令、也不生成名为 all 的文件，
# 所以 make、make all、make default 三种写法效果一样。
all: default

# 模式规则：所有 xxx.o 都由同一目录下的 xxx.c 编译得到。
# % 是通配（stem），例如 lvgl/src/core/lv_obj.o 匹配 lvgl/src/core/lv_obj.c。
# 注意三点：
#   1. .o 直接生成在源码旁边，会弄脏 lvgl 源码目录；
#      正规项目会把目标文件放到独立的 build/ 目录。
#   2. 没有头文件依赖跟踪，改了某个 .h 不会触发相关 .c 重新编译；
#      实用做法是加 -MMD -MP 生成 .d 文件再 -include 进来。
#   3. 原文件没有 %.o: %.S 规则，所以 ASRCS 一旦非空就会报
#      “没有规则可制作目标”；目前 ASRCS 为空，不影响使用。
#
# 命令解释：
#   @            不打印这条命令本身（只显示输出）
#   $(CC)        编译器
#   $(CFLAGS)    第 2 段定义的全部编译选项
#   -c           只编译、不链接
#   $<           第一个依赖，也就是对应的 .c 文件
#   $@           目标，也就是要生成的 .o 文件
%.o: %.c
	@$(CC)  $(CFLAGS) -c $< -o $@
	@echo "CC $<"

# default 是真正干活的目标：依赖全部 .o 文件。
# make 会先用上面的模式规则把每个 .o 编出来，全部就绪后才执行下面的链接命令。
default: $(AOBJS) $(COBJS) $(MAINOBJ)
	$(CC) -o $(BIN) $(MAINOBJ) $(AOBJS) $(COBJS) $(LDFLAGS)

# 清理目标：删除可执行文件和所有 .o，把目录恢复到编译前的样子。
# -f 表示文件不存在也不报错。
# 原文件这一行在粘贴时被截断了（只到 $(COBJS)），这里补上 $(MAINOBJ)：
# 不删 main.o 的话，下次 make 会认为它比 main.c 新而跳过重新编译。
clean:
	rm -f $(BIN) $(AOBJS) $(COBJS) $(MAINOBJ)
