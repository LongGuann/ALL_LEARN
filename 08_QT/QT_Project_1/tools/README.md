# 本地人脸识别考勤与门禁系统 — 设计与验收工具包

本工具包面向 **Qt6 + C++ + CMake + 本地离线人脸模型（无云端 API）** 的从 0 到 1 开发流程，仅包含架构文档、UI 规范、验收清单与交互式 UI 原型，不包含业务源码。

## 目录内容

| 文件 | 用途说明 |
| :--- | :--- |
| [01_architecture_and_roadmap.md](./01_architecture_and_roadmap.md) | 本地模型选型（YuNet + SFace）、C/S 分工架构、TCP 防粘包二进制协议、SQLite 完整建表 SQL 与分阶段实施路线 |
| [02_ui_design_spec.md](./02_ui_design_spec.md) | 员工客户端、4 个业务弹窗、后台服务端及日历联动界面的 Qt6 控件树、布局规范与交互校验规则 |
| [03_acceptance_checklist.md](./03_acceptance_checklist.md) | 覆盖离线模型精度、客户端、服务端、TCP 并发与持久化恢复的逐项可勾选验收清单 |
| [ui/face_attendance_ui_prototype.html](./ui/face_attendance_ui_prototype.html) | **100% 离线可打开**的交互式 UI 设计原型（支持亮/暗主题切换、Qt 控件标注开关、客户端与服务端实时联动演示） |
| [models/](./models/) | 已下载的离线本地模型：`face_detection_yunet_2023mar.onnx`（228 KB）与 `face_recognition_sface_2021dec.onnx`（37 MB） |
| [env_check/install_and_verify_opencv.sh](./env_check/install_and_verify_opencv.sh) | OpenCV 4.10 C++ 开发包一键安装 + YuNet/SFace 模型加载 + 内置摄像头 `/dev/video0` 实测自检脚本 |

## 快速使用建议

1. **查看交互式 UI 原型**：直接用浏览器双击打开 `ui/face_attendance_ui_prototype.html`（不依赖网络与外部 CDN）：
   - 在「员工客户端」模拟刷脸打卡、模拟陌生人拦截，并打开 4 个业务弹窗提交测试申请；
   - 切到「后台服务端」实时审批刚才提交的申请、点击日历不同日期查看全员考勤变化、发送广播并切回客户端查看公告同步；
   - 勾选右上角 **「显示 Qt 控件标注」**，对照各区块对应的 Qt6 控件类名与布局方案直接搭建 `.ui` 或代码界面。
2. **按阶段推进开发**：按 [01_architecture_and_roadmap.md](./01_architecture_and_roadmap.md) 的阶段 0 → 阶段 6 逐步实现。
3. **逐项验收闭环**：每完成一个模块，在 [03_acceptance_checklist.md](./03_acceptance_checklist.md) 中勾选并记录实测结果。
