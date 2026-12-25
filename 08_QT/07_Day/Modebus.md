# Modbus 协议与 Qt 6 上位机学习笔记

## 一、Modbus 协议概述与分类

Modbus 是工业控制领域最常见的开放通信协议之一，采用严格的**主从（一问一答）请求/响应模型**：

- **主站（Master / Client）**：如上位机、PLC、HMI，主动发起读写请求，掌控通信节奏。
- **从站（Slave / Server）**：如温度变送器、传感器、变频器、仪表，按唯一地址被动应答，**不会主动发送数据**。

按传输介质不同，Modbus 主要分为两类，两者核心读写逻辑（PDU：功能码 + 数据）完全一致，只是外层封装不同：

| 对比维度 | Modbus RTU | Modbus TCP |
| --- | --- | --- |
| 物理介质 | 串口总线（RS485 / RS232） | 以太网（网线 / 交换机 / 局域网） |
| 寻址方式 | 从站 ID（`1~247`，`0` 为广播） | IP 地址 + 端口（默认 `502`）+ Unit ID |
| 差错校验 | 帧尾自带 **2 字节 CRC16**（低字节在前） | **无 CRC**（由底层 TCP 协议保证可靠传输） |
| 帧结构 | `从站ID + 功能码 + 数据域 + CRC16` | `7 字节 MBAP 头 + 功能码 + 数据域` |

---

## 二、四大存储区与八大核心功能码

传感器或从站设备内部的数据划分为 4 类存储区，具体支持哪几类以及寄存器地址定义**必须以设备手册为准**：

| 存储区 | 英文（Qt 枚举） | 习惯编号 | 数据宽度 | 权限 | 读功能码 | 写功能码 | 常见用途 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| **线圈** | `Coils` | `0xxxx` | 1 bit (`0`/`1`) | 读写 | `0x01` | `0x05`（单）/ `0x0F`（多） | 控制继电器、开关启停 |
| **离散输入** | `DiscreteInputs` | `1xxxx` | 1 bit (`0`/`1`) | 只读 | `0x02` | — | 读取外部开关、限位、故障报警 |
| **输入寄存器** | `InputRegisters` | `3xxxx` | 16 bit (`uint16`) | 只读 | `0x04` | — | 传感器只读采集值（温度/电压/流量） |
| **保持寄存器** | `HoldingRegisters` | `4xxxx` | 16 bit (`uint16`) | 读写 | `0x03` | `0x06`（单）/ `0x10`（多） | 最常用：设定参数、目标值、运行状态 |

单次读写数量受协议帧长限制：
- 读线圈最多 **2000** 点
- 读寄存器最多 **125** 个
- 写多寄存器最多 **123** 个

> **地址偏移注意**：设备手册常写保持寄存器 `40001`，在报文和 Qt `QModbusDataUnit` 中对应的起始偏移地址通常为 **`0`**。

---

## 三、Modbus RTU 报文分析

**帧结构**：`从站ID (1字节) + 功能码 (1字节) + 数据域 (N字节) + CRC16 (2字节，低字节在前)`

### 3.1 读保持寄存器（功能码 `0x03`）

需求：读取 1 号从站保持寄存器，起始地址 `100`（`0x0064`），数量 `2` 个。

- **请求报文**：`01 03 00 64 00 02 85 D4`
  - `01`：从站 ID
  - `03`：功能码（读保持寄存器）
  - `00 64`：起始地址 `100`
  - `00 02`：读取 `2` 个寄存器
  - `85 D4`：前 6 字节的 CRC16 校验值（计算结果为 `0xD485`，传输时低字节在前）

- **应答报文**（假设地址 100 存 `0x07D0` = 2000，地址 101 存 `0x0BB8` = 3000）：`01 03 04 07 D0 0B B8 FD FC`
  - `01`：从站 ID
  - `03`：功能码
  - `04`：后续数据总字节数（2 个寄存器 × 2 字节 = 4 字节）
  - `07 D0`：地址 100 的值（2000）
  - `0B B8`：地址 101 的值（3000）
  - `FD FC`：CRC16 校验值（计算结果为 `0xFCFD`，低字节在前）

### 3.2 写单个保持寄存器（功能码 `0x06`）

