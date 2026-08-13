# 智能登录认证系统（Qt 作业1）

基于 **Qt 6 + SQLite + ONNX Runtime** 的桌面智能登录系统，实现作业1的全部要求：

- 账号密码登录：SHA-256 加盐加密存储，SQLite 管理用户
- 人脸识别登录：摄像头实时采集，YuNet 检测人脸 + SFace 提取 128 维特征，本地余弦相似度比对（阈值 0.45）
- 用户注册（可选录入人脸）
- 登录日志仪表盘（时间 / 用户 / 方式 / 结果）
- AI 行为式滑块验证码：拼图对齐 + 拖动轨迹行为分析（真人指数）
- 全部推理在本地离线完成（ONNX Runtime CPU 推理）

## 一、环境要求

- Windows 10/11 64 位
- Qt 6.5 及以上（推荐 Qt 6.8 LTS），**MinGW 64-bit** 套件 + Qt Creator
  - 需要勾选模块：Qt Widgets、Qt Multimedia、Qt Sql（Qt 默认包含）
- 不需要 Visual Studio，不需要单独安装 OpenCV

> ✅ 本项目已在 **Qt 6.11.1 (MinGW 13.1) + CMake + Ninja** 环境下完整编译并启动验证通过。

## 二、三步启动

### 第 1 步：安装 Qt

从 <https://www.qt.io/download-open-source> 下载 Qt 在线安装器，注册免费 Qt 账号后安装：

- `Qt 6.8.x` → 勾选 **MinGW 13.1 64-bit**
- `Developer and Designer Tools` → 勾选 **Qt Creator** 和 **MinGW 13.1.0**

> 如果官方下载慢，可在安装器设置里添加清华镜像 `https://mirrors.tuna.tsinghua.edu.cn/qt/`。

### 第 2 步：下载模型和推理库（只需一次）

右键 `scripts/setup_dependencies.ps1` → 使用 PowerShell 运行。

脚本会自动下载并放置：

| 文件 | 用途 | 大小 |
| --- | --- | --- |
| `models/face_recognition_sface_2021dec.onnx` | 人脸特征提取模型 | 约 36 MB |
| `libs/onnxruntime/onnxruntime.dll` | ONNX Runtime 推理库 | 约 60 MB |
| `third_party/onnxruntime/onnxruntime_c_api.h` | 推理库头文件 | 约 0.2 MB |

（`models/face_detection_yunet_2023mar.onnx` 人脸检测模型已随项目提供，约 0.2 MB。）

如果脚本下载失败，也可以手动下载后放到对应位置：

- SFace 模型：<https://github.com/opencv/opencv_zoo/raw/main/models/face_recognition_sface/face_recognition_sface_2021dec.onnx>
- ONNX Runtime：<https://github.com/microsoft/onnxruntime/releases/download/v1.19.2/onnxruntime-win-x64-1.19.2.zip>
  - 解压后把 `bin/onnxruntime.dll` 放到 `libs/onnxruntime/`
  - 把 `include/onnxruntime_c_api.h` 放到 `third_party/onnxruntime/`

### 第 3 步：打开并运行

1. 打开 Qt Creator → **打开项目** → 选择本目录的 `CMakeLists.txt`
2. 套件选择 **MinGW 64-bit**
3. 点击 **构建**，然后 **运行**

构建完成后程序会把 `models/` 和 `onnxruntime.dll` 自动复制到运行目录，直接可用。

## 三、使用说明

1. **注册**：点击"注册新账号"→ 输入用户名和密码
   - 密码要求：**至少 8 位，且同时包含字母和数字**（不满足会提示）
   - 推荐选择"注册并录入人脸"（对着摄像头点"录入当前人脸"）
   - 人脸唯一性：**一个人脸只能绑定一个账号**——如果这张脸已注册过，会提示并取消本次注册
2. **账号密码登录**：输入用户名密码，密码校验通过即登录成功
   - 密码正确后会弹出 **AI 行为验证**：拖动滑块使拼图块与缺口对齐，通过后显示"真人指数"
3. **人脸登录**：切到"人脸识别登录"，把脸对准摄像头，识别到已注册用户自动登录；也可点"拍照识别"
4. **登录日志**：左侧"登录日志仪表盘"查看每次登录的时间、方式、结果

> 说明：旧版（无密码规则）注册的测试账号无法通过哈希判断密码是否合规，升级后建议重新注册。

## 四、常见问题

**Q1：提示"无法加载 onnxruntime.dll"**
先运行 `scripts/setup_dependencies.ps1`。如果还不行，安装微软 VC++ 运行库：
<https://aka.ms/vs/17/release/vc_redist.x64.exe>

**Q2：人脸识别不准 / 别人也能通过 / 自己识别失败**
识别阈值在 `src/facewidget.h` 的 `kSimilarityThreshold`（默认 0.45）。

- 自己识别失败 → 调低（如 0.35）
- 别人能通过 → 调高（如 0.55）

录入时保证光线充足、正对摄像头。SFace 官方推荐阈值约 0.36，本项目默认 0.45 偏严格。

**Q3：摄像头黑屏/打不开**
检查 Windows 隐私设置中是否允许应用使用摄像头；换一个摄像头再试。

**Q4：构建时报找不到 Qt Multimedia**
安装 Qt 时确认勾选了 Multimedia 模块（Qt 6 默认包含）。

## 五、技术说明（对应作业文档）

| 作业要求 | 实现方式 |
| --- | --- |
| 账号密码登录 + 注册 | Qt Widgets 表单 + SQLite 用户表 |
| 密码加密存储 | 随机盐 + SHA-256（QCryptographicHash） |
| 人脸识别登录 | QCamera 采集 → YuNet 检测 → SFace 特征 → 余弦相似度 |
| AI 模型推理（加分项） | ONNX Runtime 本地推理，两个 ONNX 模型 |
| 人脸特征本地比对 | 128 维特征 BLOB 存 SQLite，逐用户比对 |
| 登录日志（创意加分） | login_logs 表 + 仪表盘界面 |

## 六、数据存储位置

用户账号、人脸特征、登录日志统一保存在**用户数据目录**：

```
Windows: C:\Users\<用户名>\AppData\Roaming\SmartLogin\SmartLoginSystem\login.db
```

这样无论程序从 Qt Creator 运行还是直接双击 exe 运行，都使用同一份数据。
如果 exe 旁边存在旧的 `data/login.db`，程序启动时会自动迁移到新位置。
