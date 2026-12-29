/**
 * @file protocol.h
 * @brief 客户端与服务端自定义 TCP 二进制帧协议定义（Common 模块）。
 *
 * 设计背景（为什么不能直接裸发 JSON？）：
 * TCP 是面向字节流（Stream）而非消息边界（Message）的传输层协议：
 * 连续两次 `write()` 发送的 JSON 可能在接收端合并成一次 `readAll()`（粘包），
 * 或者一张包含 Base64 图片的较大请求被拆分成多次 TCP 分片到达（半包）。
 *
 * 因此本协议采用经典的“定长帧头（Header）+ 变长载荷（Payload）”方案（统一大端序 BigEndian）：
 * +---------------+-------------+---------------+-----------------+-----------------------+
 * | Magic (4B)    | Version(1B) | MsgType (2B)  | PayloadLen (4B) | Payload (N Bytes)     |
 * | 0x46414345    | 0x01        | uint16        | uint32 (<=10MB) | UTF-8 Compact JSON    |
 * +---------------+-------------+---------------+-----------------+-----------------------+
 * 总帧头长度固定为 11 字节（4 + 1 + 2 + 4），收包方先读满 11 字节解析出长度 N，
 * 再等待缓冲区凑齐 `11 + N` 字节后精准切出一帧，从而彻底解决粘包与半包问题。
 */

#ifndef COMMON_PROTOCOL_H
#define COMMON_PROTOCOL_H

#include <QtTypes>
#include <QByteArray>
#include <QJsonObject>
#include <QMetaType>
#include <QString>

namespace common {
    /// 固定魔数 `0x46414345`（ASCII 字符串 `"FACE"`），用于快速识别合法协议帧与校验字节流同步
    inline constexpr quint32 kMagic         = 0x46414345;
    /// 协议版本号，当前固定为 `1`，便于未来协议升级时做版本兼容判断
    inline constexpr quint8  kVersion       = 1;
    /// 定长帧头总字节数：Magic(4) + Version(1) + MsgType(2) + PayloadLen(4) = 11 字节
    inline constexpr int     kHeaderSize    = 11;
    /// 单包载荷大小上限（10 MB），防止恶意或损坏的超大长度字段触发接收端内存耗尽（OOM）
    inline constexpr quint32 kMaxPayloadLen = 10 * 1024 * 1024;

    /**
     * @brief 应用层消息类型枚举（占 2 字节 `quint16`）。
     *
     * 编码分段规则（便于抓包排查与扩展）：
     * - `0x00xx`：系统/链路级控制消息（未知、心跳）
     * - `0x01xx`：人脸识别与考勤门禁类（`0x0101~0x0103` 请求，`0x0180` 统一响应）
     * - `0x02xx`：员工自助审批申请类（`0x0201~0x0204` 请求，`0x0280` 统一响应）
     * - `0x03xx`：服务端主动推送类（管理员全局公告广播）
     */
    enum class MsgType : quint16 {
        Unknown           = 0x0000, ///< 默认/未初始化类型
        Heartbeat         = 0x0001, ///< 心跳保活包（Client 周期发送，Server 原样或回包确认）
        FaceClockInReq    = 0x0101, ///< 上班刷脸打卡请求（携带 Base64 JPEG 与 client_id）
        FaceClockOutReq   = 0x0102, ///< 下班刷脸签退请求（携带 Base64 JPEG 与 client_id）
        FaceGateVerifyReq = 0x0103, ///< 门禁核验刷脸请求（仅验证身份与在职状态，不写考勤时间）
        FaceVerifyResp    = 0x0180, ///< 人脸识别统一响应（含是否通过、工号姓名、相似度、考勤状态与提示）
        ApplyRegisterReq  = 0x0201, ///< 新员工自助入职申请（含身份信息与质检后的正面人脸图）
        ApplyLeaveReq     = 0x0202, ///< 员工请假申请
        ApplyResignReq    = 0x0203, ///< 员工离职申请
        ApplyAdvanceReq   = 0x0204, ///< 出差备用金预支申请
        ApplySubmitResp   = 0x0280, ///< 各类申请提交统一响应（含是否受理、申请单号与提示文案）
        ServerBroadcast   = 0x0301  ///< 服务端主动推送的管理员公告广播
    };

