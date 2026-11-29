# artemis-compat

可自行构建的 Artemis Engine 兼容运行时。项目使用 C++17，提供 Android
`libartemis.so`、可嵌入核心库、macOS 原生宿主和 `artc` 命令行工具。

> **兼容与合规边界**：按文件格式、接口、标签语义和输入／输出行为定义兼容范围；
> 不复制或改写未经许可的第三方实现，不含闭源中间件，不分发游戏资产、官方二进制
> 或按标题的密钥。第三方代码按其许可证保留来源和署名。

项目仍处于早期开发阶段，兼容性取决于游戏版本、资源形式和宿主环境。欢迎通过
Issue 和 Pull Request 完善实现。样本实测记录见[验证记录](docs/verification.md)，
未实现范围见[能力范围与已知限制](docs/compatibility.md)。

## 核心能力

- **资源与配置**：pf8 读取、多包补丁链、散装文件回退，以及 `system.ini` 多平台节。
- **脚本与输入**：Lua 5.1、iet／asb 执行、表达式求值、事件过滤和键鼠／触摸输入。
- **文本与图层**：多行文本、ruby、描边、逐字显示、图层树、命中测试、拖拽和补间。
- **渲染**：GLES2 合成、过渡、移动端 GLSL、中间层蒙版和 PNG 快照。
- **音频与视频**：Vorbis 流式播放、BGM／SE／语音声道、淡入淡出；FFmpeg 视频解码可选。
- **存档**：Pluto 值图、BOWS／BOWG 导入，以及自有 ARCV 检查点和场景缩略图。
- **E-mote**：支持部分 PSB／MDF、场景求值和播放能力，但并非完整 SDK 等价实现；
  具体边界见[能力证据](docs/emote-capability-evidence.md)。
- **宿主接入**：保留 Android JNI 与 `ANativeActivity` 入口，同时提供可嵌入核心库；
  不依赖 Flutter 或特定下游产品。

详细模块能力见[能力范围与已知限制](docs/compatibility.md)。

## 构建与测试

依赖 CMake ≥ 3.16、C++17 编译器和 zlib。FFmpeg 为可选依赖；未找到时视频解码
编译为桩，不应将其视为视频功能验证通过。

### 宿主构建

```bash
cmake -B build-host -DCMAKE_BUILD_TYPE=Release
cmake --build build-host -j8
```

### 回归测试

测试使用合成夹具，不包含商业游戏资源：

```bash
cmake -B build-test -DCMAKE_BUILD_TYPE=Release -DARTC_BUILD_TESTS=ON
cmake --build build-test -j8
ctest --test-dir build-test --output-on-failure
```

### Android

```bash
NDK=$HOME/Library/Android/sdk/ndk/<version>
cmake -B build-android \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-21 \
  -DARTC_BUILD_JNI=ON -DARTC_BUILD_CLI=OFF
cmake --build build-android -j8
# 产物：build-android/libartemis.so
```

官方壳、Tyranor-Next 和通用嵌入宿主的接口约束及验证命令见
[嵌入指南](docs/embedding.md)。构建、链接或导出检查通过不等同于设备运行兼容。

### macOS 原生宿主

```bash
cmake -B build-mac -DCMAKE_BUILD_TYPE=Release
cmake --build build-mac --target artemis-mac -j8
./build-mac/artemis-mac "/path/to/game"  # 目录或 root.pfs；默认 --os windows
```

鼠标左键用于点击／拖拽，方向键、回车、退格和 Esc 映射为相应按键。

## CLI 用法

```bash
artc list    <pack> [--key <hex>]        # 列出包内文件（不传 key 时自动派生）
artc verify  <pack>                      # 抽验首文件解密魔数
artc ini     <pack> system.ini           # 打印包内 ini
artc extract <pack> <name> [-o out]      # 抽取单个文件
artc runlua  <pack> system/init.lua      # 试运行启动脚本
artc runiet  <pack> <script>             # 运行 iet 剧本
artc asb     <pack> <name>               # 解码编译脚本
artc drive   <pack> --frames N --tap x,y@f  # 帧循环驱动与触摸注入
```

## 接入官方 Android 模板壳

将 `build-android/libartemis.so` 放入模板应用的
`app/src/main/jniLibs/arm64-v8a/`，并在入口调用：

```java
com.ies_net.artemis.debug.DebugBridge.nativeInstall(
    getExternalFilesDir(null).getPath(),  // 数据目录（pf8 包所在）
    null);                                // 密钥 hex；null = 自动派生
```

`nativeInstall` 是原生库提供的附加引导入口，宿主需包含声明该 native 方法的
`com.ies_net.artemis.debug.DebugBridge` 类。原生 `[dialog]` 还需要将本仓库的
`src/jni/java/com/ies_net/artemis/debug/NativeInput.java` 一并放入 app 模块；
缺少该文件时输入框按取消处理，游戏可改用默认名继续。

## 文档

- [嵌入指南](docs/embedding.md)：CMake 接入、宿主合同、后端选择和可复现检查。
- [能力范围与已知限制](docs/compatibility.md)：模块能力、非目标和兼容边界。
- [验证记录](docs/verification.md)：样本实测结果与验证口径。
- [E-mote 能力证据](docs/emote-capability-evidence.md)：支持项、未知项和证据等级。
- [贡献与开发规范](AGENT.md)：模块分层、行为保持、测试和提交要求。

## 贡献

欢迎提交 Issue 和 Pull Request。修改前请阅读[开发规范](AGENT.md)；引擎行为变更
应附带相应回归测试，并清楚区分合成测试、构建检查、真实游戏观察和设备验证。

## 许可

- 本仓库源代码、构建文件和文档采用 **GNU GPL v3**，见 [LICENSE](LICENSE)。
- `third_party/lua-5.1.5` 采用 MIT 许可证。
- `third_party/stb_vorbis/stb_vorbis.c` 采用 public domain／MIT，见文件头。

部分引擎行为修补与新增模块来源于 [NextScene](https://github.com/reAAAq/KrKr2-Next)
对 artemis-compat 的 vendor 修补。第三方组件按其自身许可证分发，详见
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
