# Day4 · Test1 排错笔记：学生成绩统计程序"段错误、零输出"

- 日期：2026-10-16
- 对应代码：`Day4/Struct-Practice/Test1/Test.c`
- 对应题目：`Day4/Struct-Practice/练习题.md` 编程题 1（学生成绩统计）

## 一、现象

编译能过（但有 3 条警告），运行时**立刻段错误（核心已转储）**，一个字节都没输出。

实测命令与结果：

```bash
gcc -Wall -Wextra Test.c -o /tmp/repro
# 编译成功（exit 0），但有 3 条警告（见下）

printf '3\n1001 Tom 85\n1002 Jerry 92\n1003 Spike 78\n' | ./repro   # 段错误，exit=139
printf '3\n1001, Tom, 85\n1002, Jerry, 92\n...\n'        | ./repro   # 段错误，exit=139
```

- exit = 139 = 128 + 11，即被 SIGSEGV（段错误）杀死：程序访问了不属于它的内存。
- **空格分隔、逗号分隔两种输入都崩** → 崩溃与输入内容无关，是程序自身的结构性问题。

编译器的 3 条警告（本轮已经直接点名了 2 处 bug）：

```
Test.c:30: warning: comparison of integer expressions of different signedness:
              'size_t' ... and 'int' [-Wsign-compare]
Test.c:33: warning: this 'if' clause does not guard... [-Wmisleading-indentation]
Test.c:36: warning: this 'if' clause does not guard... [-Wmisleading-indentation]
```

ASan（地址消毒器）精确定位（命令：`gcc -g -fsanitize=address Test.c -o repro_asan && ./repro_asan`）：

```
ERROR: AddressSanitizer: dynamic-stack-buffer-overflow
WRITE of size 4 ...
#3 main .../Test.c:21
SUMMARY: AddressSanitizer: dynamic-stack-buffer-overflow Test.c:21 in main
```

**第 21 行的 scanf 往数组外面写数据**——这就是病根的第一现场。

## 二、出错点逐条分析

### 出错点 1（核心）：读入循环把 Flag 既当计数器又当数组下标

```c
int Flag;  scanf("%d", &Flag);   // Flag = 3（学生条数）
Sutdent_T student[Flag];         // 合法下标只有 0、1、2

while (Flag >= 0) {              // ← 病根在这里
    scanf(..., &student[Flag].Student_ID, ...);
    Flag--;
}
```

把 Flag = 3 的循环过程逐轮写出来：

| 轮次 | 进循环时 Flag | 写到哪里 | 读入的记录 |
|------|--------------|----------|-----------|
| 1 | 3 | **student[3]（越界！）** | 第 1 条 |
| 2 | 2 | student[2] | 第 2 条 |
| 3 | 1 | student[1] | 第 3 条 |
| 4 | 0 | student[0] | **第 4 条（多要了一条）** |
| 退出 | -1 | —— | 循环结束，Flag 停在 -1 |

一句话里藏了四个问题：

1. **越界写**：3 个元素下标最大是 2，第一轮就写 student[3]（ASan 报的就是这里）。越界写是未定义行为，可能踩坏别的变量，这次直接为后面的崩溃埋了雷；
2. **多读一条**：`Flag >= 0` 一共转 4 圈（3→2→1→0），输入比题面多一条才行，否则最后一次 scanf 失败、student[0] 是没写过的垃圾值；
3. **倒序存放**：第 1 条记录进了 student[3]（越界），数组里剩下的顺序全反了；
4. **Flag 被用废**：循环结束时 Flag = -1，"学生条数"这个信息在这个变量里已经没了。

正确套路：**下标从 0 正着数到 n-1，计数器用完就丢**——

```c
for (int i = 0; i < n; i++) {
    scanf("%d %s %d", &student[i].Student_ID,
                      student[i].Student_Name,
                      &student[i].Student_Score);
}
```

正好 n 圈、正序、不越界；"个数"另外存一个变量 n 专门用。

### 出错点 2：for 循环的条件是"已经是 -1 的 Flag"，又撞上 size_t 无符号陷阱

```c
for (size_t i = 0; i < Flag; i++)   // 此刻 Flag == -1
```

这是真正让程序"死循环 → 踩到未映射内存 → 段错误"的一句：

- 上一段循环结束时 Flag 已经是 **-1**；
- i 是 `size_t`（无符号），比较时 int 的 -1 被转换成无符号数：**-1 → 18446744073709551615**（SIZE_MAX）；
- 于是条件等价于 `i < 18446744073709551615`，几乎是永远成立 → 循环停不下来，i 一路涨，`student[i]` 一路读数组外面的内存，直到踩进没映射的地址 → **段错误**。

编译器也警告了这一点：`-Wsign-compare: comparison of integer expressions of different signedness`。

顺带：i = 0 那一轮，`student[i - 1]` 是 `student[(size_t)-1]`，也是越界读（回绕到数组前面 28 字节处）。

