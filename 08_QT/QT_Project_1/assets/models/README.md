# AI 模型存放目录

请将你已下载的两个 OpenCV Zoo 官方 ONNX 模型直接放入本目录（`assets/models/`）：

1. `face_detection_yunet_2023mar.onnx` — 用于 **Client 打卡终端**（YuNet 轻量级实时人脸检测 + 5 关键点定位）
2. `face_recognition_sface_2021dec.onnx` — 用于 **Server 服务端**（SFace 人脸对齐 + 128 维特征向量提取与比对）

> 注意：`.onnx` 权重文件体积较大，已在根目录 `.gitignore` 中默认忽略，不建议直接提交到 Git 仓库。
> 构建项目时，顶层 `CMakeLists.txt` 会自动将本目录与 `assets/sql/` 同步到构建输出目录下，方便程序按相对路径直接加载。
