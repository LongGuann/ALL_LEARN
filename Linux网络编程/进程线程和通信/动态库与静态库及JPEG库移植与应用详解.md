# Linux 动态库、静态库与 JPEG（libjpeg）交叉编译移植及实战应用详解

> **导读与名词说明**  
> 1. 图像处理领域最经典的开源库名为 **JPEG 库（`libjpeg` / `libjpeg-turbo`）**（注：常被误拼为 `jeeg`）。在嵌入式 Linux 开发中，移植 `libjpeg` 是掌握**交叉编译、静态库与动态库部署、第三方开源库集成**的“第一块试金石”。  
> 2. 本文结合你当前的工程环境（**Ubuntu 宿主机 + `aarch64-linux-gnu-gcc` 交叉编译工具链 + ARM64 开发板 `/dev/fb0` LCD 屏幕**，同时兼顾 32 位 `arm-linux-gnueabihf-gcc`），采用**底层原理 → 手工构建 → 交叉移植 → 工业级实战 → 排错清单**的递进结构编写。

---

## 目录

- [一、从业者视角破题：为什么嵌入式工程师必须吃透库机制？](#一从业者视角破题为什么嵌入式工程师必须吃透库机制)
- [二、静态库（Static Library, `.a`）深度拆解](#二静态库static-library-a深度拆解)
- [三、动态库（Shared Library, `.so`）深度拆解](#三动态库shared-library-so深度拆解)
- [四、静态库 vs 动态库终极对比与常用排查工具](#四静态库-vs-动态库终极对比与常用排查工具)
- [五、JPEG 开源库（`libjpeg` / `libjpeg-turbo`）交叉编译与移植全流程](#五jpeg-开源库libjpeg--libjpeg-turbo交叉编译与移植全流程)
- [六、`libjpeg` 核心编程模型与工业级实战（解码显示到 `/dev/fb0`）](#六libjpeg-核心编程模型与工业级实战解码显示到-devfb0)
- [七、进阶拓展：内存直解（结合网络编程）与 JPEG 编码压缩](#七进阶拓展内存直解结合网络编程与-jpeg-编码压缩)
- [八、高频排错速查表与工程师自检清单](#八高频排错速查表与工程师自检清单)

---

## 一、从业者视角破题：为什么嵌入式工程师必须吃透库机制？

### 1.1 一句话本质

编译一个 C 程序分为四步：**预处理 → 编译 → 汇编 → 链接**。所谓“库（Library）”，本质上就是**预先汇编好的二进制目标文件（`.o`）集合**，区别只在于**链接发生的时机**与**内存装载的方式**：

* **静态库（`.a`）**：在**编译链接期**，链接器 `ld` 直接把程序用到的 `.o` 机器码**复制粘贴**进最终的可执行文件（ELF）里。运行期不再依赖库文件。
* **动态库（`.so`）**：在**编译链接期**，链接器只把库的名字和符号索引写入可执行文件的 `.dynamic` 段；真正的代码加载发生在**程序运行期**，由操作系统的动态链接器（如 `/lib/ld-linux-aarch64.so.1`）通过 `mmap` 将 `.so` 映射到进程虚拟地址空间，并借助 **GOT/PLT** 表完成函数地址重定向。

```text
                       ┌──────────────────────────┐
                       │   源码 main.c + 库源码    │
                       └─────────────┬────────────┘
                                     │ 编译汇编 (gcc -c)
                    ┌────────────────┴────────────────┐
                    ▼                                 ▼
         【静态链接 Static】                【动态链接 Dynamic】
     ar 打包为 libfoo.a                   gcc -shared 生成 libfoo.so
                    │                                 │
    链接期直接拷贝用到的 .o 进 ELF        链接期仅记录依赖名 (DT_NEEDED)
                    │                                 │
                    ▼                                 ▼
    ┌──────────────────────────┐         ┌──────────────────────────┐
    │  a.out (体积大，自给自足) │         │  a.out (体积小，依赖外部) │
    │  [main代码 + libfoo代码] │         │  [main代码 + PLT/GOT桩]  │
    └──────────────────────────┘         └────────────┬─────────────┘
                                                      │ 运行时由 ld-linux.so 加载
                                                      ▼
                                         ┌──────────────────────────┐
                                         │ 物理内存中仅存 1 份 .so  │
                                         │ 多个进程 mmap 共享只读段  │
                                         └──────────────────────────┘
```

### 1.2 为什么量产级嵌入式项目极度在乎静态库 vs 动态库？

在 PC 上硬盘动辄 1TB、内存 32GB，多几 MB 无关痛痒；但在嵌入式 Linux 设备（路由器、工控屏、车载仪表、IPC 摄像头）上，库选型错误会直接导致严重事故：

1. **Flash 与 RAM 成本敏感**：如果系统里有 20 个后台守护进程都静态链接了 `libssl`、`libjpeg` 和 `libc`，不仅 RootFS 镜像暴涨几十 MB（导致 Flash 选型升档、BOM 成本增加），运行时这 20 个进程会在物理内存中保存 20 份一模一样的代码副本，瞬间吃光板载 DDR。
2. **OTA 升级与安全补丁**：如果 OpenSSL 或 `libjpeg` 爆出高危缓冲区溢出漏洞，使用**动态库**时只需 OTA 替换一个 `.so` 文件（几百 KB）；使用**静态库**则必须重新编译并全量升级所有依赖它的可执行程序。
3. **交叉编译 ABI / glibc 地狱**：Ubuntu 宿主机上的 `aarch64-linux-gnu-gcc` 自带的 `glibc` 版本往往高于老旧开发板的根文件系统 `glibc` 版本。如果盲目动态链接，程序放到板子上会直接报 `version 'GLIBC_2.34' not found`。这正是很多人初期被迫加上 `-static` 的根源，但工业界正确的做法是**严格匹配板厂 SDK 的 sysroot 与交叉工具链**。

---

## 二、静态库（Static Library, `.a`）深度拆解

### 2.1 静态库的本质

Linux 下的静态库扩展名为 `.a`（Archive，归档文件），命名必须严格遵循 **`lib<库名>.a`** 的格式（例如 `libjpeg.a` 的库名是 `jpeg`）。  
从文件结构上看，`.a` 文件甚至不是链接器生成的，而是由归档工具 **`ar`** 把一堆 `.o` 目标文件像 `tar` 一样打包在一起，并在文件头部附带一张**全局符号索引表**（由 `s` 选项或 `ranlib` 生成），方便链接器快速检索某个函数在哪个 `.o` 中。

### 2.2 手工制作与使用静态库完整示例

假设我们要封装一个图像像素转换基础库 `libpixel.a`：

```text
static_demo/
├── inc/
│   └── pixel_conv.h
├── src/
│   └── pixel_conv.c
├── lib/              <-- 存放生成的 libpixel.a
└── main.c
```

**1. 编写库头文件 `inc/pixel_conv.h` 与源文件 `src/pixel_conv.c`**

```c
/* inc/pixel_conv.h */
#ifndef PIXEL_CONV_H
#define PIXEL_CONV_H

#include <stdint.h>

/* 将 24-bit RGB888 打包为 32-bit 0x00RRGGBB (适配 ARM Linux /dev/fb0) */
uint32_t pixel_rgb888_to_xrgb8888(uint8_t r, uint8_t g, uint8_t b);

/* 将 24-bit RGB888 转换为 16-bit RGB565 (适配常见小尺寸 LCD) */
uint16_t pixel_rgb888_to_rgb565(uint8_t r, uint8_t g, uint8_t b);

#endif /* PIXEL_CONV_H */
```

```c
/* src/pixel_conv.c */
#include "pixel_conv.h"

uint32_t pixel_rgb888_to_xrgb8888(uint8_t r, uint8_t g, uint8_t b)
{
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

uint16_t pixel_rgb888_to_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)((((uint16_t)r & 0xF8U) << 8) |
                      (((uint16_t)g & 0xFCU) << 3) |
                      (((uint16_t)b & 0xF8U) >> 3));
}
```

**2. 编译为目标文件 `.o` 并归档为 `.a`**

```bash
# 第一步：只编译不链接（生成与当前目标架构一致的 .o；若是交叉编译，把 gcc 换为 aarch64-linux-gnu-gcc）
gcc -O2 -Wall -Wextra -I./inc -c src/pixel_conv.c -o src/pixel_conv.o

# 第二步：使用 ar 归档打包为静态库（交叉编译需使用对应的 aarch64-linux-gnu-ar）
mkdir -p lib
ar rcs lib/libpixel.a src/pixel_conv.o
```

> **`ar rcs` 参数含义**：
> * `r`（replace）：如果库中已有同名 `.o` 则替换，没有则插入；
> * `c`（create）：库文件不存在时静默创建；
> * `s`（index）：写入符号表索引（等价于单独执行一次 `ranlib libpixel.a`）。

可以用 `ar -t lib/libpixel.a` 查看库里包含哪些 `.o`，用 `nm lib/libpixel.a` 查看导出符号。

**3. 链接静态库生成可执行程序**

```bash
# 推荐写法：-I 指定头文件路径，-L 指定库文件路径，-l 指定库名（去掉 lib 前缀和 .a 后缀）
gcc -O2 -Wall main.c -I./inc -L./lib -lpixel -o app_static

# 或者直接把静态库当作一个 .o 传给编译器（可强制避免同名 .so 被优先链接）
gcc -O2 -Wall main.c -I./inc ./lib/libpixel.a -o app_static
```

### 2.3 底层链接原理与新手 4 大常见误区（Anti-Patterns）

链接器 `ld` 是**按命令行从左到右单向扫描**输入文件的，它维护一个**“未解析符号集合（Undefined Set）”**：
* 遇到普通 `.o` 文件：无条件将其代码段加入最终输出，并登记它新引入的未解析符号。
* 遇到 `.a` 静态库：只提取**能解决当前未解析符号集合中符号的 `.o` 文件**；未被引用到的 `.o` 会被直接忽略！

这个底层机制直接引发了初学者最常踩的 4 个坑：

#### ❌ 误区 1：把 `-lxxx` 写在 `main.c` 前面，导致 `undefined reference`
```bash
# 错误写法！扫到 -lpixel 时，未解析符号集合还是空的，链接器直接跳过整个 libpixel.a！
gcc -L./lib -lpixel main.c -I./inc -o app   # ❌ 报错：undefined reference to `pixel_rgb888_to_xrgb8888'

# 正确写法：依赖方在左，被依赖的库在右
gcc main.c -I./inc -L./lib -lpixel -o app   # ✅ 成功
```
> **多库循环依赖怎么办？** 若 `libA.a` 依赖 `libB.a`，而 `libB.a` 又反向依赖 `libA.a`，使用链接器分组参数：  
> `-Wl,--start-group -lA -lB -Wl,--end-group`

#### ❌ 误区 2：以为 `.a` 的最小裁剪粒度是“函数”
实际上默认裁剪粒度是 **`.o` 文件**！如果你的 `utils.c` 里写了 50 个函数，打包进 `libutils.a`，哪怕 `main.c` 只调用了其中 1 个函数，整个 `utils.o` 的 50 个函数都会被打包进最终程序。  
**工业级解法**：编译静态库时加上 `-ffunction-sections -fdata-sections`，链接可执行程序时加上 `-Wl,--gc-sections`，让链接器把每个函数放进独立段并做死代码垃圾回收（在 MCU 和嵌入式 Linux 裁剪镜像中极其常用）。

#### ❌ 误区 3：同一目录下既有 `libfoo.so` 又有 `libfoo.a`，以为 `-lfoo` 会选 `.a`
GNU `ld` 的默认规则是**动态库绝对优先于静态库**！若同时存在 `libfoo.so` 和 `libfoo.a`，`-lfoo` 默认链接 `.so`。  
如果**只想把某一个第三方库（如 `libjpeg.a`）静态链接进程序，而系统库 `libc` 仍保持动态链接**（这是嵌入式工程最推荐的折中方案！），写法如下：
```bash
# 方法 1：直接写出 .a 的路径（最清晰、无歧义）
aarch64-linux-gnu-gcc main.c -I./install/include ./install/lib/libjpeg.a -o app

# 方法 2：使用 -Wl,-Bstatic / -Wl,-Bdynamic 局部切换
aarch64-linux-gnu-gcc main.c -I./install/include -L./install/lib \
    -Wl,-Bstatic -ljpeg -Wl,-Bdynamic -o app
```

#### ❌ 误区 4：滥用全局 `-static`
全局 `-static` 会把 `glibc`、`libpthread` 等所有系统库全部静态编进程序：
* **缺点**：一个 Hello World 暴涨到 700KB+；无法使用 `dlopen` 动态插件；`gethostbyname`/`getaddrinfo` 等涉及 NSS（Name Service Switch）的网络解析函数在静态 `glibc` 下容易异常或警告。
* **定位**：仅在极简 BusyBox/救援镜像或测试裸板环境（无完整 rootfs 动态库）时作为临时手段，量产固件应使用匹配板端 sysroot 的动态链接或局部静态链接。

---

## 三、动态库（Shared Library, `.so`）深度拆解

### 3.1 核心底层机制：PIC、GOT 与 PLT

为什么静态库不需要 `-fPIC`，而编译动态库**必须**加 `-fPIC`？

1. **问题根源**：静态库里的函数在链接时就确定了在进程虚拟地址空间里的固定地址。但动态库是要被**多个不同进程同时加载**的——在进程 A 里，`libjpeg.so` 可能被 `mmap` 映射到 `0x7f80_0000`；在进程 B 里，该地址可能被别的库占了，于是映射到 `0x7f95_0000`。
2. **代码段必须只读且共享**：如果动态库的代码段（`.text`）里写死了绝对地址，那么加载到不同地址时就必须修改代码段指令，一旦修改，操作系统就会触发写时复制（COW），多个进程就再也无法共享同一份物理内存页了！
3. **`-fPIC`（Position-Independent Code，位置无关代码）的魔法**：
   * 编译器把所有对外部全局变量、外部函数的访问，全部改写为**相对当前指令指针（PC-relative）的偏移访问**，指向当前进程私有数据段里的 **GOT（Global Offset Table，全局偏移表）**。
   * 这样 **`.text` 代码段 100% 只读、全系统所有进程共享同一份物理内存页**；每个进程只维护一份极小的可写 `.got` 数据页。
4. **PLT（Procedure Linkage Table，过程链接表）与延迟绑定（Lazy Binding）**：
   * 一个动态库可能有上千个导出函数，但程序一次运行可能只用其中 5 个。如果启动时把上千个函数地址全解析完，启动会非常慢。
   * 于是 Linux 采用**延迟绑定**：第一次调用 `jpeg_read_header()` 时，先跳到 PLT 桩代码，PLT 触发动态链接器 `_dl_runtime_resolve` 查找真实地址并回填进 GOT 表；第二次及以后再调用，直接通过 GOT 一次跳转命中真实函数，几乎零开销！

```text
进程 A 虚拟空间                        物理内存 (DDR)                       进程 B 虚拟空间
┌──────────────────┐                ┌──────────────────┐                ┌──────────────────┐
│ .text (libjpeg)  │─── 映射 ──────▶│ libjpeg.so .text │◀────── 映射 ───│ .text (libjpeg)  │
│ (地址 0x7f800000)│                │   (仅 1 份物理页) │                │ (地址 0x7f950000)│
├──────────────────┤                ├──────────────────┤                ├──────────────────┤
│ .got / .data (A) │─── 映射 ──────▶│ 进程 A 私有数据页 │                │ .got / .data (B) │
└──────────────────┘                ├──────────────────┤                └────────┬─────────┘
                                    │ 进程 B 私有数据页 │◀────────── 映射 ────────┘
                                    └──────────────────┘
```

### 3.2 动态库的制作与工业级版本命名规范（SONAME）

在 Linux `/usr/lib` 目录下，你经常会看到同一个库有三个名字：

```text
libjpeg.so        -> libjpeg.so.9.5.0   (Linker Name：给 gcc -ljpeg 编译期用的)
libjpeg.so.9      -> libjpeg.so.9.5.0   (SONAME：记录在可执行文件里，运行期 ld.so 找这个！)
libjpeg.so.9.5.0                        (Real Name：真正存放二进制代码的实体文件)
```

**为什么要搞三层名字？**  
为了解决 **ABI 兼容性与无缝热更新**！
* 主版本号 `9` 表示二进制接口（ABI）版本。只要主版本号不变（例如从 `9.4.0` 升级到 `9.5.0` 修复了安全漏洞），只需更新 `libjpeg.so.9 -> libjpeg.so.9.5.0` 的软链接，**所有已编译好的老程序无需重新编译即可直接享受新库！**
* 如果未来推出了不兼容的 `libjpeg.so.10.0.0`，它可以与 `libjpeg.so.9` 共存在同一个系统里，互不干扰。

**标准构建命令**：

```bash
# 1. 编译为位置无关目标文件 (-fPIC)
gcc -O2 -Wall -fPIC -I./inc -c src/pixel_conv.c -o src/pixel_conv.o

# 2. 链接为动态库，并通过 -Wl,-soname 写入 SONAME
mkdir -p lib
gcc -shared -Wl,-soname,libpixel.so.1 -o lib/libpixel.so.1.0.0 src/pixel_conv.o

# 3. 创建标准软链接
cd lib
ln -sf libpixel.so.1.0.0 libpixel.so.1   # 运行期查找 (SONAME)
ln -sf libpixel.so.1.0.0 libpixel.so     # 编译期查找 (Linker Name)
cd ..

# 4. 编译主程序
gcc -O2 -Wall main.c -I./inc -L./lib -lpixel -o app_dynamic
```

### 3.3 最高频痛点：编译通过，运行报 `cannot open shared object file`！

**核心铁律：`-L./lib` 只管“编译链接期”，完全不管“程序运行期”！**  
编译生成的 `app_dynamic` 中只记录了 `NEEDED: libpixel.so.1`，并没有记录它在 `./lib` 里。当你运行 `./app_dynamic` 时，动态链接器 `ld-linux.so` 会按以下**严格优先级**搜索 `.so`：

| 优先级 | 搜索来源 | 适用场景与工程建议 |
| :---: | :--- | :--- |
| **1** | ELF 头中的 `DT_RPATH`（若无 `DT_RUNPATH`） | 老版本链接器默认机制，会覆盖 `LD_LIBRARY_PATH`，现代工具链已逐步用 `RUNPATH` 替代 |
| **2** | 环境变量 `LD_LIBRARY_PATH` | **开发调试神器**：`LD_LIBRARY_PATH=./lib ./app`；不建议在生产环境写死到 `/etc/profile` 以免污染全局进程 |
| **3** | ELF 头中的 `DT_RUNPATH` | **工业界最推荐的“绿色部署”方案**：编译时加 `-Wl,-rpath,'$ORIGIN/lib'`，程序永远去自己可执行文件所在目录的 `lib/` 子目录找库！ |
| **4** | `/etc/ld.so.cache` 缓存文件 | 在 `/etc/ld.so.conf.d/myapp.conf` 写入库目录后执行 `sudo ldconfig` 刷新缓存（注意：极简嵌入式板端有时裁剪了 `ldconfig`） |
| **5** | 系统默认路径 `/lib`、`/usr/lib`（及 `/lib64`） | **嵌入式开发板最常用的系统级部署方式**：把 `.so` 和软链接放进开发板的 `/usr/lib/` |

> **强烈推荐掌握 `$ORIGIN` 技巧**：  
> ```bash
> # 注意单引号防止 shell 把 $ORIGIN 当成环境变量展开！
> # 在 Makefile 中需要写成 '$$ORIGIN/lib'
> aarch64-linux-gnu-gcc main.c -I./install/include -L./install/lib -ljpeg \
>     -Wl,-rpath,'$ORIGIN/lib' -o jpeg_viewer
> ```
> 这样你在开发板上只需要把 `jpeg_viewer` 和旁边的 `lib/` 文件夹打包放任意目录，不用改板子 `/usr/lib`，也不用配 `LD_LIBRARY_PATH`，走到哪儿都能直接 `./jpeg_viewer` 运行！

### 3.4 进阶：显式运行时加载（`dlopen` / `dlsym` / `dlclose`）

除了编译时 `-lxxx` 隐式依赖动态库，Linux 还允许程序在运行到某一行代码时**按需手动加载 `.so`**（类似 Windows 的 `LoadLibrary`），这是浏览器插件、视频解码器按需加载、热更新架构的基石：

```c
#include <stdio.h>
#include <stdint.h>
#include <dlfcn.h>   /* 编译时需链接 -ldl */

typedef uint32_t (*rgb_fn_t)(uint8_t, uint8_t, uint8_t);

int main(void)
{
    void *handle = dlopen("./lib/libpixel.so.1", RTLD_LAZY);
    if (handle == NULL) {
        fprintf(stderr, "dlopen failed: %s\n", dlerror());
        return -1;
    }

    dlerror(); /* 清空历史错误状态 */
    rgb_fn_t conv = (rgb_fn_t)dlsym(handle, "pixel_rgb888_to_xrgb8888");
    const char *err = dlerror();
    if (err != NULL) {
        fprintf(stderr, "dlsym failed: %s\n", err);
        dlclose(handle);
        return -1;
    }

    printf("color = 0x%08X\n", conv(0xFF, 0x80, 0x00));
    dlclose(handle);
    return 0;
}
```

---

## 四、静态库 vs 动态库终极对比与常用排查工具

### 4.1 选型对比表

| 维度 | 静态库（`.a`） | 动态库（`.so`） |
| :--- | :--- | :--- |
| **链接时机** | 编译链接期打包进 ELF | 运行期由动态链接器加载 |
| **可执行文件体积** | 大（每个程序各含一份副本） | 小（仅保存符号引用与 PLT/GOT） |
| **多进程物理内存占用** | 高（N 个进程占 N 份代码内存） | 低（N 个进程共享 1 份物理代码页） |
| **运行依赖性** | 零外部依赖，拷贝单个文件即可运行 | 需确保目标板存在匹配版本及架构的 `.so` |
| **启动速度** | 略快（无动态重定位开销） | 略慢微秒~毫秒级（有延迟绑定开销） |
| **热更新/OTA 维护** | 差（改库必须重编所有上层应用） | 优（ABI 兼容时仅替换 `.so` 即可） |
| **嵌入式典型场景** | Bootloader、单文件工具、MCU 固件、规避板端缺失个别小库 | 完整嵌入式 Linux 应用（Qt/LVGL/OpenCV/FFmpeg/libjpeg） |

### 4.2 嵌入式工程师必备的二进制诊断 6 件套

交叉编译出了问题，千万不要靠猜，直接用工具看 ELF 文件真相：

```bash
# 1. 看架构与链接方式（第一时间确认有没有编成 x86-64！）
file ./jpeg_viewer ./install/lib/libjpeg.so.9.5.0

# 2. 查看动态库依赖列表与 RPATH/RUNPATH（交叉编译宿主机不能直接用 ldd，用 readelf！）
aarch64-linux-gnu-readelf -d ./jpeg_viewer | grep -E "NEEDED|RPATH|RUNPATH|SONAME"

# 3. 查看该可执行文件指定的动态链接器解释器路径（如果板子缺这个文件，运行会报奇怪的 "No such file or directory"）
aarch64-linux-gnu-readelf -l ./jpeg_viewer | grep interpreter

# 4. 查看静态库或动态库导出的函数符号（T = 代码段已定义全局符号，U = 未定义外部引用）
aarch64-linux-gnu-nm -D ./install/lib/libjpeg.so.9.5.0 | grep jpeg_read_header

# 5. 在开发板本地查看运行时到底找到了哪些库
ldd ./jpeg_viewer

# 6. 在开发板本地跟踪动态链接器的每一步搜索过程（排查找不到库的神器！）
LD_DEBUG=libs ./jpeg_viewer
```

> **架构师提醒**：切勿在 x86 宿主机上对 ARM 可执行文件运行 `ldd`！`ldd` 本质上是调用宿主机的动态链接器，对异构架构要么报错 `not a dynamic executable`，要么输出误导结果。宿主机排查交叉编译产物请一律使用 **`readelf -d`**！

---

## 五、JPEG 开源库（`libjpeg` / `libjpeg-turbo`）交叉编译与移植全流程

### 5.1 选型：`libjpeg`（IJG） vs `libjpeg-turbo`

| 特性 | IJG `libjpeg`（如 `v9e` / `v9f`） | `libjpeg-turbo`（如 `3.0.x`） |
| :--- | :--- | :--- |
| **构建系统** | 传统 Autotools（`./configure && make`） | CMake（`cmake && make`） |
| **性能表现** | 纯 C 标量实现（基准 1x） | 集成 **ARM NEON / x86 SIMD** 汇编加速（**解码快 2~6 倍！**） |
| **API 兼容性** | 标准 `jpeglib.h` | **100% 兼容 `libjpeg` API**（另附更易用的 TurboJPEG API） |
| **适用建议** | 课堂教学、极简环境理解 Autotools 移植三步曲 | **真实量产项目首选**（尤其是嵌入式带屏 UI、视频流抓拍） |

下面分别给出两套标准移植流程，你可以任选其一，**两套移植出来的库在第六章的 C 代码中几乎完全通用**。

### 5.2 移植前 3 项必做环境核对

在宿主机和开发板上确认三件事，避免做无用功：

```bash
# 【在 Ubuntu 宿主机】确认交叉编译器可用且版本正常
which aarch64-linux-gnu-gcc
aarch64-linux-gnu-gcc --version
# （如果你用的是 32 位 ARM 开发板如 i.MX6ULL/GEC6818 32位，则确认 arm-linux-gnueabihf-gcc）

# 【在开发板串口终端】确认目标板 CPU 架构与已有动态链接器
uname -m                  # aarch64 表示 64位 ARM；armv7l 表示 32位 ARM
ls -l /lib/ld-linux*      # 确认板端动态链接器路径（如 ld-linux-aarch64.so.1）
```

> **交叉编译铁律：绝对不要 `--prefix=/usr` 或 `sudo make install` 到宿主机系统目录！**  
> 如果把 ARM 架构的 `libjpeg.so` 装进了 Ubuntu 的 `/usr/lib`，会直接把宿主机的图形桌面和系统工具搞崩！一定要安装到**独立的自定义目录**（例如 `~/cross_libs/aarch64/libjpeg`）。

---

### 5.3 方案 A：IJG `libjpeg`（Autotools 经典三步曲移植）

**1. 下载并解压源码**

```bash
mkdir -p ~/cross_build && cd ~/cross_build
wget https://www.ijg.org/files/jpegsrc.v9f.tar.gz
tar -xzf jpegsrc.v9f.tar.gz
cd jpeg-9f
```

**2. 配置交叉编译参数（`./configure`）**

```bash
# 定义隔离安装目录（使用绝对路径！）
export INSTALL_DIR=$HOME/cross_libs/aarch64/libjpeg

# 【64位 ARM 开发板 (aarch64)】
./configure \
    --host=aarch64-linux-gnu \
    CC=aarch64-linux-gnu-gcc \
    AR=aarch64-linux-gnu-ar \
    RANLIB=aarch64-linux-gnu-ranlib \
    --prefix=$INSTALL_DIR \
    --enable-shared \
    --enable-static

# 【若是 32位 ARM 硬浮点开发板，只需将上方替换如下】：
# ./configure --host=arm-linux-gnueabihf CC=arm-linux-gnueabihf-gcc --prefix=$HOME/cross_libs/armhf/libjpeg --enable-shared --enable-static
```

> **核心参数解析**：
> * `--host=aarch64-linux-gnu`：告诉 Autotools，编译出来的二进制要在 `aarch64-linux-gnu` 架构的目标机上运行（触发交叉编译模式）。
> * `--prefix=...`：指定 `make install` 的最终输出目录（头文件、库文件、测试工具全部整齐归档于此）。
> * `--enable-shared --enable-static`：同时构建动态库 `.so` 和静态库 `.a`，按需选用。

**3. 编译与安装**

```bash
make -j$(nproc)
make install
```

**4. 检查安装产物目录结构**

```bash
tree $INSTALL_DIR
```
预期看到如下干净的目录：
```text
/home/longguan/cross_libs/aarch64/libjpeg/
├── bin/          # 自带测试工具：djpeg(解码), cjpeg(编码), rdjpgcom 等
├── include/      # 编译应用代码时用 -I 指向这里
│   ├── jconfig.h
│   ├── jerror.h
│   ├── jmorecfg.h
│   └── jpeglib.h
└── lib/          # 编译链接用 -L 指向这里；部署到开发板用这里的 .so
    ├── libjpeg.a
    ├── libjpeg.la
    ├── libjpeg.so -> libjpeg.so.9.6.0
    ├── libjpeg.so.9 -> libjpeg.so.9.6.0
    └── libjpeg.so.9.6.0
```

---

### 5.4 方案 B：`libjpeg-turbo`（CMake + ARM NEON 加速量产移植）

如果你追求极致解码帧率（例如 1024×600 LCD 流畅刷图或 MJPEG 摄像头流），强烈推荐移植 `libjpeg-turbo`：

**1. 获取源码**

```bash
cd ~/cross_build
git clone --depth 1 --branch 3.0.4 https://github.com/libjpeg-turbo/libjpeg-turbo.git
cd libjpeg-turbo
```

**2. 编写 CMake 交叉编译工具链文件 `aarch64-toolchain.cmake`**

```cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(CMAKE_AR aarch64-linux-gnu-ar)
set(CMAKE_RANLIB aarch64-linux-gnu-ranlib)

# 防止 CMake 误搜宿主机 /usr/lib 里的 x86 库
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
```

**3. 编译与安装**

```bash
mkdir build_aarch64 && cd build_aarch64
cmake -G "Unix Makefiles" \
    -DCMAKE_TOOLCHAIN_FILE=../aarch64-toolchain.cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=$HOME/cross_libs/aarch64/libjpeg-turbo \
    -DENABLE_SHARED=ON \
    -DENABLE_STATIC=ON \
    -DWITH_SIMD=ON \
    ..

make -j$(nproc)
make install
```
> **核查加速是否生效**：注意看 `cmake` 输出日志里是否包含 `-- SIMD extensions: arm64 (NEON)`，确认 NEON 汇编加速已开启！

---

### 5.5 验证产物架构与部署到开发板（防踩坑关键步骤）

#### 第一步：验明正身（宿主机执行）
```bash
file $HOME/cross_libs/aarch64/libjpeg/lib/libjpeg.so.9.6.0
```
**必须**看到类似输出：
```text
libjpeg.so.9.6.0: ELF 64-bit LSB shared object, ARM aarch64, version 1 (SYSV), dynamically linked, ...
```
如果看到 `x86-64`，说明交叉编译器没生效（通常是环境变量没传对），切勿拷贝到板子！

#### 第二步：正确打包部署到开发板（⚠️ 千万别丢失软链接！）

> **新手致命坑**：很多人通过 Windows 共享文件夹/U盘（FAT32/NTFS 不支持 Linux 软链接）或者直接用 `scp libjpeg.so*` 拷贝，结果把 3 个文件变成了 3 份一模一样的实体拷贝（体积暴涨 3 倍），或者只拷了 `libjpeg.so` 没拷 `libjpeg.so.9`，上板直接报 `cannot open shared object file: libjpeg.so.9`！

**工业级正确做法：使用 `tar` 打包保留符号链接与权限！**

```bash
# 【在 Ubuntu 宿主机】只打包动态库与软链接（-h 不要加！默认 tar 会保留软链接）
cd $HOME/cross_libs/aarch64/libjpeg/lib
tar -czf /tmp/libjpeg_aarch64.tar.gz libjpeg.so*

# 通过 scp / nfs / tftp / adb 传到开发板（以 scp 为例）
scp /tmp/libjpeg_aarch64.tar.gz root@192.168.1.100:/tmp/
```

```bash
# 【在开发板终端】
# 方式 1（系统级部署）：解压到板端 /usr/lib
tar -xzf /tmp/libjpeg_aarch64.tar.gz -C /usr/lib/
ls -l /usr/lib/libjpeg.so*
# 确认软链接箭头还在：
# libjpeg.so -> libjpeg.so.9.6.0
# libjpeg.so.9 -> libjpeg.so.9.6.0
# libjpeg.so.9.6.0

# 方式 2（绿色隔离部署，配合 -Wl,-rpath,'$ORIGIN/lib'）：解压到应用同级 lib/ 目录
mkdir -p /opt/my_app/lib
tar -xzf /tmp/libjpeg_aarch64.tar.gz -C /opt/my_app/lib/
```

---

## 六、`libjpeg` 核心编程模型与工业级实战（解码显示到 `/dev/fb0`）

### 6.1 为什么 JPEG 不能像 BMP 那样 `lseek` + `read`？

对比你之前写过的 BMP 显示代码与 JPEG 显示的本质差异：

| 对比项 | BMP 图片（如 `image.bmp`） | JPEG 图片（`.jpg` / `.jpeg`） |
| :--- | :--- | :--- |
| **数据格式** | 未压缩原始像素点阵（一张 1024×600 约 1.8MB） | 经过 YCbCr 采样 + DCT 变换 + 量化 + 霍夫曼编码压缩（同等画质仅 50~150KB） |
| **像素通道顺序** | 通常为 **BGR**（需手动重排成 RGB） | `libjpeg` 默认输出 **RGB**（`JCS_RGB`，`buf[0]=R, buf[1]=G, buf[2]=B`） |
| **行扫描方向** | 常见为**自底向上**（需做 `height - 1 - y` 翻转） | **自顶向下**（第 0 行就是屏幕最上面一行，无需翻转！） |
| **读取方式** | `lseek` 跳过文件头后直接 `read` | 必须通过 `libjpeg` 解码状态机逐行吐出像素（Scanline） |

### 6.2 `libjpeg` 解码核心状态机（7 步标准流）

```text
  [1] 初始化对象 & 注册安全错误处理器 (setjmp)
        │  jpeg_std_error() + jpeg_create_decompress()
        ▼
  [2] 绑定数据源 (文件流 / 内存缓冲区)
        │  jpeg_stdio_src(&cinfo, fp)  或  jpeg_mem_src(&cinfo, buf, len)
        ▼
  [3] 解析 JPEG 文件头 (获取原图宽/高/通道数)
        │  jpeg_read_header(&cinfo, TRUE)
        ▼
  [4] 配置输出参数 (可选：色彩空间 JCS_RGB、硬件友好缩放 1/2, 1/4, 1/8)
        │  cinfo.out_color_space = JCS_RGB;
        │  cinfo.scale_num = 1; cinfo.scale_denom = 2;
        ▼
  [5] 启动解压引擎 (计算输出尺寸 output_width / output_height)
        │  jpeg_start_decompress(&cinfo)
        ▼
  [6] 循环逐行读取解压后的像素数据 (内存占用极低：仅需 1 行缓冲！)
        │  while (cinfo.output_scanline < cinfo.output_height)
        │      jpeg_read_scanlines(&cinfo, &row_buf, 1);
        ▼
  [7] 结束解压并释放内部对象与行缓冲
           jpeg_finish_decompress(&cinfo) + jpeg_destroy_decompress(&cinfo)
```

> **嵌入式内存优势**：注意第 6 步！`libjpeg` 是**流式逐行解码**的。就算解码一张 4000×3000（36MB 原始 RGB）的超大图，你的程序也不需要 `malloc(36MB)`，只需要分配**一行像素的缓冲区**（`4000 * 3 = 12KB`），边解边画到 Framebuffer，极度省内存！

### 6.3 教材 Demo 常见 5 个“量产雷区”（Code Review 视角）

网上绝大多数 `libjpeg` 教程代码存在以下隐患，实际产品中必崩：
1. **硬编码屏幕分辨率和色深**：写死 `1024 * 600 * 4` 和每行步长 `1024`。换一块 800×480 或 1280×800 的屏，或者驱动有行对齐填充（`fix.line_length != xres * bpp/8`），画面立刻斜纹错位甚至段错误！必须用 `ioctl(FBIOGET_VSCREENINFO)` 和 `ioctl(FBIOGET_FSCREENINFO)` 动态获取。
2. **不检查边界裁剪（Clipping）**：如果打开一张 1920×1080 的 JPEG 直接往 1024×600 的 `mmap` 内存里写，瞬间越界写爆内存导致 `SIGSEGV` 段错误！
3. **默认错误处理直接 `exit(1)`**：`libjpeg` 默认的 `error_exit` 回调一旦遇到损坏的 `.jpg` 文件，会直接调用 `exit(EXIT_FAILURE)` **把你整个进程杀掉**！工业级代码必须覆写 `error_exit` 配合 `setjmp/longjmp` 优雅返回错误码。
4. **未处理非 RGB 图（如灰度图）**：部分 JPEG 是单通道灰度图（`output_components == 1`），若不做 `cinfo.out_color_space = JCS_RGB` 强制转换，按 3 字节步进读取会越界花屏。
5. **未关闭文件或泄漏 `malloc` 行缓冲**：错误路径提前 `return` 时忘了 `jpeg_destroy_decompress`、`free` 和 `fclose`。

### 6.4 工业级完整实战代码（分层解耦，可直接交叉编译运行）

VSCREENINFO)工程目录结构（HAL 显示层与 JPEG 解码业务层完全解耦）：

```text
jpeg_lcd_app/
├── include/
│   ├── fb_display.h       # LCD Framebuffer 显示适配层接口
│   └── jpeg_decoder.h     # JPEG 解码模块接口
├── src/
│   ├── fb_display.c       # 动态适配任意分辨率 / 32-bit ARGB & 16-bit RGB565
│   ├── jpeg_decoder.c     # 带 setjmp 防崩溃保护的 libjpeg 解码封装
│   └── main.c             # 命令行入口（支持坐标偏移、居中、缩放）
└── Makefile               # 一键切换 动态链接($ORIGIN) / 静态链接(libjpeg.a)
```

#### 1) `include/fb_display.h`

```c
#ifndef FB_DISPLAY_H
#define FB_DISPLAY_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    int       fd;
    uint8_t  *fb_mem;
    size_t    mem_size;
    uint32_t  width;        /* 可视宽度 (xres) */
    uint32_t  height;       /* 可视高度 (yres) */
    uint32_t  bpp;          /* 每像素位数 (16 / 24 / 32) */
    uint32_t  line_length;  /* 每行真实字节步长 (含驱动对齐填充!) */
    uint32_t  red_offset;
    uint32_t  green_offset;
    uint32_t  blue_offset;
} fb_device_t;

int  fb_open(fb_device_t *dev, const char *dev_path);
void fb_close(fb_device_t *dev);
void fb_clear(const fb_device_t *dev, uint8_t r, uint8_t g, uint8_t b);

/* 安全绘制单个 RGB888 像素（内置越界裁剪与色深自适应） */
void fb_draw_pixel(const fb_device_t *dev, int x, int y,
                   uint8_t r, uint8_t g, uint8_t b);

/* 高效批量绘制一整行 RGB888 扫描线（减少循环内分支判断） */
void fb_draw_rgb888_row(const fb_device_t *dev, int start_x, int y,
                        const uint8_t *rgb_row, uint32_t pixel_count);

#endif /* FB_DISPLAY_H */
```

#### 2) `src/fb_display.c`

```c
#include "fb_display.h"

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>

int fb_open(fb_device_t *dev, const char *dev_path)
{
    if (dev == NULL || dev_path == NULL) {
        return -1;
    }
    memset(dev, 0, sizeof(*dev));
    dev->fd = -1;

    int fd = open(dev_path, O_RDWR);
    if (fd < 0) {
        perror("[fb] open failed");
        return -1;
    }

    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) < 0 ||
        ioctl(fd, FBIOGET_FSCREENINFO, &finfo) < 0) {
        perror("[fb] ioctl screeninfo failed");
        close(fd);
        return -1;
    }

    /* 使用 finfo.line_length * yres 而非简单 xres * yres * 4，防止行对齐导致的画面斜纹 */
    size_t mem_size = (size_t)finfo.line_length * vinfo.yres;
    uint8_t *fb_mem = mmap(NULL, mem_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb_mem == MAP_FAILED) {
        perror("[fb] mmap failed");
        close(fd);
        return -1;
    }

    dev->fd           = fd;
    dev->fb_mem       = fb_mem;
    dev->mem_size     = mem_size;
    dev->width        = vinfo.xres;
    dev->height       = vinfo.yres;
    dev->bpp          = vinfo.bits_per_pixel;
    dev->line_length  = finfo.line_length;
    dev->red_offset   = vinfo.red.offset;
    dev->green_offset = vinfo.green.offset;
    dev->blue_offset  = vinfo.blue.offset;

    printf("[fb] Opened %s: %ux%u, %u bpp, stride=%u bytes (R:%u G:%u B:%u)\n",
           dev_path, dev->width, dev->height, dev->bpp, dev->line_length,
           dev->red_offset, dev->green_offset, dev->blue_offset);
    return 0;
}

void fb_close(fb_device_t *dev)
{
    if (dev == NULL) {
        return;
    }
    if (dev->fb_mem != NULL && dev->fb_mem != MAP_FAILED) {
        munmap(dev->fb_mem, dev->mem_size);
        dev->fb_mem = NULL;
    }
    if (dev->fd >= 0) {
        close(dev->fd);
        dev->fd = -1;
    }
}

void fb_draw_pixel(const fb_device_t *dev, int x, int y,
                   uint8_t r, uint8_t g, uint8_t b)
{
    if (dev == NULL || dev->fb_mem == NULL) {
        return;
    }
    if (x < 0 || y < 0 || (uint32_t)x >= dev->width || (uint32_t)y >= dev->height) {
        return; /* 越界安全裁剪 */
    }

    uint8_t *row_ptr = dev->fb_mem + (size_t)y * dev->line_length;
    if (dev->bpp == 32) {
        uint32_t color = ((uint32_t)r << dev->red_offset)   |
                         ((uint32_t)g << dev->green_offset) |
                         ((uint32_t)b << dev->blue_offset);
        ((uint32_t *)row_ptr)[x] = color;
    } else if (dev->bpp == 16) {
        uint16_t color = (uint16_t)((((uint16_t)r & 0xF8U) << 8) |
                                    (((uint16_t)g & 0xFCU) << 3) |
                                    (((uint16_t)b & 0xF8U) >> 3));
        ((uint16_t *)row_ptr)[x] = color;
    }
}

void fb_draw_rgb888_row(const fb_device_t *dev, int start_x, int y,
                        const uint8_t *rgb_row, uint32_t pixel_count)
{
    if (dev == NULL || dev->fb_mem == NULL || rgb_row == NULL) {
        return;
    }
    if (y < 0 || (uint32_t)y >= dev->height) {
        return;
    }

    /* 计算有效水平绘制区间，实现左右双边裁剪 */
    int src_offset = 0;
    int dst_x      = start_x;
    int draw_w     = (int)pixel_count;

    if (dst_x < 0) {
        src_offset = -dst_x;
        draw_w    += dst_x;
        dst_x      = 0;
    }
    if (dst_x >= (int)dev->width || draw_w <= 0) {
        return;
    }
    if (dst_x + draw_w > (int)dev->width) {
        draw_w = (int)dev->width - dst_x;
    }

    const uint8_t *src = rgb_row + (size_t)src_offset * 3U;
    uint8_t *row_ptr   = dev->fb_mem + (size_t)y * dev->line_length;

    if (dev->bpp == 32) {
        uint32_t *dst = (uint32_t *)row_ptr + dst_x;
        uint32_t ro = dev->red_offset;
        uint32_t go = dev->green_offset;
        uint32_t bo = dev->blue_offset;
        for (int i = 0; i < draw_w; ++i) {
            dst[i] = ((uint32_t)src[0] << ro) |
                     ((uint32_t)src[1] << go) |
                     ((uint32_t)src[2] << bo);
            src += 3;
        }
    } else if (dev->bpp == 16) {
        uint16_t *dst = (uint16_t *)row_ptr + dst_x;
        for (int i = 0; i < draw_w; ++i) {
            dst[i] = (uint16_t)((((uint16_t)src[0] & 0xF8U) << 8) |
                                (((uint16_t)src[1] & 0xFCU) << 3) |
                                (((uint16_t)src[2] & 0xF8U) >> 3));
            src += 3;
        }
    }
}

void fb_clear(const fb_device_t *dev, uint8_t r, uint8_t g, uint8_t b)
{
    if (dev == NULL || dev->fb_mem == NULL) {
        return;
    }
    for (uint32_t y = 0; y < dev->height; ++y) {
        for (uint32_t x = 0; x < dev->width; ++x) {
            fb_draw_pixel(dev, (int)x, (int)y, r, g, b);
        }
    }
}
```

#### 3) `include/jpeg_decoder.h`

```c
#ifndef JPEG_DECODER_H
#define JPEG_DECODER_H

#include "fb_display.h"

typedef struct {
    int      pos_x;       /* 左上角 X 坐标（center=1 时忽略） */
    int      pos_y;       /* 左上角 Y 坐标（center=1 时忽略） */
    int      center;      /* 1: 自动居中显示；0: 按 pos_x/pos_y 绘制 */
    unsigned scale_denom; /* 缩小分母：支持 1(原图), 2(1/2), 4(1/4), 8(1/8) */
} jpeg_draw_opt_t;

/* 从文件解码 JPEG 并直接渲染到 Framebuffer，成功返回 0，失败返回 -1 */
int jpeg_draw_file_to_fb(const fb_device_t *fb,
                         const char *jpeg_path,
                         const jpeg_draw_opt_t *opt);

#endif /* JPEG_DECODER_H */
```

#### 4) `src/jpeg_decoder.c`（工业级错误隔离与资源清理示范）

```c
#include "jpeg_decoder.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <jpeglib.h>   /* 必须在 <stdio.h> 之后包含！libjpeg 内部依赖 FILE 类型 */

/* 扩展 libjpeg 错误结构体，利用 setjmp/longjmp 替代默认的 exit() 杀进程行为 */
typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf               setjmp_buf;
    char                  last_err_msg[JMSG_LENGTH_MAX];
} jpeg_safe_err_t;

static void jpeg_safe_error_exit(j_common_ptr cinfo)
{
    jpeg_safe_err_t *myerr = (jpeg_safe_err_t *)cinfo->err;
    (*cinfo->err->format_message)(cinfo, myerr->last_err_msg);
    longjmp(myerr->setjmp_buf, 1);
}

int jpeg_draw_file_to_fb(const fb_device_t *fb,
                         const char *jpeg_path,
                         const jpeg_draw_opt_t *opt)
{
    if (fb == NULL || jpeg_path == NULL) {
        return -1;
    }

    FILE *fp = fopen(jpeg_path, "rb");
    if (fp == NULL) {
        perror("[jpeg] fopen failed");
        return -1;
    }

    /* 注意：跨越 setjmp 后被修改的局部变量需声明为 volatile 防止编译器优化异常 */
    unsigned char *volatile row_buf = NULL;
    int volatile ret = -1;

    struct jpeg_decompress_struct cinfo;
    jpeg_safe_err_t jerr;
    memset(&cinfo, 0, sizeof(cinfo));

    /* 步骤 1：绑定自定义安全错误处理 */
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpeg_safe_error_exit;

    if (setjmp(jerr.setjmp_buf) != 0) {
        /* libjpeg 内部遇到损坏文件或解码异常时会跳到这里，绝不会杀掉进程 */
        fprintf(stderr, "[jpeg] Decode error in '%s': %s\n",
                jpeg_path, jerr.last_err_msg);
        goto cleanup;
    }

    jpeg_create_decompress(&cinfo);

    /* 步骤 2：绑定文件数据源 */
    jpeg_stdio_src(&cinfo, fp);

    /* 步骤 3：读取文件头 */
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        fprintf(stderr, "[jpeg] Invalid JPEG header: %s\n", jpeg_path);
        goto cleanup;
    }

    /* 步骤 4：设置解码参数（强制输出 RGB888；按需启用硬件友好的快速整数 IDCT 与缩放） */
    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method      = JDCT_IFAST;
    if (opt != NULL && (opt->scale_denom == 2 || opt->scale_denom == 4 || opt->scale_denom == 8)) {
        cinfo.scale_num   = 1;
        cinfo.scale_denom = opt->scale_denom;
    }

    /* 步骤 5：启动解压，此后 output_width / output_height 生效 */
    if (!jpeg_start_decompress(&cinfo)) {
        fprintf(stderr, "[jpeg] jpeg_start_decompress failed\n");
        goto cleanup;
    }

    printf("[jpeg] '%s': orig=%ux%u -> out=%ux%u, comp=%d\n",
           jpeg_path, cinfo.image_width, cinfo.image_height,
           cinfo.output_width, cinfo.output_height, cinfo.output_components);

    /* 计算绘制起始位置 */
    int start_x = 0;
    int start_y = 0;
    if (opt != NULL) {
        if (opt->center) {
            start_x = ((int)fb->width  - (int)cinfo.output_width)  / 2;
            start_y = ((int)fb->height - (int)cinfo.output_height) / 2;
        } else {
            start_x = opt->pos_x;
            start_y = opt->pos_y;
        }
    }

    /* 仅分配单行像素缓冲区，内存开销极小 */
    size_t row_stride = (size_t)cinfo.output_width * (size_t)cinfo.output_components;
    row_buf = (unsigned char *)malloc(row_stride);
    if (row_buf == NULL) {
        perror("[jpeg] malloc row_buf failed");
        goto cleanup;
    }

    /* 步骤 6：逐行解码并直接写入 Framebuffer */
    while (cinfo.output_scanline < cinfo.output_height) {
        unsigned char *row_ptr = row_buf;
        int cur_y = start_y + (int)cinfo.output_scanline;

        jpeg_read_scanlines(&cinfo, &row_ptr, 1);

        /* 只有当扫描行落在屏幕可视 Y 范围内才写入显存 */
        if (cur_y >= 0 && (uint32_t)cur_y < fb->height) {
            fb_draw_rgb888_row(fb, start_x, cur_y, row_buf, cinfo.output_width);
        }
    }

    /* 步骤 7：正常结束解压 */
    jpeg_finish_decompress(&cinfo);
    ret = 0;

cleanup:
    if (row_buf != NULL) {
        free(row_buf);
    }
    jpeg_destroy_decompress(&cinfo);
    fclose(fp);
    return ret;
}
```

#### 5) `src/main.c`

```c
#include <stdio.h>
#include <stdlib.h>
#include "fb_display.h"
#include "jpeg_decoder.h"

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <image.jpg> [scale_denom: 1|2|4|8]\n", argv[0]);
        return 1;
    }

    fb_device_t fb;
    if (fb_open(&fb, "/dev/fb0") != 0) {
        return 1;
    }

    /* 先清屏为深灰色，避免显示小图时残留旧画面 */
    fb_clear(&fb, 0x18, 0x18, 0x18);

    jpeg_draw_opt_t opt = {
        .pos_x       = 0,
        .pos_y       = 0,
        .center      = 1,
        .scale_denom = (argc >= 3) ? (unsigned)atoi(argv[2]) : 1U,
    };

    int ret = jpeg_draw_file_to_fb(&fb, argv[1], &opt);
    fb_close(&fb);
    return (ret == 0) ? 0 : 1;
}
```

#### 6) 工程级 `Makefile`（一键切换动态链接 / 局部静态链接）

```makefile
# 交叉工具链前缀（留空则在宿主机本机编译；32位板可改为 arm-linux-gnueabihf-）
CROSS_COMPILE ?= aarch64-linux-gnu-
CC            := $(CROSS_COMPILE)gcc

# 指向第五章交叉编译安装出来的 libjpeg 目录
JPEG_DIR      ?= $(HOME)/cross_libs/aarch64/libjpeg

TARGET        := jpeg_viewer
SRCS          := src/main.c src/fb_display.c src/jpeg_decoder.c
CFLAGS        := -O2 -Wall -Wextra -I./include -I$(JPEG_DIR)/include

# 模式 1（默认）：动态链接 libjpeg.so，并写入 $ORIGIN/lib 运行路径
LDFLAGS_DYN   := -L$(JPEG_DIR)/lib -Wl,-rpath,'$$ORIGIN/lib'
LIBS_DYN      := -ljpeg

# 模式 2：局部静态链接 libjpeg.a（libc 仍保持动态链接，单文件免部署 libjpeg.so！）
LIBS_STATIC   := $(JPEG_DIR)/lib/libjpeg.a

.PHONY: all dynamic static clean check

all: dynamic

dynamic:
	$(CC) $(CFLAGS) $(SRCS) $(LDFLAGS_DYN) $(LIBS_DYN) -o $(TARGET)
	@echo "==> 动态链接版本已生成: $(TARGET)"

static:
	$(CC) $(CFLAGS) $(SRCS) $(LIBS_STATIC) -o $(TARGET)_static_jpeg
	@echo "==> 局部静态链接版本已生成: $(TARGET)_static_jpeg"

check:
	file $(TARGET)* 2>/dev/null || true
	$(CROSS_COMPILE)readelf -d $(TARGET) 2>/dev/null | grep -E "NEEDED|RPATH|RUNPATH" || true

clean:
	rm -f $(TARGET) $(TARGET)_static_jpeg
```

**编译与运行验证命令**：

```bash
# 1. 编译动态链接版（推荐日常开发）
make dynamic && make check

# 2. 编译局部静态链接版（仅静态打包 libjpeg.a，板端无需拷贝 libjpeg.so）
make static

# 3. 拷贝到开发板运行（若用动态版且用了 $ORIGIN，确保同级有 lib/libjpeg.so*）
./jpeg_viewer test.jpg        # 原尺寸居中显示
./jpeg_viewer big_4k.jpg 4    # 1/4 缩小后居中显示，速度飞快！
```

---

## 七、进阶拓展：内存直解（结合网络编程）与 JPEG 编码压缩

### 7.1 内存直解 `jpeg_mem_src`（网络编程 + 多线程收图核心）

结合你当前正在学习的 **Linux 网络编程**，如果开发板通过 TCP/HTTP 收到了一张 JPEG 图片的字节流（放在 `uint8_t *rx_buf`, 长度 `rx_len`），**千万不要傻傻地先写进 Flash 变成临时文件再 `fopen` 读取**（既拖慢帧率，又狂耗 eMMC/NAND Flash 寿命！）。

直接把 `jpeg_stdio_src(&cinfo, fp)` 替换为 **`jpeg_mem_src`**：

```c
/* 直接从内存缓冲区解码，零磁盘 I/O！ */
jpeg_mem_src(&cinfo, rx_buf, (unsigned long)rx_len);
```
其余 `jpeg_read_header` → `jpeg_start_decompress` → `jpeg_read_scanlines` 流程**完全一模一样**！

### 7.2 RGB 压缩为 JPEG（V4L2 摄像头抓拍 / 屏幕截屏推流核心）

当你需要把显存 `/dev/fb0` 截屏或摄像头采集的 RGB888 帧压缩成 `.jpg`（或压缩到内存缓冲区通过 Socket 发出去）时，使用 `jpeg_compress_struct`：

```c
#include <stdio.h>
#include <stdint.h>
#include <jpeglib.h>

/* 将内存中的 RGB888 图像压缩保存为 JPEG 文件，quality: 1~100（常用 75~85） */
int rgb888_encode_to_jpeg(const char *out_path,
                          const uint8_t *rgb_data,
                          uint32_t width, uint32_t height,
                          int quality)
{
    FILE *fp = fopen(out_path, "wb");
    if (fp == NULL) {
        return -1;
    }

    struct jpeg_compress_struct cinfo;
    struct jpeg_error_mgr jerr;

    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, fp);        /* 若想压缩到内存，改用 jpeg_mem_dest(&cinfo, &out_buf, &out_size) */

    cinfo.image_width      = width;
    cinfo.image_height     = height;
    cinfo.input_components = 3;
    cinfo.in_color_space   = JCS_RGB;

    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);

    jpeg_start_compress(&cinfo, TRUE);

    size_t row_stride = (size_t)width * 3U;
    while (cinfo.next_scanline < cinfo.image_height) {
        JSAMPROW row_pointer = (JSAMPROW)(rgb_data + (size_t)cinfo.next_scanline * row_stride);
        jpeg_write_scanlines(&cinfo, &row_pointer, 1);
    }

    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    fclose(fp);
    return 0;
}
```

---

## 八、高频排错速查表与工程师自检清单

### 8.1 7 大经典报错速查表

| 现象 / 报错信息 | 底层根因 | 一秒修复方案 |
| :--- | :--- | :--- |
| `libjpeg.so: file format not recognized` 或 `skipping incompatible libjpeg.so` | 交叉编译了主程序，但 `-L` 指向了 x86 宿主机的库（或反过来） | 用 `file` 同时检查可执行文件与 `.so` 架构，确保同为 `ARM aarch64`（或同为 `ARM 32-bit`） |
| `error while loading shared libraries: libjpeg.so.9: cannot open shared object file` | 板端运行期动态链接器找不到对应的 `SONAME` | 1. 确认板端 `/usr/lib` 或 `$ORIGIN/lib` 下有 `libjpeg.so.9` 软链接；<br>2. 用 `LD_DEBUG=libs ./app` 看具体搜了哪几个目录 |
| 板端执行 `./app` 报 `sh: ./app: not found`（明明文件存在且有 `+x` 权限！） | **动态链接器路径不匹配**（例如程序要求 `/lib/ld-linux-aarch64.so.1`，但板端只有 32 位或 musl 解释器） | 用 `readelf -l ./app \| grep interpreter` 核对程序要求的解释器路径与板端 `/lib/` 是否一致 |
| `undefined reference to 'jpeg_CreateDecompress'` | 1. `-ljpeg` 写在了 `.c` 文件前面；<br>2. C++ 代码里 `#include <jpeglib.h>` 没加 `extern "C"`（老版本头文件） | 把 `-ljpeg` 放到命令最后；C++ 中用 `extern "C" { #include <jpeglib.h> }` 包裹 |
| `JPEG parameter struct mismatch: library thinks size is 632, caller expects 656` | **头文件与 `.so` 版本不匹配！**（编译时 `-I` 用了 A 版本 `jpeglib.h`，运行时却加载了板子上自带的 B 版本 `libjpeg.so`） | 统一 `-I` 和板端 `.so` 来源，或者使用 `libjpeg.a` 局部静态链接彻底消除版本冲突 |
| 屏幕显示**红蓝颜色互换**（人脸变阿凡达蓝） | 像素打包时 R 和 B 的位偏移写反（BGR vs RGB） | 不要写死 `r<<16 \| g<<8 \| b`，直接读取 `vinfo.red.offset / green.offset / blue.offset`（见本文 `fb_display.c`） |
| 画面呈现**斜条纹/错位撕裂** | 每行显存跨度写成了 `width * 4`，忽略了驱动内存对齐填充（Padding） | 每行首地址必须按 `fb_mem + y * finfo.line_length` 计算 |

