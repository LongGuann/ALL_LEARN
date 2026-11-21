**Makefile 入门与项目构建详解**

本文面向第一次接触 make 的读者，使用 Linux、GNU make 和 GCC 举例。当前学习环境提供 GNU Make 4.4.1 和 GCC。文中的 `make` 特指 GNU make；部分功能不是所有 make 实现都支持的。

配套示例在本文同级的 `demo/` 目录。`demo/Makefile.basic` 是最直白的基础版，`demo/Makefile` 是带独立构建目录和自动头文件依赖的实用版。文末还会解释你现有的航班管理系统 Makefile。

**`make` 是工具，`Makefile` 是它读取的规则文件。**

你提到的“makefail 文件”，通常应写为 `Makefile`，没有扩展名。

| 名称 | 作用 | 例子 |
| --- | --- | --- |
| `gcc` | 编译、链接 C 程序 | `gcc main.c -o hello` |
| `make` | 根据依赖决定哪些构建命令需要执行 | `make`、`make run` |
| `Makefile` | 记录目标、依赖和构建命令 | `hello: main.o add.o` |
| shell | 执行规则中的命令 | 运行 `gcc`、`rm`、`mkdir` |

例如，你可以手动输入：

```bash
gcc -c main.c -o main.o
gcc -c add.c -o add.o
gcc main.o add.o -o hello
```

把这些命令及其依赖写进 Makefile 后，通常只需执行 `make`。make 判断哪些文件需要更新，再调用 GCC。它也能调用测试、打包、文档生成等命令。

**先运行一个不涉及 C 语言的例子。**

新建一个练习目录，在其中创建名为 `Makefile` 的文件：

```makefile
.PHONY: hello

hello:
	@echo "Hello, make!"
```

`echo` 所在行开头必须是一个真正的 Tab。代码块中已经使用 Tab；如果编辑器自动转换为空格，请改回 Tab。

在该文件所在目录打开终端，执行：

```bash
make hello
```

输出：

```text
Hello, make!
```

`hello` 是目标名，`echo` 是要执行的命令。行首的 `@` 让 make 不打印命令本身，但命令输出仍然显示。`.PHONY` 的作用后面解释。

GNU make 默认依次寻找 `GNUmakefile`、`makefile`、`Makefile`；项目中通常统一使用 `Makefile`。也可以通过 `make -f 其他文件名` 显式指定。

**一条规则包含目标、依赖和命令三个部分。**

```makefile
目标: 依赖1 依赖2
	命令
```

这里的中文是语法示意，实际规则例如：

```makefile
main.o: main.c add.h
	gcc -c main.c -o main.o
```

逐项理解：

- `main.o`：目标，要得到的文件。
- `main.c add.h`：普通依赖，构建 `main.o` 时需要考虑的输入。
- `gcc -c main.c -o main.o`：recipe，也就是更新目标时执行的命令。
- `:`：分隔目标和依赖。
- 命令行默认以 Tab 开头，不能简单用四个或八个空格代替。