需求：向 1 号从站地址 `100`（`0x0064`）写入数值 `1000`（`0x03E8`）。

- **请求报文**：`01 06 00 64 03 E8 C8 AB`
- **应答报文**：正常写入成功时，**原样返回请求报文**（`01 06 00 64 03 E8 C8 AB`）。

### 3.3 写多个保持寄存器（功能码 `0x10`）

需求：向 1 号从站起始地址 `100` 连续写 `2` 个寄存器：`100 = 1000 (0x03E8)`、`101 = 2000 (0x07D0)`。

- **请求报文**：`01 10 00 64 00 02 04 03 E8 07 D0 77 A8`
  - `04` 表示后续待写数据的字节数（2 × 2 = 4 字节）
- **应答报文**：`01 10 00 64 00 02 00 17`
  - 注意：写多个寄存器的应答**只返回从站 ID + 功能码 + 起始地址 + 写入数量**，不带写入的数据内容。

### 3.4 读写交互基本流程

- **读流程**：主站发读请求报文 → 从站校验地址与 CRC 后打包数据回传 → 主站收到后解析比例系数/字节序并刷新界面。
- **写流程**：主站发写请求报文（`0x05`/`0x06`/`0x0F`/`0x10`） → 从站校验并更新内部寄存器/线圈 → 从站返回确认应答报文，主站收到确认后才判定写入成功。

---

## 四、Modbus TCP 报文分析

**帧结构**：`MBAP 头 (7字节) + PDU (功能码 + 数据)`，**无 CRC16**。

| MBAP 字段 | 长度 | 说明 |
| --- | --- | --- |
| 事务标识符 Transaction ID | 2 字节 | 客户端递增编号，服务端原样返回，用于匹配请求与响应 |
| 协议标识符 Protocol ID | 2 字节 | 固定为 `00 00`，表示 Modbus 协议 |
| 长度 Length | 2 字节 | 后续字节总数（`Unit ID` 1 字节 + `PDU` 长度） |
| 单元标识符 Unit ID | 1 字节 | 等价于 RTU 的从站地址（本机 TCP 从站常用 `01`） |

**读保持寄存器示例**（Unit ID = `1`，起始地址 `0`，读 `3` 个寄存器）：
- 请求：`00 01 00 00 00 06 01 03 00 00 00 03`
- 应答：`00 01 00 00 00 09 01 03 06 00 64 00 C8 01 2C`（3 个寄存器值依次为 `100`、`200`、`300`）

---

## 五、异常响应与多字节数据解析

### 5.1 异常响应（功能码 `+ 0x80`）

当从站无法执行请求时，返回的功能码 = **原功能码 + `0x80`**，后跟 1 字节异常码。例如读保持寄存器（`0x03`）越界时返回 `01 83 02 C0 F1`（`0x83 = 0x03 + 0x80`，异常码 `02`）：

| 异常码 | 英文名称 | 常见原因 |
| --- | --- | --- |
| `01` | Illegal Function | 从站不支持该功能码 |
| `02` | Illegal Data Address | 寄存器地址不存在，或起始地址 + 数量越界 |
| `03` | Illegal Data Value | 写入数值、数量或字节数超出允许范围 |
| `04` | Slave Device Failure | 从站内部执行失败 |
| `06` | Slave Device Busy | 从站正忙，稍后重试 |

### 5.2 比例系数与 32 位字节序

- **比例系数**：寄存器只能存放 16 位整数，实际工程量（如温度 `52.5 ℃`）常放大 10 倍存为 `525`，读取后需按手册除以比例系数还原。
- **32 位整数 / IEEE 754 浮点数**：占 2 个连续寄存器（4 字节），常见 `ABCD`、`CDAB`、`BADC`、`DCBA` 四种拼序，例如两寄存器为 `0x1234` 与 `0x5678` 时：
  - `ABCD`：`12 34 56 78`
  - `CDAB`：`56 78 12 34`
  - `BADC`：`34 12 78 56`
  - `DCBA`：`78 56 34 12`
  - 解析顺序**必须查设备手册确认**。

---

## 六、Qt 6 Modbus 类体系与上位机开发要点

### 6.1 类继承关系与 CMake 依赖

