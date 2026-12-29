/**
 * @file protocol.cpp
 * @brief 自定义 TCP 二进制帧协议（`common::Protocol`）的编解码实现。
 *
 * 核心实现要点：
 * 1. 大端序（BigEndian）定长 11 字节帧头序列化与反序列化，保证跨 CPU 架构字节序一致。
 * 2. 载荷使用 `QByteArray::append()` 直接追加原始字节，规避 `QDataStream::operator<<(QByteArray)`
 *    自带 4 字节长度前缀导致的协议格式错位。
 * 3. `tryDecode()` 实现流式状态机，优雅区分“半包继续等待”、“粘包逐帧消费”与“脏数据清空保护”。
 */

#include "common/protocol.h"

#include <QDataStream>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonParseError>

namespace common {

// 封包：在业务载荷前拼接 11 字节大端帧头（Magic + Version + MsgType + PayloadLen）
QByteArray Protocol::encode(MsgType type, const QByteArray &payload)
{
    QByteArray frame;
    // 预先一次性分配最终大小，避免后续写入帧头和追加载荷时发生多次堆内存重分配
    frame.reserve(kHeaderSize + payload.size());

    QDataStream out(&frame, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::BigEndian); // 网络通信统一使用网络字节序（大端序）

    // 严格按 4 + 1 + 2 + 4 = 11 字节顺序写入定长帧头
    out << kMagic;
    out << kVersion;
    out << static_cast<quint16>(type);
    out << static_cast<quint32>(payload.size());

    // 关键细节：必须用 append 直接拼接原始字节，绝对不能写 `out << payload`！
    // 因为 QDataStream 序列化 QByteArray 时会额外写入一个 4 字节的长度头，
    // 这会破坏本协议“11 字节帧头后紧跟原始 payload”的二进制布局。
    frame.append(payload);
    return frame;
}

// 便捷封包：将 QJsonObject 序列化为紧凑单行 UTF-8 JSON（去除缩进换行节省带宽），再封帧
QByteArray Protocol::encodeJson(MsgType type, const QJsonObject &obj)
{
    const QByteArray jsonBytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    return encode(type, jsonBytes);
}

// 流式拆包：从 TCP 累积缓冲区头部尝试提取一帧完整数据包（处理半包与粘包）
bool Protocol::tryDecode(QByteArray &buffer, Packet &outPacket, QString *errorMsg)
{
    if (errorMsg) {
        errorMsg->clear();
    }

    // 步骤 1：检查帧头是否收齐。连 11 字节都不足说明是“帧头半包”，
    // 直接返回 false 且不设置 errorMsg，等待后续 readyRead 继续追加字节。
    if (buffer.size() < kHeaderSize) {
        return false;
    }

    // 步骤 2：以只读方式窥视缓冲区前 11 字节（不修改 buffer 内容，防止载荷半包时丢失数据）
    QDataStream in(buffer);
    in.setByteOrder(QDataStream::BigEndian);

    quint32 magic = 0;
    quint8 version = 0;
    quint16 rawType = 0;
    quint32 payloadLen = 0;
    in >> magic >> version >> rawType >> payloadLen;

    // 步骤 3：校验帧头合法性；一旦发现魔数/版本不匹配或长度越界，说明流已失步或遭遇异常数据，
    // 立即清空缓冲区并上报错误，避免后续一直卡死在错误头部或无限等待超大长度导致 OOM。
    if (magic != kMagic) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("协议魔数错误");
        }
        buffer.clear();
        return false;
    }
    if (version != kVersion) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("协议版本不支持");
        }
        buffer.clear();
        return false;
    }
    if (payloadLen > kMaxPayloadLen) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("单包体积超过 10MB 上限");
        }
        buffer.clear();
        return false;
    }

    // 步骤 4：检查“帧头 + 载荷”是否已全部到达。若不足则为“载荷半包”，保留 buffer 原样等待下次读取。
    const qsizetype totalLen = static_cast<qsizetype>(kHeaderSize) + static_cast<qsizetype>(payloadLen);
    if (buffer.size() < totalLen) {
        return false;
    }

    // 步骤 5：整包就绪！切出 payload 填充给调用方，并从 buffer 头部移除已消费的 totalLen 字节；
    // 若后方紧跟着粘在一起的下一帧数据（粘包），会完好保留在 buffer 中，由调用方 while 循环继续拆出。
    outPacket.type = static_cast<MsgType>(rawType);
    outPacket.payload = buffer.mid(kHeaderSize, static_cast<qsizetype>(payloadLen));
    buffer.remove(0, totalLen);
    return true;
}

// 解析载荷为 JSON 对象：校验语法完整性及根节点类型，防止非法的数组/纯标量 JSON 导致上层解析异常
bool Protocol::parseJson(const QByteArray &payload, QJsonObject &outObj, QString *errorMsg)
{
    if (errorMsg) {
        errorMsg->clear();
    }

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseErr);
    if (parseErr.error != QJsonParseError::NoError) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("JSON 解析失败: %1").arg(parseErr.errorString());
        }
        return false;
    }
    // 本项目所有业务报文均约定以 JSON Object（`{...}`）作为根节点
    if (!doc.isObject()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("JSON 载荷根节点不是对象");
        }
        return false;
    }

    outObj = doc.object();
    return true;
}

} // namespace common