不带 Tab 的规则和变量定义由 make 解析；命令部分通常交给 `/bin/sh` 解释，因此 `gcc`、`rm`、`&&` 等属于程序或 shell 语法。[GNU make：规则语法](https://www.gnu.org/software/make/manual/html_node/Rule-Syntax.html)、[命令语法](https://www.gnu.org/software/make/manual/html_node/Recipe-Syntax.html)。

`#` 可以写注释，空行用于分隔。普通规则、变量定义、`.PHONY`、`ifeq` 等指令不要误加命令用的 Tab。

**make 会沿着依赖关系构建，并利用修改时间跳过不需要的工作。**

对于前面的规则，常见的执行条件是：

1. `main.o` 不存在；或者
2. `main.c` 或 `add.h` 的修改时间比 `main.o` 新。

如果依赖本身也有规则，make 会先处理依赖，再决定是否更新当前目标。它主要比较文件修改时间，并不会默认比较文件内容，也不会自动阅读 C 源码中的 `#include`。头文件依赖必须手写，或者交给编译器生成。[GNU make：规则语法](https://www.gnu.org/software/make/manual/html_node/Rule-Syntax.html)。

Makefile 也不是从第一行到最后一行依次执行的脚本。决定执行顺序的是依赖；对于下面的程序，即使先写链接规则，make 也会先编译 `.o`。

**用两个 `.c` 和一个 `.h` 组成的小项目理解编译和链接。**

示例目录如下：

```text
demo/
├── main.c
├── add.c
├── add.h
├── Makefile.basic
└── Makefile
```

`main.c`：

```c
#include <stdio.h>
#include "add.h"

int main(void)
{
    printf("2 + 3 = %d\n", add(2, 3));
    return 0;
}
```

`add.c`：

```c
#include "add.h"

int add(int a, int b)
{
    return a + b;
}
```

`add.h`：

```c
#ifndef ADD_H
#define ADD_H

int add(int a, int b);

#endif
```

`main.c` 调用 `add`，`add.c` 提供实现，`add.h` 声明函数接口。

从构建角度，可以先把每个 `.c` 编译成 `.o` 目标文件，再把 `.o` 链接成可执行程序：

```text
main.c + add.h → main.o ─┐
                         ├→ hello
add.c  + add.h → add.o ──┘
```

`gcc -c` 的 `-c` 表示生成目标文件而不链接；`-o 文件名` 指定输出名称。`.o` 通常不能单独运行，最终的 `hello` 才是可执行程序。

基础版 `Makefile.basic`：

```makefile
hello: main.o add.o
	gcc main.o add.o -o hello

main.o: main.c add.h
	gcc -Wall -Wextra -g -c main.c -o main.o

add.o: add.c add.h
	gcc -Wall -Wextra -g -c add.c -o add.o

.PHONY: run clean

run: hello
	./hello

clean:
	rm -f main.o add.o hello
```

`-Wall -Wextra` 开启常用的编译警告；`-g` 生成调试信息。这些是 GCC 参数，不是 make 的语法。

在配套示例中运行：

```bash
cd '/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/构建工具/Make入门/demo'
make -f Makefile.basic
./hello
```

输出应为：

```text
2 + 3 = 5
```

第一次构建要编译两个 `.o`，再链接。再次执行同一条 make 命令，如果输入没有变化，就不会重复编译。

本例中可以观察：

| 修改内容 | 下次构建通常做什么 |
| --- | --- |
| 只修改 `main.c` | 编译 `main.o`，再链接 `hello` |
| 只修改 `add.c` | 编译 `add.o`，再链接 `hello` |
| 修改 `add.h` | 编译两个 `.o`，再链接 `hello` |
| 删除 `hello` | 使用已有且有效的 `.o` 重新链接 |
| 什么也没改 | 跳过编译和链接 |

测试增量构建可以在示例目录运行 `touch add.c`，再运行 `make -f Makefile.basic`。`touch` 更新文件时间戳，不改变内容；这也说明 make 主要依据时间戳判断。

**不指定目标时，make 会使用默认目标。**

通常默认目标是第一个普通规则的第一个目标；模式规则和某些点号开头的特殊目标不参与这种选择。本例默认是 `hello`，因此：

```bash
make -f Makefile.basic
make -f Makefile.basic hello
```

两者的构建目标相同。构建多个程序时，经常写一个汇总目标：

```makefile
.DEFAULT_GOAL := all
.PHONY: all

all: hello tool
```

这表示构建 `all` 时要先得到 `hello` 和 `tool`，完整文件中还需提供它们的构建规则。`all` 是约定俗成的名称；`.DEFAULT_GOAL := all` 才是显式设置默认目标的 GNU make 语法。[GNU make：规则与默认目标](https://www.gnu.org/software/make/manual/html_node/Rules.html)。

**变量让文件名和编译参数只写一遍。**

```makefile
CC := gcc
CFLAGS := -Wall -Wextra -g
TARGET := hello
OBJS := main.o add.o

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET)
```

`$(变量名)` 用来引用 make 变量；`${变量名}` 也可以。变量值本质上是文本，`OBJS` 这里是用空格分隔的文件名列表。

常见约定：

| 变量 | 常见用途 | 例子 |
| --- | --- | --- |
| `CC` | C 编译器 | `gcc` |
| `CXX` | C++ 编译器 | `g++` |
| `CPPFLAGS` | 预处理相关选项，C/C++ 都可用 | `-Iinc -DDEBUG` |
| `CFLAGS` | C 编译选项 | `-Wall -Wextra -g` |
| `CXXFLAGS` | C++ 编译选项 | `-std=c++17 -Wall` |
| `LDFLAGS` | 链接选项 | `-Llib` |
| `LDLIBS` | 要链接的库 | `-lm -lpthread` |
| `TARGET`、`SRCS`、`OBJS` | 自定义的程序名、源码、目标文件列表 | `hello`、`main.c`、`main.o` |

`CPPFLAGS` 里的 CPP 指 C preprocessor，即 C 预处理器。写自定义命令时，要显式引用这些变量，它们才会影响该命令。部分参数需要同时用于编译和链接，例如 `-fsanitize=address`；不能机械地认为所有选项只属于一个阶段。

可以从终端覆盖普通的 Makefile 赋值：

```bash
make CC=gcc
make CFLAGS='-Wall -Wextra -O2'
```

命令行赋值通常优先于 Makefile 中的普通赋值，包括普通的 `:=`；文件中使用 `override` 等特殊机制时另论。改变参数后，已有目标文件不一定自动重编，后面会说明。

**最常见的赋值运算符有四种。**

| 语法 | 含义 |
| --- | --- |
| `A = ...` | 保存右侧表达式，引用 A 时再展开 |
| `A := ...` | 定义时立即展开右侧表达式 |
| `A ?= ...` | 仅当 A 尚未定义时赋值 |
| `A += ...` | 追加文本，通常自动以一个空格分隔 |

例如：

```makefile
NAME = old
LATER = $(NAME)
NOW := $(NAME)
NAME = new

.PHONY: show
show:
	@echo "LATER=$(LATER)"
	@echo "NOW=$(NOW)"
```

运行 `make show`，结果是：

```text
LATER=new
NOW=old
```

`LATER` 在使用时读取 NAME；`NOW` 在定义时就保存了展开后的 `old`。需要固定配置时，初学阶段多用 `:=` 容易理解。`+=` 的展开时机与变量原本的类型有关，不能简单理解成一律立即展开。[GNU make：变量展开](https://www.gnu.org/software/make/manual/make.html#Flavors)。

`?=` 判断的是“是否定义”，不是“内容是否为空”。此外，GNU make 内置变量可能已经有值：例如 `CC` 通常已有默认值 `cc`，因此 `CC ?= gcc` 不保证把它改为 `gcc`。[GNU make：条件赋值](https://www.gnu.org/software/make/manual/html_node/Conditional-Assignment.html)。

**自动变量表示当前规则中的目标和依赖。**

| 写法 | 含义 |
| --- | --- |
| `$@` | 当前目标名 |
| `$<` | 第一个依赖 |
| `$^` | 所有普通依赖，去重 |
| `$?` | 比目标新的普通依赖 |
| `$*` | 模式规则匹配的主干部分，初学时先在模式规则中理解它 |

例如：

```makefile
main.o: main.c add.h
	$(CC) $(CFLAGS) -c $< -o $@
```

本条规则执行时，`$<` 是 `main.c`，`$@` 是 `main.o`。头文件参与判断是否需要重新编译，但不需要在这条编译命令中单独作为输入传给 GCC。

再例如：

```makefile
hello: main.o add.o
	$(CC) $^ -o $@
```

展开后是 `gcc main.o add.o -o hello`。如果后来给这个目标添加了 `Makefile` 等非 `.o` 依赖，就不能直接把全部 `$^` 交给链接器，应明确使用 `$(OBJS)`。

这些变量主要在 recipe 中使用；不要直接照搬到普通变量定义或目标、依赖列表里，那里通常没有你期望的值。[GNU make：自动变量](https://www.gnu.org/software/make/manual/make.html#Automatic-Variables)。

**模式规则用 `%` 把重复规则合并。**

下面两条规则：

```makefile
main.o: main.c add.h
	$(CC) $(CFLAGS) -c $< -o $@

add.o: add.c add.h
	$(CC) $(CFLAGS) -c $< -o $@
```

可以合并为：

```makefile
%.o: %.c add.h
	$(CC) $(CFLAGS) -c $< -o $@
```

构建 `main.o` 时，主干是 `main`，对应源码 `main.c`；构建 `add.o` 时，主干是 `add`，对应源码 `add.c`。这是一个适用于多个文件的规则，不表示无条件编译所有 `.c`。make 会在需要某个目标时选择合适的规则。

本例让所有对象都依赖 `add.h`，对这个小项目是合适的。更大项目通常使用编译器生成的精确头文件依赖。

**函数和替换引用可以自动生成文件列表。**

```makefile
SRCS := $(wildcard src/*.c)
OBJS := $(SRCS:.c=.o)
```

若 `src/` 有 `main.c` 和 `user.c`，则结果相当于：

```makefile
SRCS := src/main.c src/user.c
OBJS := src/main.o src/user.o
```

`wildcard` 返回匹配的现有文件；这个写法只匹配 `src/` 直接包含的 `.c`，不自动递归子目录。`$(SRCS:.c=.o)` 是替换引用，把列表各项结尾的 `.c` 改为 `.o`；它只是处理文本，不执行编译。

如果希望把产物放到 `build/`：

```makefile
SRCS := main.c add.c
OBJS := $(patsubst %.c,build/%.o,$(SRCS))
```

得到 `build/main.o build/add.o`。`patsubst` 是模式替换函数，调用形式为 `$(patsubst 模式,替换内容,文本)`。

不要混淆 `wildcard` 中匹配文件名的 `*`、模式规则中的 `%`、shell 中的通配符；它们由不同阶段处理。

**`.PHONY` 声明一个目标代表操作，而不是输出文件。**

```makefile
.PHONY: all run clean

all: hello

run: hello
	./hello

clean:
	rm -f main.o add.o hello
```

`clean` 的命令不会生成名为 `clean` 的文件。若未声明 `.PHONY`，目录里碰巧出现同名文件，make 可能认为该目标已是最新而跳过命令。

声明后，只要该目标被请求或依赖图涉及，它就会按需要执行，不受同名文件影响。`run` 每次执行程序，但它依赖的真实文件 `hello` 仍按时间戳决定是否重建。不要把真实的 `.o` 或可执行文件随意声明成伪目标，否则会失去对应的增量判断。[GNU make：伪目标](https://www.gnu.org/software/make/manual/html_node/Phony-Targets.html)。

`all`、`clean`、`run`、`install` 都是常用命名约定，不是 make 自动提供的操作。没有对应规则时，不能指望 `make clean` 自动清理。

**更实用的版本会隔离构建产物，并自动记录头文件依赖。**

配套的 `demo/Makefile` 内容如下：

```makefile
.DEFAULT_GOAL := all

CC := gcc
CPPFLAGS := -I.
CFLAGS := -std=c11 -Wall -Wextra -g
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
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build:
	mkdir -p $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build

-include $(DEPS)
```

运行：

```bash
make
make run
make clean
```

第一次构建后会得到：

```text
build/
├── main.o
├── main.d
├── add.o
├── add.d
└── hello
```

其中有几个新语法需要解释。

`build/%.o: %.c Makefile | build` 中，竖线左侧是普通依赖，右侧是顺序依赖。make 要先保证 `build` 目录存在，但目录修改时间变化不会使 `.o` 因此重编。目录在创建或删除文件时，时间戳会变化，因此用顺序依赖更合适。[GNU make：依赖类型](https://www.gnu.org/s/make/manual/html_node/Prerequisite-Types.html)。

`Makefile` 也作为普通依赖，因此修改此文件后，相关目标会重建。这能跟踪文件中构建规则或参数的修改，但不会自动跟踪两次命令行中 `CFLAGS` 值的变化。

`-MMD` 让 GCC 在编译时额外输出 `.d` 文件，记录源码和用户头文件依赖，通常不记录系统头文件。`-MP` 为相关头文件增加没有命令的空规则，用于缓解旧 `.d` 中引用已移除头文件的问题。如果源码仍包含不存在的头文件，编译依然会报错。[GCC：预处理与依赖生成参数](https://gcc.gnu.org/onlinedocs/gcc/Preprocessor-Options.html)。

例如 `build/main.d` 包含类似内容：

```makefile
build/main.o: main.c add.h
add.h:
```

`-include $(DEPS)` 把这些依赖文件读进当前 Makefile。开头的 `-` 允许首次构建时这些文件还不存在；普通 `include` 对缺失且无法生成的文件会报错。`.DEFAULT_GOAL := all` 显式固定默认目标，也避免被包含文件中的规则影响。

这个模板适用于当前平铺源码的示例。如果将源码改为 `src/sub/file.c`，对应输出也有子目录，应在编译规则中创建 `$(@D)` 目录，并相应修改文件映射。`$(@D)` 表示目标文件的目录部分。

**构建参数的变化也需要管理。**

比如运行过普通构建后，再执行：

```bash
make CFLAGS='-Wall -Wextra -O2'
```

make 通常不会仅因为命令行参数变化，就知道旧 `.o` 必须重编。初学阶段可以分两次运行：

```bash
make clean
make CFLAGS='-Wall -Wextra -O2'
```

或者对需要更新的目标强制构建：

```bash
make -B CFLAGS='-Wall -Wextra -O2'
```

不要用 `make -j4 clean all` 表达“先清理再构建”：它们可能并行执行，互相干扰。两次独立命令能明确顺序。

项目更大时，可以将 Debug、Release、ASan 等配置分别输出到不同目录，并进一步记录配置依赖。

**条件语法可以根据配置选择参数。**

```makefile
DEBUG ?= 1

ifeq ($(DEBUG),1)
CFLAGS += -O0 -g
else
CFLAGS += -O2
endif
```

`make DEBUG=1` 选择第一部分；`make DEBUG=0` 选择第二部分。`ifeq` 比较文本内容；`ifdef NAME` 判断 NAME 的值是否非空，`DEBUG=0` 对 `ifdef DEBUG` 依然算真。

这些 make 条件指令在读取文件时决定哪些内容生效，不是程序执行时的 C 语言 `if`，也不是 recipe 中的 shell `if`。切换配置仍要考虑前面说的重建问题。

**命令部分最容易混淆的是 shell 作用域和美元符号。**

默认情况下，每条 recipe 逻辑行分别在 shell 中执行，所以：

```makefile
wrong:
	cd src
	pwd
```

第二行的 `pwd` 通常不会保留第一行切换的目录。可以写在同一逻辑行：

```makefile
right:
	cd src && pwd
```

或者用反斜杠延续：

```makefile
right:
	cd src && \
	pwd
```

`&&` 保证前一个命令成功后才运行后一个命令。GNU make 的 `.ONESHELL` 可以改变默认执行方式，但入门阶段先掌握默认行为即可。[GNU make：命令执行](https://www.gnu.org/software/make/manual/html_node/Execution.html)。

make 自己也处理 `$`。若希望 shell 接收到一个 `$`，要在 recipe 中写 `$$`：

```makefile
.PHONY: show-files
show-files:
	@for f in *.c; do echo "$$f"; done
```

这里的 `f` 是 shell 循环变量；`$(CC)` 是 make 变量，二者不要混淆。命令中的 shell 单引号不能阻止 make 先展开美元符号。

常见的 recipe 行首标记：

| 写法 | 作用 |
| --- | --- |
| `@命令` | 隐藏命令回显，保留命令输出 |
| `-命令` | 即使命令返回非零退出码，也忽略此行错误 |
| 普通命令 | 默认先打印命令，再执行；失败通常会使构建失败 |

不要随意给编译命令加 `-` 忽略错误，否则可能让失败构建继续使用旧产物。

变量定义太长时，也可以用反斜杠续行，例如：

```makefile
SRCS := main.c \
        add.c
```

**日常使用主要掌握这些命令。**

以下命令中的目标必须在对应项目存在：

| 命令 | 含义 |
| --- | --- |
| `make` | 构建默认目标 |
| `make hello` | 构建指定目标 |
| `make run` | 执行项目定义的 run 目标 |
| `make clean` | 执行项目定义的 clean 目标 |
| `make -f Makefile.basic` | 使用指定构建文件 |
| `make -C demo` | 先进入 demo 目录，再读取文件构建 |
| `make -j4` | 最多并行执行 4 个任务 |
| `make -n` | 预览通常需要执行的构建命令 |
| `make --trace` | 显示构建目标及更新原因 |
| `make -B` | 将所考虑的目标视为过期，强制更新 |
| `make CC=gcc` | 在命令行覆盖变量 |
| `make -n -W add.h` | 假设 add.h 更新，预览受影响的构建 |

并行构建依赖正确的依赖图；两个 `.o` 可并行生成，但链接必须等它们完成。[GNU make：选项说明](https://www.gnu.org/software/make/manual/html_node/Options-Summary.html)。

`-f 路径/Makefile` 只选择文件，不自动切换工作目录；文件内部的相对路径通常仍相对当前工作目录。需要切换目录时用 `-C`。`-n` 是构建预览，不是绝对不会执行任何操作的隔离环境：递归 make、带 `+` 的命令以及解析时的 `$(shell ...)` 等有特殊行为。

环境检查命令是 `make --version`、`gcc --version`。若 Debian/Ubuntu 尚未安装工具，常见安装方式是 `sudo apt install build-essential`；具体按发行版管理工具安装。当前环境已提供 make 和 gcc，无需为这份示例额外安装。

**你现有的航班管理系统正在使用这些语法。**

对应文件：

```text
/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/C语言/Day6_Flight_mamagent_System/Makefile
```

变量部分：

```makefile
CC      = gcc
CFLAGS  = -Iinc -Wall -Wextra -g
TARGET  = flight
SRCS    = $(wildcard src/*.c)
OBJS    = $(SRCS:.c=.o)
HDRS    = $(wildcard inc/*.h)
```

- `CC` 选择 GCC。
- `-Iinc` 让编译器在 `inc/` 查找头文件，`-Wall -Wextra` 开启警告，`-g` 保留调试信息。
- `TARGET` 表示最终程序名为 `flight`。
- `SRCS` 收集 `src/` 直接包含的 `.c`。
- `OBJS` 把 `src/main.c` 等名称转换成 `src/main.o`。
- `HDRS` 收集 `inc/` 直接包含的 `.h`。

链接规则：

```makefile
$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET)
```

需要 `flight` 时，先得到所有 `.o`，再把它们链接在一起。这也是文件中第一个普通目标，所以直接执行 `make` 会构建 `flight`。

编译规则：

```makefile
%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c $< -o $@
```

例如编译 `src/user.o` 时，实际命令相当于：

```bash
gcc -Iinc -Wall -Wextra -g -c src/user.c -o src/user.o
```

所有 `inc/*.h` 都被列为每个 `.o` 的依赖。因此任何现有头文件更新，通常都会让全部 `.o` 重编。这种写法简单，但比编译器生成 `.d` 的精确依赖更保守。

操作目标：

```makefile
.PHONY: run asan clear

run: $(TARGET)
	./$(TARGET)

asan:
	$(CC) $(SRCS) $(CFLAGS) -fsanitize=address -o $(TARGET)_asan

clear:
	rm -f $(OBJS) $(TARGET) $(TARGET)_asan
```

`make run` 先按需构建 `flight`，然后运行。`make asan` 每次直接编译并链接所有源码，生成 `flight_asan`，不会自动运行它；运行命令是 `./flight_asan`。AddressSanitizer 用于辅助检查运行时内存错误。

注意这个项目把清理目标命名为 `clear`，不是 `clean`。因此实际使用：

```bash
cd '/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/C语言/Day6_Flight_mamagent_System'
make -n
make
make run
```

需要清理时执行 `make clear`。需要重新使用新参数编译时，可先 `make clear`，再 `make CFLAGS='-Iinc -Wall -Wextra -g -O0'`，两条命令分开运行。

现有文件没有把自身列为 `.o` 的依赖，所以只改其中的 `CFLAGS` 后，旧 `.o` 也不一定自动更新。上面的课程示例显式添加了这个依赖。这里解释的是现有文件的行为，没有修改它。

**遇到错误时，先判断是哪一层出了问题。**

| 现象 | 常见原因与处理 |
| --- | --- |
| `missing separator` | 先检查 recipe 是否误用了空格缩进，再检查冒号等语法 |
| `No targets specified and no makefile found` | 工作目录不对、文件名不对；检查 `pwd`，或使用 `-C`、`-f` |
| `No rule to make target ...` | 依赖路径拼错、文件缺失，且没有适用规则生成它 |
| `Nothing to be done` 或 `is up to date` | 目标已满足当前依赖关系，通常不是错误 |
| 头文件改了却没有重编 | 缺少头文件依赖，添加手写依赖或使用 `.d` |
| `gcc: command not found` | 编译器没有安装，或 `CC` 指定错误 |
| `undefined reference to ...` | 链接时缺少函数实现、对应 `.o` 或库，需要检查链接命令 |
| 最后一行是 `make: *** ... Error 1` | 往前找最早的编译器/命令错误，这一行通常只是 make 汇报失败 |

文件名和目录包含空格会增加 make 文件列表处理的难度。你的项目路径包含空格，终端切换目录时已经用引号包住；Makefile 内部目前使用不含空格的相对路径，比较容易处理。

**make 也可以统一非 C 项目的操作。**

```makefile
.PHONY: test package

test:
	python3 -m unittest discover

package:
	tar -czf source.tar.gz src inc Makefile
```

这只是任务入口示意，需有对应项目文件和工具。make 执行你定义的命令，不限定使用哪种编程语言。

CMake 则是另一类构建配置工具：它读取 `CMakeLists.txt`，可以生成供 make 或 Ninja 使用的构建文件。当前学习阶段，先掌握手写 Makefile 的目标、依赖和命令，能帮助理解上层工具实际安排了什么。

**建议按下面的顺序动手练习。**

1. 在 `demo/` 运行 `make -f Makefile.basic` 和 `./hello`，观察完整编译过程。
2. 再运行一次构建，确认没有重复编译。
3. `touch add.c` 后构建，观察只有 `add.o` 重编，随后链接。
4. `touch add.h` 后构建，观察两个 `.o` 都会重编。
5. 使用 `make -f Makefile.basic clean` 清理基础版产物。
6. 改用 `make -j4` 构建实用版，再运行 `make run`。
7. 阅读 `build/main.d`，对照源码中的 `#include "add.h"`。
8. 用 `make -n -W add.h` 预览头文件更新的影响，再用 `make --trace -W add.h` 观察原因。
9. 对照航班管理系统的变量、链接规则和模式规则，尝试口头说出每行含义。

先把 `目标: 依赖` 和下面以 Tab 开头的命令读懂，再掌握 `$(变量)`、`$@`、`$<`、`$^`、`%`、`.PHONY`，就能理解和编写许多小型 C 项目的构建文件。