修复：循环上界用真正的"个数"（例如 `Flag_Cpy` 或另起的变量），并且初学阶段循环变量一律用 `int`：

```c
for (int i = 0; i < n; i++)
```

### 出错点 3：scanf 格式串里的逗号是"字面量"，不是分隔符

```c
scanf("%d, %s, %d", ...);   // 要求输入必须写成 "1001, Tom, 85"
```

scanf 格式串里，**非 % 开头的普通字符必须和输入逐字对上**（空格例外：代表"跳过任意空白"）。

- 题面样例是空格分隔（`1001 Tom 85`）→ 读入学号后遇到逗号对不上，scanf 提前返回 1，**姓名和成绩根本没写进结构体**（保持未初始化的垃圾值）；
- 就算输入真加了逗号，读入循环本身的问题（出错点 1）依然存在，照样崩。

修复：`scanf("%d %s %d", ...)`。

顺带：`%s` 读姓名不加 `&` —— **这点写对了** ✓（数组名本身就是地址）。

### 出错点 4：if 忘了花括号，赋值语句"脱管"

```c
if (student[i].Student_Score > student[i - 1].Student_Score)
    strcpy(Num_Max_Name, student[i].Student_Name);
    Num_Max_Score = student[i].Student_Score;   // ← 不在 if 里面！每轮都执行
```

C 语言的 if 只管**下一条语句**。这里 strcpy 被管着，而 `Num_Max_Score = ...` 是一条独立语句，**无论条件真假都会执行**——"最高分"最终会被赋成最后一条记录的分数（如果循环能正常跑完的话），而不是最大的那个。

gcc 专门为这种坑发明了一个警告：`-Wmisleading-indentation: this 'if' clause does not guard...`（"缩进看起来被 if 管着，其实没有"）。

修复：**if 一律加花括号**，哪怕只有一条语句。省一行，换来的是这种静默的逻辑错误。

### 出错点 5："找最值"的逻辑本身不成立

```c
if (student[i].Student_Score > student[i - 1].Student_Score)   // 和前一个比
```

拿"当前学生"和"前一个学生"比，只能判断"比前一个大"，**不是"比之前所有都大"**。

反例（递减序列 92, 85, 78）：没有任何一轮满足"比前一个大"，最大值永远找不到。

配套的两个问题：

- `Num_Max_Score = 0; Num_Min_Score = 0;`——min 初值 0 意味着"没有人比 0 小的话最小值就停在 0"；
- `Num_Max_Name` / `Num_Min_Name` 是两个没赋初值的数组，**如果一次都没 strcpy 过，打印它们就是打印未初始化内存**（垃圾）。

正确套路："打擂台"——**先立擂主（第 0 个学生），从下标 1 开始逐个挑战**；要配套输出姓名时，记录擂主的**下标**，名字和分数永远配套：

```c
int max_i = 0, min_i = 0;
for (int i = 1; i < n; i++) {
    if (student[i].Student_Score > student[max_i].Student_Score) max_i = i;
    if (student[i].Student_Score < student[min_i].Student_Score) min_i = i;
}
/* 用的时候：student[max_i].Student_Name / student[max_i].Student_Score */
```

### 出错点 6：平均分是整数除法，输出格式和样例对不上

```c
printf("平均分: %d", Num_Add / Flag_Cpy);
```

- 两个 int 相除是**整数除法**，85.0 会被截成 85；题面要求保留 1 位小数 →
  `printf("平均分: %.1f\n", (double)Num_Add / n);`（分子转 double，除法就变成浮点除法）
- 三行 printf 都没有 `\n` → 输出会粘成一行（Day1 笔记第七节复习：stdout 行缓冲，没有换行的内容要等程序退出才刷出来）
- 样例是 `最高分: Jerry (92)`——名字和括号之间**有一个空格**，你的 `"%s(%d)"` 少一个，输出格式要和样例逐字符对上

### 附带问题 A：VLA（用变量声明数组）

```c
Sutdent_T student[Flag];
```

用变量当数组长度是 C99 的可变长数组（VLA）。gcc 默认放行，但：

- Flag 没有校验（输入 0、负数、特别大都会出事）；
- 题面已说 n ≤ 50，**开固定大小 `student[50]` 更稳**。

### 附带问题 B：类型名拼写 Sutdent

`typedef struct Sutdent {...} Sutdent_T;`——把 Student 拼成了 **Sutdent**。不影响编译，但以后读代码的人（包括未来的你）会被绊一下，改名字的成本只会越来越高，现在顺手改掉吧。

## 三、修正后的代码（已编译验证）

按上面的六点修正后的完整版本（对应这次题目，保持你自己的命名风格）：

