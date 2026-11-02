# Day1 · Test4 排错笔记：字符串拼接（"ABC" + "DEF"）

- 日期：2026-10-13
- 对应代码：`Day1/Test4/Test.c`
- 任务目标：把两组自定义字符串拼接成 `ABCDEF` 输出

## 一、现象

- 编译**零警告**（`gcc -Wall -Wextra` 也不报）；
- 运行后**没有任何输出**，退出码 0；
- 预期应输出 `ABCDEF`。

又是一个"静默无输出"，但这次的根源和 Test3 完全不同：**该走的代码根本没走到**（死代码），不是数据问题。

## 二、五个出错点

### 出错点 1（最严重）：指针被字符串字面量覆盖，堆内存泄漏

```c
char *InPut_One = malloc(BUF_SIZE);   // 申请了堆内存
...
InPut_One = "ABC";                    // 错！指针被整个替换成字面量地址
InPut_Two = "DEF";                    // 错！
```

实测指针地址变化：

```
malloc 后:       One=0x5fc6449fd010  Two=0x5fc6449fd030  Out=0x5fc6449fd050
赋 "ABC"/"DEF" 后: One=0x5fc632a29032  Two=0x5fc632a29036
```

地址一变，原来 malloc 的堆地址**永久丢失**——那 40 字节再也无法 `free`，泄漏了。
更危险的是：如果最后照着 Test2/Test3 的习惯写了 `free(InPut_One);`，
现在会变成 **free 一个字符串字面量**，直接崩溃（未定义行为）。
这次没写 free 反而"躲过"了崩溃，但两个错误都真实存在。

**正确做法**：指针是堆内存的唯一句柄，赋值要用 `strcpy` 拷"内容"进去，而不是替换指针：

```c
strcpy(InPut_One, "ABC");
strcpy(InPut_Two, "DEF");
```

### 出错点 2：`strlen(…)-1` —— 长度和下标混淆，最后一个字符丢失

```c
int len_one = strlen(InPut_One) - 1;   // strlen("ABC")=3，减 1 变成 2
int len_two = strlen(InPut_Two) - 1;   // 同理
```

`strlen` 本来就**不数结尾的 '\0'**：`strlen("ABC") == 3`。
这里 `len_one` 用作**循环次数/边界**，就该是完整的 3；
减 1 是 Test3 里"求**最后一个下标**"才需要的操作，用法被搬错了地方。

实测：`strlen=3 但 len_one=2 → i 只到 1`，所以 `'C'` 和 `'F'` 根本不会被复制。

**记住区分**：长度（`strlen`）用于循环次数；最后一个下标 = 长度 - 1，只在下标计算时用。

### 出错点 3：死代码 —— `i < len` 的循环里判 `'\0'`，分支永远不成立

```c
for (int i = 0; i < len_one; i++) {
    ...
    if (InPut_One[i] == '\0') {   // 永远为假！
```

循环条件保证了 `i` 永远小于 `len_one`（而 `len_one` < 字符串长度），
所以 `InPut_One[i]` 读到的**只会是有效字符，绝不可能碰到 '\0'**。
实测："`if` 分支执行过吗：**从来没有**"。

后果：拼接的第二段、终止符 `'\0'`、`printf`、`return` 全部锁在这个进不去的分支里
——这就是"运行零输出"的直接原因。里层的 `if (InPut_Two[j] == '\0')` 同理，也是死的。

**要么按长度循环**（`for i < len`，不需要判 '\0'），
**要么按 '\0' 循环**（`while (p[i] != '\0')`，不需要长度）。两者混用必然出死代码。

### 出错点 4：写入位置管理错误（三处叠加）

```c
for (int i = 0; i < len_one; i++)
{
    int flag = len_one + len_two;   // ① 每个字符串段起点应 = 已写字符数，不是 len1+len2
    int flag_two = 0;               // ② 声明在循环体内 → 每轮重置为 0
    OutPut[flag_two] = InPut_One[i];// ③ 两轮都写进 OutPut[0]，'A' 被 'B' 覆盖
```

- ② `flag_two` 在循环体内声明，**每轮循环都重新变成 0**，`flag_two++` 的结果活不过这一轮。
  实测：第 0 轮写 OutPut[0]='A'，第 1 轮又写 OutPut[0]='B'，最终只剩 'B'。
- 内层循环里 `OutPut[flag] = InPut_Two[j];` 的 `flag` **从不自增**——如果这段代码活着，
  会把第二组字符串的每个字符都写进同一个格子里。
