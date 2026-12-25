# Manotete

[English](README.md) | 中文

Manotete 是一款使用 C++20 编写的多人在线视觉小说游戏。所有创作都在游戏内完成：玩家创建带语音样本的角色、绘制地图与场景、在脚本编辑器里撰写台词，然后进入联网房间一起游玩——声音以 3D 空间播放，每一场游戏都会被自动录制并可回放。

## 特性

- 角色、地图与脚本全部在游戏内创作；房间通过 ENet 建立与加入。协议版本与游戏版本都必须与房间一致才能加入：版本不一致的服务器会在列表中被标记为不兼容，被拒绝的加入会在加入界面显示原因。
- 房间剧本播放：任意已登录的管理员都能从自己的本地剧本库添加剧本，房间会同步自包含快照中的场景、立绘、音乐与语音，所有人一起观看同一段已编排的剧情，播放期间房间的交互按钮全部隐藏。
- 声音在 3D 空间中播放：随距离衰减，楼层完全阻隔，隔墙低沉并带室内回声。
- 语音合成仅通过在线 API 进行：支持阿里云百炼与 Fish Audio，可为每个角色手动填写在外部创建的 Fish Audio 音色 ID，并支持选择语气（开心、悲伤、生气、温柔、激动、害怕）。翻译可使用阿里云百炼与 TokenHub 的在线接口，也可使用可选本地推理模块承载的 Hy-MT2 模型。本地推理模块尚未完工，本地翻译路径属于开发中功能；见[状态](#状态)。
- 角色预设：保存的台词与可选录音，可从对话框的预设按钮发送；有录音的预设直接播放录音，不再经过合成或翻译。
- 管理员创建物品：每件物品有可选图片、名称、描述与位置，可放在场景、唯一角色或玩家身上；玩家可从背包出示、转交、丢弃与搜寻，电脑玩家也使用同一套操作。
- 电脑玩家：由主机驱动的角色，加入房间后听到与其位置相同的人所能听到的内容，通过工具行动（移动、切换表情、语气），并使用阿里云百炼、腾讯云 TokenHub 与 DeepSeek 的在线对话接口交谈。
- 每场游戏自动录制，可从任意观察者位置回放；录制还能作为主菜单背景播放。
- 支持 Windows（DirectX 11.1）、Linux（OpenGL 4.4）与 Android（GLES 3.1），另有用于专用服务器的无头模式。

## 构建

需要已配置好 `VCPKG_ROOT` 的 vcpkg，以及 Python 3、CMake 和 C++20 工具链（MSVC、Clang 或 GCC；代码使用了 C++20 指定初始化器，因此 GCC 必须为 15 或更新版本）。然后执行：

```
python scripts/build.py [--msvc|--clang|--gcc|--android] [--debug|--release|--minsizerel] [--inference] [--no-tests]
```

构建产物位于 `build/<工具链>-<配置>/dist`。`--inference` 会额外构建本地推理库并从 HuggingFace 下载其翻译 GGUF 模型。Android 构建还需要 Android SDK/NDK 与 JDK，并使用 `ANDROID_KEYSTORE_PATH` 和 `ANDROID_KEYSTORE_PASSWORD` 指定的密钥签名。

构建过程中的下载使用各自工具自身的代理配置：vcpkg 与 curl 遵循标准的 `HTTP_PROXY`/`HTTPS_PROXY` 环境变量（vcpkg 在 Windows 上还会自动使用系统代理），Gradle 则从 `~/.gradle/gradle.properties` 中的 `systemProp.*` 属性读取代理。构建脚本本身不设置任何代理。

## 状态

本地推理模块尚未完工，仅承载 Hy-MT2 翻译模型；语音合成都通过在线 API 进行。模型加载、GPU 流水线以及其中的数值路径都可能在没有预告的情况下变动，`--inference` 构建属于开发中产物，而非已支持的功能。在线语音合成与翻译接口不受影响，仍然可以正常使用。

## 文档

- [`docs/`](docs/) —— 游戏概念、界面、大厅、物品、录制、命令行与发布流程。
- [`AGENTS.md`](AGENTS.md) —— 编码、构建与渲染规范。

## 许可证

Manotete 以 GNU Affero 通用公共许可证第 3 版或更新版本（AGPL-3.0-or-later）授权，见 [`LICENSE.txt`](LICENSE.txt)。第三方组件及其完整的许可证文本列于 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) 与 [`licenses/`](licenses/)，简要致谢见 [`CREDITS.md`](CREDITS.md)；AGPL 源码的书面要约见 [`SOURCE_OFFER.md`](SOURCE_OFFER.md)。