```text
QObject
└── QModbusDevice（设备基类：连接、断开、状态/错误信号）
    ├── QModbusClient（主站基类：sendReadRequest / sendWriteRequest）
    │   ├── QModbusTcpClient        （Modbus TCP 客户端）
    │   └── QModbusRtuSerialClient  （Modbus RTU 串口客户端）
    └── QModbusServer（从站基类）
        ├── QModbusTcpServer
        └── QModbusRtuSerialServer
```

Qt 6 `CMakeLists.txt` 配置（RTU 需要 `SerialBus` 和 `SerialPort`，纯 TCP 只需 `SerialBus`）：

```cmake
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets SerialBus SerialPort)
target_link_libraries(ModbusRTU PRIVATE Qt6::Core Qt6::Widgets Qt6::SerialBus Qt6::SerialPort)
```

### 6.2 RTU 与 TCP 的唯一差异：连接参数

- **Modbus RTU（`QModbusRtuSerialClient`）**：
  - `QModbusDevice::SerialPortNameParameter`（串口名）
  - `QModbusDevice::SerialBaudRateParameter`（波特率）
  - `QModbusDevice::SerialDataBitsParameter`（数据位）
  - `QModbusDevice::SerialParityParameter`（校验位）
  - `QModbusDevice::SerialStopBitsParameter`（停止位）
- **Modbus TCP（`QModbusTcpClient`）**：
  - `QModbusDevice::NetworkAddressParameter`（IP 地址）
  - `QModbusDevice::NetworkPortParameter`（端口，默认 `502`）

建立连接后，**读写的 API 与代码结构完全一致**（均继承自 `QModbusClient`）。

### 6.3 异步读写标准流程与核心要点

1. **`QComboBox` 存枚举的简洁用法**：初始化时用 `addItem("保持寄存器 (4x)", QModbusDataUnit::HoldingRegisters)` 将枚举存进 `userData`，使用时只需一行取出，不需要写多个 `if / else if`：
   ```cpp
   auto regType = static_cast<QModbusDataUnit::RegisterType>(
       ui->comboBox_data_type->currentData().toInt());
   ```
2. **`QModbusDataUnit` 用栈对象，不要 `new`**：它是轻量值类型，直接 `QModbusDataUnit unit(regType, startAddr, count);`，避免每次点击泄漏堆内存。
3. **读写均是异步操作，必须绑定 `QModbusReply::finished`**：
   - 调用 `sendReadRequest` / `sendWriteRequest` 后不能立刻取结果或判断 `error()`；
   - 先判空 `if (!reply)`，再连接 `reply->finished`，在回调中区分 `NoError`、`ProtocolError`（可取 `rawResult().exceptionCode()`）与其他错误；
   - 回调末尾**必须调用 `reply->deleteLater()`** 释放内存。

### 6.4 实战排坑清单

1. **校验位参数写重**：把 `SerialParityParameter` 误写成 `SerialDataBitsParameter`，会覆盖掉之前设好的 8 位数据位导致串口通信失败。
2. **只读区未拦截写操作**：选中 `1x` 离散输入或 `3x` 输入寄存器时点击写入，应提前拦截或直接禁用写入按钮。
3. **起始地址与默认值**：`QModbusDataUnit` 第二参数应读取界面输入框，且超时、重试次数、从站 ID 建议设置默认值（如 `1000`、`3`、`1`），避免空输入框转成 `0` 导致立即超时或误发广播。
4. **把异步写当同步判断**：`sendWriteRequest(...)` 刚返回时数据尚未发出，立刻判断 `reply->error() == NoError` 会产生“假成功”。
5. **`connect` 选私有槽函数还是 Lambda**：
   - **短小胶水代码（1~10 行）、参数适配、一次性异步回调抓局部变量（如 `reply`）** → 用 Lambda；
   - **长业务逻辑（>15~20 行）、多处复用、需要手动 `disconnect()`** → 抽成私有槽/成员函数；
   - **写 Lambda 两条铁律**：必须传第 3 个上下文参数 `this`（窗口关闭时自动断连防野指针）；异步 Lambda 严禁使用 `[&]` 捕获局部变量，必须按值捕获 `[this, reply, ...]`。

### 6.5 工程代码索引

- Modbus RTU 主机工程：`07_Day/ModbusRTU/`
- Modbus TCP 主机工程：`07_Day/ModbusTCP/`