- 起点 `len_one + len_two` 概念上就不对：第二段应接在第一段**结尾之后**，
  即下标 `len_one` 处（3），不是 `len_one + len_two`（4）。

**稳的写法**：全程用一个"只增不减"的写指针 `k`，每写入一个字符就 `k++`，
最后 `OutPut[k] = '\0'`。不需要任何"分段起点计算"。

### 出错点 5：成功路径没有 free

程序结尾直接 `return 0`，三块 malloc 全部没有释放。
（且由于出错点 1，此时 `InPut_One/Two` 已指向字面量，**想 free 也 free 不了**——
必须先修好 1 才行。）每个 malloc 都要配一个 free，成功路径也别忘了。

## 三、修正后的代码（已编译验证，输出 `ABCDEF`）

### 写法一：手动逐字符拼接（贴合本练习）

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUF_SIZE 20

int main(void) {
    char *InPut_One = malloc(BUF_SIZE);
    char *InPut_Two = malloc(BUF_SIZE);
    char *OutPut = malloc(BUF_SIZE * 2);
    if (InPut_One == NULL || InPut_Two == NULL || OutPut == NULL) {
        free(InPut_One); free(InPut_Two); free(OutPut);
        return 1;
    }

    strcpy(InPut_One, "ABC");   // 拷贝"内容"进堆内存，指针本身不动
    strcpy(InPut_Two, "DEF");

    int len_one = strlen(InPut_One);   // 长度就是 3，不减 1
    int len_two = strlen(InPut_Two);

    int k = 0;                          // 统一的写指针，只往后走
    for (int i = 0; i < len_one; i++) { OutPut[k] = InPut_One[i]; k++; }
    for (int j = 0; j < len_two; j++) { OutPut[k] = InPut_Two[j]; k++; }
    OutPut[k] = '\0';                   // 全部拼完，统一加终止符

    printf("%s\n", OutPut);             // ABCDEF

    free(InPut_One);
    free(InPut_Two);
    free(OutPut);
    return 0;
}
```

### 写法二：库函数一句拼接

```c
strcpy(OutPut, InPut_One);   // 先把第一段复制过去
strcat(OutPut, InPut_Two);   // 再把第二段接到末尾（strcat 自己找到 '\0' 位置）
```

两种写法都实测输出 `ABCDEF`。手写版适合练基本功，库函数版是日常写法。

## 四、如何避免这类问题

1. **malloc 的返回值是堆内存的唯一句柄，绝不能再用 `=` 赋给别的地址。**
   要写入内容就用 `strcpy` / 逐字符写。检验方法：malloc 之后立刻问自己"将来谁负责 free 这块内存"。
2. **长度用 `strlen`（不减 1）；最后一个下标才减 1。** 两者写混是最高频的错误之一。
3. **`'\0'` 判断和按长度循环不要混用。** 写 `while (p[i] != '\0')` 就不要再写 `i < len`；
   写 `for (i < len)` 就不要再判 `'\0'`——混用必然产生永远进不去的分支。
4. **写位置只用一个持续递增的指针 `k`**，写一个字符 `k++` 一次；最后 `OutPut[k]='\0'`。
   不要想在循环外"预算好"每个段的起点。
5. **注意变量的寿命**：写在循环体里的 `int flag_two = 0;` 每轮都会重置；
   需要跨轮保存的计数要放在循环外面。
6. **每个 malloc 配一个 free**，失败路径和成功路径都要放。
7. **写完自检**：对每个 `if` 问"什么输入能让这个条件成立？"；
   对程序问"它最后应该输出什么？实际输出了吗？"——这次要求输出 `ABCDEF` 而实际什么都没有，
   说明流程根本没走通，绝对不能算"没问题"。
8. **这类错误编译器不会报。** 指针类型兼容、逻辑不可达，`-Wall -Wextra` 全程零警告。
   只能靠手动推演 + 用 `fprintf(stderr, ...)` 在关键分支里打点。

## 五、一句话总结

这次是"**编译零警告 + 运行零输出**"：指针被字面量覆盖（泄漏隐患）、`strlen-1` 丢字符、
`'\0'` 分支因循环边界永远不可达——拼接逻辑整段落进死区，所以什么都没打印。
和 Test3 合起来看：**"没有输出"背后可能是完全不同的原因，要用证据（分支打点、字节检查）去定位，不能靠猜。**
