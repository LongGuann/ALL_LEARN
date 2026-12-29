/**
 * @file app_config.h
 * @brief 客户端与服务端共享的全局默认配置常量（Common 模块）。
 *
 * 设计目的：
 * 1. 作为“单一数据源（Single Source of Truth）”，集中管理网络通信、AI 模型文件名、
 *    前端人脸质检阈值、后端特征比对与考勤业务规则等默认参数，避免 Client 与 Server 各自硬编码导致配置漂移。
 * 2. 所有常量均使用 C++17 `inline constexpr` 定义在头文件中：编译期可求值、零运行期开销，
 *    且跨多个翻译单元包含时不会违反 ODR（One Definition Rule，单一定义规则）。
 */

#ifndef COMMON_APP_CONFIG_H
#define COMMON_APP_CONFIG_H

#include <QtTypes>

namespace common {

// ============================================================================
// 1. TCP 网络通信默认配置（Client 重连/心跳 与 Server 监听端口对齐）
// ============================================================================

/// 默认服务端监听/连接地址（本机回环地址，便于单机联调；可在 UI 中修改）
inline constexpr const char *kDefaultServerHost = "127.0.0.1";
/// 默认服务端 TCP 监听端口
inline constexpr quint16     kDefaultServerPort = 8888;
/// 客户端心跳发送周期（毫秒）：每 5 秒上报一次 Heartbeat，用于保活与检测死连接
inline constexpr int         kHeartbeatIntervalMs = 5000;
/// 断线自动重连延迟（毫秒）：连接断开或失败后等待 3 秒再次尝试连接，避免高频重连占满 CPU/端口
inline constexpr int         kReconnectIntervalMs = 3000;

// ============================================================================
// 2. 本地人脸 AI 模型文件名（OpenCV Zoo YuNet 检测 + SFace 识别）
// ============================================================================

/// YuNet 人脸检测模型（ONNX 格式）：Client 端用于实时检测与质量门禁，Server 端用于对齐裁剪
inline constexpr const char *kYuNetModelName = "face_detection_yunet_2023mar.onnx";
/// SFace 人脸识别模型（ONNX 格式）：仅在 Server 端运行，将对齐后的人脸提取为 128 维特征向量
inline constexpr const char *kSFaceModelName = "face_recognition_sface_2021dec.onnx";

// ============================================================================
// 3. YuNet 前端检测与画质门禁阈值（过滤低置信度误检、重叠框与过远小脸）
// ============================================================================

/// 人脸检测置信度阈值（0~1）：低于 0.85 的候选框将被 YuNet 丢弃，减少背景误检
inline constexpr float kYuNetScoreThreshold = 0.85f;
/// 非极大值抑制（NMS）IoU 阈值：同一张脸产生重叠检测框时仅保留得分最高的一个
inline constexpr float kYuNetNmsThreshold   = 0.30f;
/// 允许抓拍/注册的最小人脸像素宽度：过小的人脸特征丢失严重，易导致后端误识或拒识
inline constexpr float kMinFaceWidthPx      = 100.0f;

// ============================================================================
// 4. SFace 特征维度与后端考勤业务默认参数
// ============================================================================

/// SFace 模型输出的人脸特征向量维度（128 个单精度 float）
inline constexpr int    kFaceFeatureDim         = 128;
/// 特征向量序列化为 SQLite BLOB 时的固定字节数：128 * 4 = 512 字节
inline constexpr int    kFaceFeatureBytes       = kFaceFeatureDim * static_cast<int>(sizeof(float));
/// 默认余弦相似度判定阈值（SFace 推荐参考区间 0.363~0.45，0.40 兼顾误识率与通过率）
inline constexpr double kDefaultCosineThreshold = 0.40;
/// 同一员工重复打卡冷却时间（秒）：60 秒内重复刷脸直接提示已打卡，防止刷屏与重复写库
inline constexpr int    kCooldownSeconds        = 60;
/// 标准上班打卡时间（09:00）：晚于此时段上班打卡标记为 LATE（迟到）
inline constexpr int    kWorkStartHour          = 9;
inline constexpr int    kWorkStartMinute        = 0;
/// 标准下班打卡时间（18:00）：早于此时段下班打卡标记为 EARLY_LEAVE（早退）
inline constexpr int    kWorkEndHour            = 18;
inline constexpr int    kWorkEndMinute          = 0;

} // namespace common

#endif // COMMON_APP_CONFIG_H
