# cJSON 详解与实战指南（Linux C / TCP 网络编程）

---

## 1. 什么是 JSON 与 cJSON？

### 1.1 JSON 简介
**JSON**（JavaScript Object Notation）是一种轻量级、易读易写、跨语言的数据交换格式。它由两种核心结构和几种基本数据类型组成：

- **对象（Object）**：无序的键值对集合，用 `{}` 包裹，格式为 `"key": value`。
- **数组（Array）**：有序的值列表，用 `[]` 包裹，元素用 `,` 分隔。
- **基本类型**：
  - 字符串（String）：`"hello"`（必须使用双引号）
  - 数字（Number）：`123`、`3.14`、`-5`
  - 布尔值（Boolean）：`true` / `false`
  - 空值（Null）：`null`

示例 JSON：
```json
{
    "cmd": "login",
    "user": {
        "id": 1001,
        "name": "Alice",
        "vip": true
    },
    "tags": ["linux", "tcp", "c"]
}
```

### 1.2 为什么在 TCP 网络编程中使用 cJSON？
在 C 语言 TCP 通信中，如果直接通过 `send()` / `recv()` 发送结构体 `struct`，会遇到很多痛点：
1. **字节序问题**：不同主机（x86 小端 vs ARM/网络大端）需要手动 `htons`/`htonl`。
2. **内存对齐问题**：不同编译器或架构下结构体 padding 填充字节不同，容易解析错位。
3. **扩展性差**：增减字段时，老版本客户端和服务端协议不兼容。
4. **跨语言困难**：C 服务端若要和 Python / Java / 前端 / 移动端通信，二进制结构体难以对接。

使用 **JSON 文本协议 + cJSON 库**，上述问题全部迎刃而解。

### 1.3 cJSON 简介
**cJSON** 是一个用纯 ANSI C（C89）编写的超轻量级 JSON 解析与构建库：
- **体积极小**：整个核心库只有两个文件——`cJSON.h` 和 `cJSON.c`。
- **移植性强**：零第三方依赖（仅依赖标准 C 库和数学库 `libm`），非常适合 Linux 网络编程和嵌入式开发。
- **接口直观**：基于树形结构管理 JSON 节点，上手极快。

---

## 2. 安装与编译方式