```c
#include <stdio.h>

typedef struct Student
{
    int Student_ID;
    int Student_Score;
    char Student_Name[20];
} Student_T;

int main(void)
{
    int n;
    if (scanf("%d", &n) != 1) {
        return 1;
    }

    Student_T student[50];              /* 题面保证 n <= 50，开固定大小 */

    for (int i = 0; i < n; i++) {
        if (scanf("%d %s %d", &student[i].Student_ID,
                  student[i].Student_Name,
                  &student[i].Student_Score) != 3) {
            return 1;                   /* 输入条数不够就直接退出，不用垃圾数据继续算 */
        }
    }

    int sum = 0;
    int max_i = 0;                      /* 先假定第 0 个学生是最高分 */
    int min_i = 0;                      /* 先假定第 0 个学生是最低分 */

    for (int i = 0; i < n; i++) {
        sum += student[i].Student_Score;
        if (student[i].Student_Score > student[max_i].Student_Score) {
            max_i = i;
        }
        if (student[i].Student_Score < student[min_i].Student_Score) {
            min_i = i;
        }
    }

    printf("平均分: %.1f\n", (double)sum / n);
    printf("最高分: %s (%d)\n", student[max_i].Student_Name, student[max_i].Student_Score);
    printf("最低分: %s (%d)\n", student[min_i].Student_Name, student[min_i].Student_Score);

    return 0;
}
```

验证结果（`gcc -Wall -Wextra` 和 `-Wall -Wextra -O2` 两种编译均**零警告**）：

| 用例 | 输入 | 实测输出 |
|------|------|---------|
| A 题面样例 | 85, 92, 78 | 平均分: 85.0 / 最高分: Jerry (92) / 最低分: Spike (78) |
| B 递减序列 | 92, 85, 78 | 平均分: 85.0 / 最高分: Tom (92) / 最低分: Spike (78) |
| C 只有一个学生 | 60 | 平均分: 60.0 / 最高分: Solo (60) / 最低分: Solo (60) |

（用例 B 专门用来验证"打擂台"逻辑：最大值出现在最前面时也能找到。）

## 四、如何避免这类问题

1. **数组下标和循环口径分开**。n 是"有几个"，i 是"第几轮"，合法下标永远只有 **0 ~ n-1**。
   别拿"会自减的计数器"当索引——`while (Flag >= 0) student[Flag]` 一次占了两个经典错误（越界 + 差一）。
   读入固定用这个模板：`for (int i = 0; i < n; i++) scanf(..., &student[i]...);`
2. **编译永远带警告，并把警告当错误看**：`gcc -Wall -Wextra Test.c -o Test`。
   这次的 3 条警告（sign-compare、misleading-indentation ×2）直接点名了两处 bug——只要做到"警告清零再运行"，就能提前修掉一半问题。
3. **初学阶段循环变量一律用 `int`**，别用 size_t。int 和 size_t 混比时，负数会被解释成天文数字（-1 变 SIZE_MAX），这是 C 里最阴的坑之一；看到 `-Wsign-compare` 就要警觉。
4. **if 一律加花括号**（哪怕只有一条语句）。不加花括号的错误不会报错、不会崩溃，只会静默算错——编译器都得专门发明一个警告（-Wmisleading-indentation）来提醒。
5. **找最值统一用"打擂台"**：先立擂主（第 0 个），从第 1 个开始逐个挑战。
   需要输出姓名时记录"擂主下标"，不要分别复制姓名和分数——下标法让名字和分数永远配套，不会错位。
6. **printf 的格式符和值的类型要配套**：int 配 %d，double 配 %.1f；整数除法想要小数，先把其中一个数转成 double。
   输出格式和样例**逐字符**核对（换行、空格、小数点都不能差）。
7. **scanf 格式串里非 % 的字符必须和输入逐字对上**（空格表示"任意空白"）。读空格分隔的数据就写 `"%d %s %d"`，别加逗号。（`%s` 不加 `&` 你已经掌握 ✓）
8. **写完读入先打印自检**：把读进来的每条记录先循环打印一遍，确认数据对了再写统计逻辑——把"读"和"算"的 bug 分开排查。也可以用工具：
   `gcc -g -fsanitize=address Test.c -o Test_asan`，ASan 会直接报越界的位置和类型（本次一秒钟定位到第 21 行越界写）。
9. **段错误（exit=139）自查顺序**：① 循环边界（越界下标 / 负数 / 无符号陷阱）② 循环变量跑完后还留着什么值、有没有被复用 ③ 数组大小和实际个数是否一致。
10. **拼错的名字（Sutdent）趁早改**，用编辑器的全局替换（Ctrl+H）一次改完。

## 五、一句话总结

程序先在第 21 行把数据写到了数组外面（ASan 实证），又被"Flag 已经是 -1、却和 size_t 相比"的 for 循环带着一路读越界内存，最后踩到未映射地址 → 段错误、零输出。

**总病根是把"会自减的计数器"直接当成了数组下标**：越界、倒序、多读一条、循环上界变负数，四个问题全从 `while (Flag >= 0) student[Flag]` 这一个写法里长出来。