### 8.2 工程师实战自检清单（交付前必核）

- [ ] **架构一致性**：`file` 验证所有 `.o`、`.a`、`.so` 和可执行文件均为目标板架构。
- [ ] **宿主环境隔离**：交叉编译的 `--prefix` 是否完全独立于 `/usr/lib`、`/usr/include`？
- [ ] **软链接完整性**：传输 `.so` 到开发板时是否使用 `tar` 或 `cp -a` 保持了 `SONAME` 软链接？
- [ ] **防御性解码**：传入一个故意截断或改名成 `.jpg` 的文本文件，你的程序是**优雅打印错误并返回**，还是直接崩溃退出？
- [ ] **内存与越界安全**：传入一张比屏幕分辨率更大（如 4K）的 JPEG，程序是否安全裁剪而不触发段错误？

### 8.3 进阶思考题（打通你正在学的“进程/线程 + 网络编程”）

1. **生产者-消费者模型实战**：假设开发板通过 TCP Socket 持续接收来自上位机（或网络摄像头）的 MJPEG 帧流（每秒 30 帧），如何在你刚学过的**多线程 + 互斥锁/条件变量**框架下设计“网络接收线程 → 双缓冲队列 → `libjpeg-turbo` 解码上屏线程”？如果解码慢于接收，队列满了应该**阻塞等待**还是**丢弃旧帧**？为什么？
2. **排查演练**：如果客户现场的开发板反馈“某张用户上传的 JPEG 图片一打开界面就黑屏重启”，你手头只有串口终端，第一步怎么定位是不是 `libjpeg` 默认 `error_exit` 导致的？