### 方式一：源码直接加入项目（最常用、最便携）
从 GitHub（[DaveGamble/cJSON](https://github.com/DaveGamble/cJSON)）下载 `cJSON.h` 和 `cJSON.c` 放到自己的代码目录中：

```c
#include "cJSON.h"
```

编译时与自己的源码一起编译，并链接数学库 `-lm`：
```bash
gcc main.c cJSON.c -o app -lm
```

### 方式二：Linux 包管理器安装系统库
在 Ubuntu / Debian 系统中可以直接安装开发包：
```bash
sudo apt update
sudo apt install libcjson-dev
```

代码中引入系统头文件：
```c
#include <cjson/cJSON.h>
```

编译时链接 `-lcjson`：
```bash
gcc main.c -o app -lcjson
```

---

## 3. 核心数据结构与底层原理

cJSON 在内存中将整段 JSON 组织为一棵 **多叉树（由双向链表 + 子节点指针构成）**，所有节点统一用 `struct cJSON` 表示：

```c
typedef struct cJSON
{
    /* 同级节点双向链表指针（用于连接数组元素或对象中的同级键值对） */
    struct cJSON *next;
    struct cJSON *prev;

    /* 当节点是 Object 或 Array 时，指向它的第一个子节点 */
    struct cJSON *child;

    /* 节点数据类型（位掩码） */
    int type;

    /* 字符串值（当 type 为 cJSON_String 或 cJSON_Raw 时有效） */
    char *valuestring;

    /* 整数值（旧版本兼容字段，建议优先结合 valuedouble 或使用类型判断） */
    int valueint;

    /* 浮点数值（cJSON 内部统一用 double 存储数字） */
    double valuedouble;

    /* 键名（当该节点作为 Object 的成员时，保存 "key" 字符串） */
    char *string;
} cJSON;
```

### 内存结构示意图
对于 `{"name": "Tom", "scores": [90, 85]}`：

```text
root (cJSON_Object)
  └── child ──► [string="name", valuestring="Tom"]
                      ▲   │
                 prev │   │ next
                      │   ▼
                [string="scores", type=cJSON_Array]
                      └── child ──► [valueint=90] ◄──► [valueint=85]
```

### 常见节点类型宏
| 类型宏 | 对应 JSON 类型 |
| :--- | :--- |
| `cJSON_Invalid` | 无效节点 |
| `cJSON_False` | 布尔 `false` |
| `cJSON_True` | 布尔 `true` |
| `cJSON_NULL` | 空值 `null` |
| `cJSON_Number` | 数字（整数 / 浮点数） |
| `cJSON_String` | 字符串 |
| `cJSON_Array` | 数组 `[]` |
| `cJSON_Object` | 对象 `{}` |

---

## 4. 核心 API 分类速查

### 4.1 解析 JSON（反序列化：字符串 → cJSON 树）

| 函数 | 说明 |
| :--- | :--- |
| `cJSON *cJSON_Parse(const char *value)` | 解析以 `\0` 结尾的 JSON 字符串，返回根节点指针；失败返回 `NULL` |
| `cJSON *cJSON_ParseWithLength(const char *value, size_t buffer_length)` | 指定缓冲区长度解析（不要求字符串以 `\0` 结尾，更安全） |
| `const char *cJSON_GetErrorPtr(void)` | 解析失败时，返回出错位置的字符指针，方便定位语法错误 |

### 4.2 查询、类型判断与遍历

| 函数 / 宏 | 说明 |
| :--- | :--- |
| `cJSON_GetObjectItemCaseSensitive(obj, "key")` | **推荐**：按区分大小写的键名查找子节点 |
| `cJSON_GetObjectItem(obj, "key")` | 不区分大小写查找子节点（性能略低且易混淆） |
| `cJSON_HasObjectItem(obj, "key")` | 判断对象是否包含指定键 |
| `cJSON_GetArraySize(arr)` | 获取数组元素个数 |
| `cJSON_GetArrayItem(arr, index)` | 按下标获取数组元素（时间复杂度 $O(n)$，大数组建议用链表遍历） |
| `cJSON_ArrayForEach(elem, arr)` | **推荐**：高效遍历数组或对象所有子节点的宏（时间复杂度 $O(n)$） |
| `cJSON_IsString(item)` / `cJSON_IsNumber(item)` | 判断节点是否为字符串 / 数字 |
| `cJSON_IsBool(item)` / `cJSON_IsTrue(item)` / `cJSON_IsFalse(item)` | 判断布尔类型及真假 |
| `cJSON_IsArray(item)` / `cJSON_IsObject(item)` / `cJSON_IsNull(item)` | 判断数组 / 对象 / 空值 |

### 4.3 构建 JSON（创建节点并组装树）

**基础创建函数：**
- `cJSON_CreateObject()`：创建 `{}`
- `cJSON_CreateArray()`：创建 `[]`
- `cJSON_CreateString(const char *str)`：创建字符串节点
- `cJSON_CreateNumber(double num)`：创建数字节点
- `cJSON_CreateBool(cJSON_bool boolean)` / `cJSON_CreateTrue()` / `cJSON_CreateFalse()`
- `cJSON_CreateNull()`：创建 `null` 节点
- `cJSON_CreateIntArray(const int *numbers, int count)`：快速由 C 整型数组创建 JSON 数组

**挂载到父节点：**
- `cJSON_AddItemToObject(object, "key", item)`：将节点加入对象
- `cJSON_AddItemToArray(array, item)`：将节点追加到数组末尾

**一步到位的便捷函数（强烈推荐，代码更简洁）：**
- `cJSON_AddStringToObject(obj, "key", "val")`
- `cJSON_AddNumberToObject(obj, "key", 123)`
- `cJSON_AddBoolToObject(obj, "key", 1)`
- `cJSON_AddNullToObject(obj, "key")`
- `cJSON_AddObjectToObject(obj, "key")`（创建子对象并挂载，返回子对象指针）
- `cJSON_AddArrayToObject(obj, "key")`（创建子数组并挂载，返回子数组指针）

### 4.4 生成 JSON 字符串（序列化：cJSON 树 → 字符串）

| 函数 | 说明 |
| :--- | :--- |
| `char *cJSON_Print(const cJSON *item)` | 生成带缩进和换行的**格式化**字符串（适合日志和人类阅读） |
| `char *cJSON_PrintUnformatted(const cJSON *item)` | 生成紧凑无多余空白的**压缩**字符串（**适合 TCP 网络发送**，节省带宽） |
| `cJSON_bool cJSON_PrintPreallocated(item, buf, len, format)` | 直接输出到用户预先分配的缓冲区 `buf`，避免堆内存分配 |

> **注意**：`cJSON_Print()` 和 `cJSON_PrintUnformatted()` 返回的字符串是在堆上动态分配的，**使用完毕后必须调用 `cJSON_free(str)` 释放！**

### 4.5 修改与删除节点

| 函数 | 说明 |
| :--- | :--- |
| `cJSON_ReplaceItemInObjectCaseSensitive(obj, "key", newitem)` | 替换对象中指定 key 的节点（旧节点会被自动释放） |
| `cJSON_DeleteItemFromObjectCaseSensitive(obj, "key")` | 从对象中删除并释放指定节点 |
| `cJSON_DetachItemFromObjectCaseSensitive(obj, "key")` | 从对象中**拆离**指定节点（不释放内存，可用于移到别处） |

### 4.6 内存释放（核心！）

- `void cJSON_Delete(cJSON *item)`：递归释放该节点及其所有子节点。只需对**根节点**调用一次即可。
- `void cJSON_free(void *object)`：释放 `cJSON_Print*` 返回的字符串（默认内部调用 `free`）。

---

## 5. 完整代码实战

### 5.1 示例一：构造并序列化复杂 JSON

```c
#include <stdio.h>
#include <stdlib.h>
#include "cJSON.h"

int main(void) {
    // 1. 创建根对象 {}
    cJSON *root = cJSON_CreateObject();
    if (!root) return -1;

    // 2. 添加基本键值对
    cJSON_AddStringToObject(root, "cmd", "login");
    cJSON_AddNumberToObject(root, "code", 200);
    cJSON_AddBoolToObject(root, "success", 1);

    // 3. 添加嵌套对象 "user": { ... }
    cJSON *user = cJSON_AddObjectToObject(root, "user");
    cJSON_AddNumberToObject(user, "id", 1001);
    cJSON_AddStringToObject(user, "name", "Alice");

    // 4. 添加数组 "tags": ["linux", "tcp", "c"]
    cJSON *tags = cJSON_AddArrayToObject(root, "tags");
    cJSON_AddItemToArray(tags, cJSON_CreateString("linux"));
    cJSON_AddItemToArray(tags, cJSON_CreateString("tcp"));
    cJSON_AddItemToArray(tags, cJSON_CreateString("c"));

    // 5. 序列化为字符串
    char *pretty_str = cJSON_Print(root);            // 带格式，适合打印调试
    char *compact_str = cJSON_PrintUnformatted(root); // 无空格，适合网络发送

    printf("=== 格式化输出 ===\n%s\n\n", pretty_str);
    printf("=== 紧凑输出 ===\n%s\n", compact_str);

    // 6. 释放内存（必须释放字符串和根节点）
    cJSON_free(pretty_str);
    cJSON_free(compact_str);
    cJSON_Delete(root); // 会递归释放 user 和 tags，切勿重复释放子节点

    return 0;
}
```

### 5.2 示例二：安全解析 JSON 与遍历数组

```c
#include <stdio.h>
#include "cJSON.h"

int main(void) {
    const char *json_text =
        "{\"cmd\":\"login\",\"user\":{\"id\":1001,\"name\":\"Alice\",\"vip\":true},"
        "\"tags\":[\"linux\",\"tcp\",\"c\"]}";

    // 1. 解析 JSON 字符串
    cJSON *root = cJSON_Parse(json_text);
    if (root == NULL) {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            fprintf(stderr, "JSON 解析失败，错误位置附近: %s\n", error_ptr);
        }
        return -1;
    }

    // 2. 读取顶层字符串字段（务必判空 + 判类型）
    cJSON *cmd = cJSON_GetObjectItemCaseSensitive(root, "cmd");
    if (cJSON_IsString(cmd) && (cmd->valuestring != NULL)) {
        printf("cmd = %s\n", cmd->valuestring);
    }

    // 3. 读取嵌套对象
    cJSON *user = cJSON_GetObjectItemCaseSensitive(root, "user");
    if (cJSON_IsObject(user)) {
        cJSON *id   = cJSON_GetObjectItemCaseSensitive(user, "id");
        cJSON *name = cJSON_GetObjectItemCaseSensitive(user, "name");
        cJSON *vip  = cJSON_GetObjectItemCaseSensitive(user, "vip");

        if (cJSON_IsNumber(id))   printf("user.id = %d\n", id->valueint);
        if (cJSON_IsString(name)) printf("user.name = %s\n", name->valuestring);
        if (cJSON_IsBool(vip))    printf("user.vip = %s\n", cJSON_IsTrue(vip) ? "true" : "false");
    }

    // 4. 遍历数组（推荐使用 cJSON_ArrayForEach 宏）
    cJSON *tags = cJSON_GetObjectItemCaseSensitive(root, "tags");
    if (cJSON_IsArray(tags)) {
        printf("tags (%d 个): ", cJSON_GetArraySize(tags));
        cJSON *elem = NULL;
        cJSON_ArrayForEach(elem, tags) {
            if (cJSON_IsString(elem)) {
                printf("[%s] ", elem->valuestring);
            }
        }
        printf("\n");
    }

    // 5. 释放整棵树
    cJSON_Delete(root);
    return 0;
}
```

### 5.3 示例三：结合 TCP 通信的典型用法

在 TCP 服务器/客户端中，可以用 cJSON 定义统一的应用层消息协议，例如聊天消息：
`{"type":"chat","from":"Alice","msg":"Hello TCP!"}`

**客户端打包并发送：**
```c
void send_chat_msg(int sockfd, const char *from, const char *msg) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "type", "chat");
    cJSON_AddStringToObject(root, "from", from);
    cJSON_AddStringToObject(root, "msg",  msg);

    // 网络传输推荐使用紧凑格式
    char *json_str = cJSON_PrintUnformatted(root);
    if (json_str) {
        // 简单示例：直接发送（生产环境建议配合长度头或换行符处理粘包）
        send(sockfd, json_str, strlen(json_str), 0);
        cJSON_free(json_str);
    }
    cJSON_Delete(root);
}
```

**服务端接收并解析分发：**
```c
void handle_client_json(const char *buf) {
    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        fprintf(stderr, "收到非法 JSON 数据\n");
        return;
    }

    cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
    if (cJSON_IsString(type) && strcmp(type->valuestring, "chat") == 0) {
        cJSON *from = cJSON_GetObjectItemCaseSensitive(root, "from");
        cJSON *msg  = cJSON_GetObjectItemCaseSensitive(root, "msg");
        if (cJSON_IsString(from) && cJSON_IsString(msg)) {
            printf("[聊天消息] %s 说: %s\n", from->valuestring, msg->valuestring);
        }
    }

    cJSON_Delete(root);
}
```

> **TCP 实战重要提醒（粘包/半包问题）**：
> TCP 是**字节流协议**，没有消息边界。如果客户端连续发两条 JSON，服务端一次 `recv()` 可能会收到 `{"a":1}{"b":2}`（粘包），或者只收到半截 `{"a":`（半包），直接交给 `cJSON_Parse()` 会解析失败或丢失第二条。
> **常见解决方式**：
> 1. **定界符法**：每条紧凑 JSON 末尾追加 `\n`（因为 `cJSON_PrintUnformatted` 内部不含换行符），接收端按 `\n` 切分。
> 2. **长度前缀法（推荐）**：发送前先发 4 字节网络字节序长度（`htonl(len)`），再发 JSON 载荷；接收端先读满 4 字节得到 `len`，再循环 `recv` 读满 `len` 字节。

---

## 6. 常见坑点与避坑指南

1. **内存泄漏（最常见）**
   - `cJSON_Parse()` / `cJSON_Create*()` 创建的根节点，必须 `cJSON_Delete(root)`。
   - `cJSON_Print()` / `cJSON_PrintUnformatted()` 返回的字符串，必须 `cJSON_free(str)`。
   - 建议使用 `valgrind --leak-check=full ./app` 检测内存泄漏。

2. **重复释放（Double Free 导致崩溃）**
   - 一旦通过 `cJSON_AddItemToObject()` 或 `cJSON_AddItemToArray()` 把子节点挂载到父节点上，**所有权就转移给了父节点**。
   - 释放时**只能调用一次 `cJSON_Delete(root)`**，绝对不能再对子节点单独调用 `cJSON_Delete(child)`！

3. **悬空指针（Use-After-Free）**
   - `item->valuestring` 指向的是 cJSON 树内部的内存。一旦调用 `cJSON_Delete(root)`，该指针立即失效。
   - 如果需要在释放树之后继续使用该字符串，务必提前用 `strncpy` 或 `strdup` 拷贝出来。

4. **不判空、不判类型直接解引用（段错误 SegFault）**
   - 如果 JSON 里缺少某个字段，`cJSON_GetObjectItemCaseSensitive()` 会返回 `NULL`。
   - **错误写法**：`printf("%s", cJSON_GetObjectItem(root, "name")->valuestring);`
   - **正确写法**：先用 `cJSON_IsString(item)`（它内部自带 `item != NULL` 检查），确认无误后再取 `item->valuestring`。

5. **64 位大整数精度丢失**
   - cJSON 底层用 `double` 保存数字（IEEE 754 双精度浮点数仅能精确表示到 $2^{53} \approx 9 \times 10^{15}$）。
   - 如果需要传输超过 53 位的 `int64_t` / `uint64_t`（例如雪花 ID、长订单号），**请将其转为字符串类型传输**。

6. **链接时报错 `undefined reference to 'floor'` 或 `'pow'`**
   - 直接编译 `cJSON.c` 时，它用到了 `<math.h>` 中的数学函数，Linux 下编译命令末尾必须加上 `-lm`。

7. **多线程注意**
   - `cJSON_Parse()` 和 `cJSON_Print()` 在操作各自独立的 `cJSON` 树时是线程安全的，但**不要在多个线程间无锁并发读写同一棵 `cJSON` 树**。
   - `cJSON_GetErrorPtr()` 使用了全局静态变量，多线程环境下获取到的错误指针可能被其他线程覆盖。
