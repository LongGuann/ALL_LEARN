# 顺序表插入函数卡死 排错笔记

对应代码：`Day5_lite/Test/main.c` → `InsertSequenceList`（第 54–71 行）

## 一、现象

程序运行后只打印了第一行遍历结果，然后进程一直不结束（假死）：

```bash
$ gcc -g -Wall -Wextra -o /tmp/day5repro/main Day5_lite/Test/main.c
Day5_lite/Test/main.c:64:31: warning: comparison of integer expressions of different
signeds: 'size_t' {aka 'long unsigned int'} and 'int' [-Wsign-compare]
   64 |     for(size_t i = s->size; i >= index; i--) {
      |                               ^~
Day5_lite/Test/main.c:65:24: warning: statement with no effect [-Wunused-value]
   65 |         s->data[i + 1] == s->data[i];
      |         ~~~~~~~~~~~~~~~^~~~~~~~~~~~~

$ timeout 2 /tmp/day5repro/main; echo $?
124          # 124 = 超时被 kill，说明死循环
```

实际上编译器已经把两个问题都点出来了（`-Wsign-compare` 和 `-Wunused-value`），只是警告不等于报错，程序照样能编译出来。

在循环里加打印观察 `i` 的取值：

```text
iter 1: i=0, i>=index? 1
iter 2: i=18446744073709551615, i>=index? 1
iter 3: i=18446744073709551614, i>=index? 1
iter 4: i=18446744073709551613, i>=index? 1
...
```

`i` 从 0 变成 18446744073709551615 之后一路往下减，`i >= index` 永远成立 → 死循环。

## 二、出错点

原代码（第 64–66 行）：

```c
for(size_t i = s->size; i >= index; i--) {
    s->data[i + 1] == s->data[i];
}
```

### 1. 直接原因：`size_t` 是**无符号**类型，递减到 0 后再减会“回绕”

`size_t` 等价于 `unsigned long`，最小是 0，**不会变成负数**。当 `index == 0` 时：

- `i` 减到 0，循环体执行完；
- `i--` 让 0 变成 `SIZE_MAX`（2^64-1 = 18446744073709551615）；
- 判断 `i >= index` 时，`index` 也被转换成无符号数和它比较，`18446744073709551615 >= 0` 恒为真；
- 于是无限循环。

`main` 里第一次插入传的是 `SequenceList_first->size`，此时 `size == 0`，正好命中 `index == 0`，所以一插入就卡死。

> 如果 `index > 0`，循环会在 `i = index - 1` 时退出，不会卡死——但会触发下面第 2 个错误。

### 2. `==` 写成了赋值 `=`

`s->data[i + 1] == s->data[i];` 只是一个“比较表达式”，比较结果算完就丢弃了（编译器报 `statement with no effect`）。**元素根本没有往后挪**，所以就算循环能正常退出，插入也会覆盖掉原来的值而不是“空出位置”。

### 3. 循环起点多了一格（修掉前两个问题后会暴露）

移动元素应当从**最后一个有效元素** `size - 1` 开始：

```c
for (int i = s->size - 1; i >= index; i--)
    s->data[i + 1] = s->data[i];
```

原代码从 `i = s->size` 开始，一旦把 `==` 改成 `=`，第一次就会写 `s->data[size + 1]`，越过表尾（当 `size == capacity - 1` 时直接越界写堆内存）。另外空表 `size == 0` 时 `i` 从 `size - 1 = -1` 开始，`-1 >= 0` 为假，循环自然不执行，正好是“在表尾插入”的正确行为。

## 三、修正后的代码

```c
int InsertSequenceList(SequenceList *s, int index, int vaule) {
    if (isFullSequenceList(s) == 1) {
        printf("表满,无法插入元素!\n");
        return -1;
    }
    if (index < 0 || index > s->size) {
        printf("插入位置无效!\n");
        return -1;
    }
    // 从最后一个有效元素开始，把 [index, size-1] 整体后移一格
    for (int i = s->size - 1; i >= index; i--) {
        s->data[i + 1] = s->data[i];
    }
    s->data[index] = vaule;
    s->size++;
    return 0;
}
```

要点：

- 循环变量用 **有符号 `int`**，减到 -1 就退出，不会回绕；
- 用 `=` 做赋值，元素才会真正后移；
- 起点是 `size - 1`，不是 `size`。

编译验证（`-Wall -Wextra` 零警告），并用头插、中间插、尾插、表满等用例测试：

```text
insert 10 @0           -> size=1, data: 10
insert 20 @1           -> size=2, data: 10 20
insert 15 @1 (middle)  -> size=3, data: 10 15 20
insert 5  @0 (head)    -> size=4, data: 5 10 15 20
insert 99 @4 (tail)    -> size=5, data: 5 10 15 20 99
表满,无法插入元素!
full now: -1
```

## 四、附带发现（不影响卡死，但建议改）

`TraverSequenceList` 遍历的是 `s->capacity` 而不是 `s->size`：

```c
for (int i = 0; i < s->capacity; i++)   // 应为 i < s->size
```

初始化时 `memset` 清零了，所以现在打印出来是一串 `0`，看起来像“有 5 个元素”。按 `size` 遍历才能只显示真实元素。这也是为什么第一次输出的“元素个数为0”后面还跟着 5 个 0。

## 五、以后怎么避免

1. **认真看 `-Wall -Wextra` 的警告**。这次的 `statement with no effect` 基本等于“你写了个没用的语句”，`-Wsign-compare` 则直接指出了有符号/无符号混用。
2. **倒序循环的计数器不要用无符号类型**。`size_t` 从 0 再减会回绕成巨大正数；用 `int` 或在条件里避开 `i >= 0`（例如 `for (size_t i = n; i-- > 0; )`）。
3. **`=` 和 `==` 分清**：赋值语句放在循环体里，开启警告后“无效果语句”能抓住这类手误。
4. **移动元素的区间要想清楚**：目标区间是 `[index, size-1]`，所以从 `size-1` 开始、向 `index` 方向倒着复制，才不会覆盖还没搬走的数据。
5. **边界用例一个都别省**：空表插入（index 0）、头部插入、中间插入、尾部插入、表满插入——这次 `index == 0` 正好是空表插入，最容易漏测。