    /**
     * @brief 拆包后的单个完整协议包。
     *
     * 作为 `Protocol::tryDecode()` 的输出载体，将二进制传输帧剥离帧头后，
     * 以“消息类型 + 原始载荷字节数组”的形式交给上层业务分发函数处理。
     */
    struct Packet {
        MsgType type = MsgType::Unknown; ///< 协议帧头解析出的消息类型
        QByteArray payload;              ///< 剥离 11 字节帧头后的原始业务载荷（本项目中为 UTF-8 JSON）
    };

    /**
     * @brief 无状态协议编解码工具类。
     *
     * 设计说明：所有成员均为静态方法，不持有任何连接状态；每个 TCP 连接各自维护自己的
     * `QByteArray` 接收缓冲，然后调用 `Protocol::tryDecode()` 完成流式拆包，实现“协议算法与 Socket 解耦”。
     */
    class Protocol {
    public:
        /**
         * @brief 将消息类型与原始二进制载荷封装为符合本协议的完整网络帧。
         * @param type    应用层消息类型（写入帧头第 6~7 字节，大端序）。
         * @param payload 原始载荷字节流（直接拼接在 11 字节帧头之后）。
         * @return 可直接写入 `QTcpSocket::write()` 的完整字节帧。
         */
        static QByteArray encode(MsgType type, const QByteArray &payload);

        /**
         * @brief 将 JSON 对象压缩序列化为 UTF-8 字节后，调用 `encode()` 打包成网络帧。
         * @param type 应用层消息类型。
         * @param obj  待发送的 JSON 业务对象。
         * @return 封装好的完整网络帧。
         */
        static QByteArray encodeJson(MsgType type, const QJsonObject &obj);

        /**
         * @brief 尝试从接收缓冲区头部拆出一个完整数据包（支持粘包与半包）。
         *
         * 典型用法：在 `QTcpSocket::readyRead` 槽函数中先 `buffer.append(socket->readAll())`，
         * 再用 `while (Protocol::tryDecode(buffer, pkt, &err))` 循环消费所有已收齐的整包。
         *
         * @param[in,out] buffer    连接专属的累积接收缓冲区；成功拆包后会自动移除已消费的前缀字节，
         *                          若遇到非法帧头/超限包则会清空缓冲区并写入 `errorMsg`。
         * @param[out]    outPacket 拆包成功时填充解析得到的消息类型与载荷。
         * @param[out]    errorMsg  可选错误输出指针；注意“半包等待”时返回 false 且 `errorMsg` 为空，
         *                          只有协议格式真正非法时才会写入非空错误文案。
         * @return `true` 表示成功提取一帧完整数据；`false` 表示数据不足（半包）或发生协议错误。
         */
        static bool tryDecode(QByteArray &buffer, Packet &outPacket, QString *errorMsg = nullptr);

        /**
         * @brief 将协议包中的 UTF-8 字节载荷解析为 `QJsonObject`。
         * @param[in]  payload  拆包得到的 `Packet::payload`。
         * @param[out] outObj   解析成功时输出根 JSON 对象。
         * @param[out] errorMsg 可选错误输出指针，解析失败或根节点非 JSON 对象时填充原因。
         * @return `true` 表示解析成功且根节点为 JSON 对象；否则返回 `false`。
         */
        static bool parseJson(const QByteArray &payload, QJsonObject &outObj, QString *errorMsg = nullptr);
    };
} // namespace common

// 注册到 Qt 元对象系统，允许通过信号槽跨线程传递 MsgType 与 Packet
Q_DECLARE_METATYPE(common::MsgType)
Q_DECLARE_METATYPE(common::Packet)

#endif // COMMON_PROTOCOL_H
