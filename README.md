# artemis-compat

**自研 Artemis Engine 兼容运行时，为 Tyranor-Next（Android）与 NextScene（HarmonyOS）提供同一套可构建、可嵌入的引擎核心。**

项目使用 C++17 与 CMake。Android 目标产出保留 JNI／`ANativeActivity` 接口的
`libartemis.so`；HarmonyOS 目标以 `artemis::core` 接入 NextScene，最终链接进
`libengine_api.so`。同时提供 macOS 原生宿主与 `artc` CLI，便于开发和回归验证。

[快速开始](#快速开始) · [构建与接入](#构建与接入) · [架构](#架构) · [核心能力](#核心能力) · [验证](#验证与兼容状态) · [文档](#文档)

---

artemis-compat 将引擎语义与宿主 UI 解耦：资源包、脚本、图层、渲染、音频和存档由同一核心维护；
窗口、帧循环、平台呈现和应用交互由下游宿主负责，避免不同消费者各自维护一套引擎分叉。

> **兼容与合规边界**：按文件格式、接口、标签语义和输入／输出行为定义兼容范围；
> 不复制或改写未经许可的第三方实现，不含闭源中间件，不分发游戏资产、官方二进制
> 或按标题的密钥。第三方代码按其许可证保留来源和署名。

## 下游与产物

| 消费者 | 平台 | 本仓库提供 | 下游集成结果 |
| --- | --- | --- | --- |
| [Tyranor-Next](https://github.com/SIRENA-Core/Tyranor-Next) | Android arm64 | `libartemis.so` | 插件打包为 `libartemis-clean.so`，通过 JNI、`ANativeActivity` 与音频桥加载 |
| [NextScene](https://github.com/howtomakeaname/NextScene) | HarmonyOS / OpenHarmony arm64 | `artemis::core`、GLES 与 OHAudio 后端 | 链接进 `libengine_api.so`，由 Flutter OHOS 宿主加载并打包进 HAP |
| 开发与回归工具 | macOS / Linux | `artc`、可嵌入静态核心；macOS 另提供 `artemis-mac` | 用于封包检查、脚本驱动、合成测试和真实 GL 调试 |

Android 的插件重命名属于 Tyranor-Next，上游产物始终保持 `libartemis.so`。HarmonyOS 的
`libengine_api.so` 与 HAP 由 NextScene 构建系统生成，本仓库不单独产出 HAP。

上述两个项目是主要消费者，但不是接入限制。其他 Android、HarmonyOS 或桌面宿主也可通过
公开 JNI 或 CMake 接口集成；[已实测游戏清单](docs/verification.md)只是验证记录，不是支持白名单。
新游戏的实际兼容性取决于其使用的脚本标签、资源格式、E-mote 能力和宿主环境，欢迎按具体
标题与版本验证并反馈结果。

## 快速开始

要求 CMake ≥ 3.16、C++17 编译器和 zlib。FFmpeg 为可选依赖；未找到时视频解码编译为桩。

```bash
git clone https://github.com/SIRENA-Core/artemis-compat.git
cd artemis-compat

cmake -S . -B build-test -DCMAKE_BUILD_TYPE=Release -DARTC_BUILD_TESTS=ON
cmake --build build-test -j8
ctest --test-dir build-test --output-on-failure
```

回归测试使用合成夹具，不需要也不会下载商业游戏资源。

## 构建与接入

### Tyranor-Next（Android）

准备 Android NDK，然后构建 `arm64-v8a` 共享库：

```bash
ANDROID_NDK=$HOME/Library/Android/sdk/ndk/<version>
cmake -S . -B build-android \
  -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-21 \
  -DARTC_BUILD_JNI=ON \
  -DARTC_BUILD_CLI=OFF
cmake --build build-android -j8
# 产物：build-android/libartemis.so
```

发布前还应运行 `tools/check_android_exports.py`，并分别验证原始 Android 壳与
Tyranor-Next 的实际 Activity／插件加载路径。完整命令和宿主合同见[嵌入指南](docs/embedding.md)。

### NextScene（HarmonyOS / OpenHarmony）

NextScene 通过固定 Git submodule 接入本仓库，并由 OHOS NDK 将核心链接进
`libengine_api.so`：

```bash
git clone https://github.com/howtomakeaname/NextScene.git
cd NextScene
git submodule update --init --recursive
./build/build_ohos.sh release
```

DevEco Studio、API 20 SDK、Flutter OHOS、签名和安装步骤以 NextScene 文档为准。
联合开发时，可在 NextScene 的 CMake 配置中显式指定本仓库检出位置：

```bash
cmake -S . -B build/ohos/dev <existing toolchain options> \
  -DNEXTSCENE_ARTEMIS_SOURCE_DIR=/absolute/path/to/artemis-compat
```

下游应固定已发布的引擎提交，不应依赖只存在于开发机的分支或 submodule 指针。

### 其他 CMake 宿主

```cmake
add_subdirectory(third_party/artemis-compat)
target_link_libraries(my_runtime PRIVATE artemis::core)
```

作为子工程接入时，CLI、Android JNI 和 Cocoa 宿主默认关闭。宿主拥有窗口、GL context、
帧循环、输入与 UI；`EngineContext` 拥有资源包、配置、音频、脚本和渲染对象图。

## 架构

```text
                         artemis::core
          资源包 / 配置 / Lua / iet / asb / 图层 / 渲染 / 音频 / 存档
                    │                         │
          Android JNI + NativeActivity        │ CMake 嵌入
                    │                         │
             libartemis.so                    │        NextScene 嵌入层
                    │                         │       GLES + OHAudio
              Tyranor-Next                    │            │
                                              └──→ libengine_api.so → Flutter OHOS / HAP

独立开发工具：artc（CLI）与 artemis-mac（Cocoa + OpenGL）
```

这种分层保持 Android 既有 JNI 签名和 NativeActivity 入口不变，同时允许 NextScene
复用同一引擎核心，不引入 Flutter 或下游产品依赖。

## 核心能力

| 子系统 | 当前实现 |
| --- | --- |
| 资源与配置 | pf8、多包补丁链、散装文件回退；`system.ini` 多平台配置 |
| 脚本与输入 | Lua 5.1、iet／asb、表达式、事件过滤、键盘与触摸输入 |
| 文本与图层 | 多行文本、ruby、描边、逐字显示、图层树、命中测试、拖拽、补间与过渡 |
| 渲染 | GLES2 合成、移动端 GLSL、中间层蒙版／裁剪、PNG 快照；macOS 桌面 GL 适配 |
| 音频与视频 | Vorbis 流式播放、BGM／SE／语音、声道控制与淡化；OpenSL ES、OHAudio、AudioUnit；FFmpeg 可选 |
| 存档 | Pluto 值图、BOWS／BOWG 导入、自有 ARCV 检查点与场景缩略图 |
| E-mote | 部分 PSB／MDF、纹理解码、场景求值与播放能力；**不是完整 SDK 等价实现** |

详细实现范围和未实现项见[能力范围与已知限制](docs/compatibility.md)，E-mote 的逐项
证据见[能力说明](docs/emote-capability-evidence.md)。

## 开发工具

### macOS 原生宿主

```bash
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release
cmake --build build-mac --target artemis-mac -j8
./build-mac/artemis-mac "/path/to/game"  # 目录或 root.pfs；默认 --os windows
```

宿主支持脚本化触摸和快照，可用于不依赖移动设备的渲染与存档调试。

### artc CLI

```bash
artc list    <pack> [--key <hex>]           # 列出包内文件
artc verify  <pack>                         # 抽验首文件解密魔数
artc ini     <pack> system.ini              # 打印包内 ini
artc extract <pack> <name> [-o out]         # 抽取单个文件
artc runlua  <pack> system/init.lua         # 试运行启动脚本
artc runiet  <pack> <script>                # 运行 iet 剧本
artc asb     <pack> <name>                  # 解码编译脚本
artc drive   <pack> --frames N --tap x,y@f  # 帧循环驱动与触摸注入
```

## 验证与兼容状态

项目仍处于持续完善阶段，兼容性取决于游戏版本、资源形式和宿主环境。验证结论按以下层级分别记录：

1. **合成回归**：证明明确的行为不变量，不代替真实游戏测试。
2. **构建与导出检查**：证明编译、最终链接和必要符号存在，不代替 JNI 或设备行为验证。
3. **真实游戏与设备**：记录具体宿主、版本和操作路径，不以标题页或局部流程代表完整游戏验收。
4. **官方行为对照**：只有状态与条件一致时才作等价结论，不以静态分析代替运行验证。

样本结果见[验证记录](docs/verification.md)。Android、HarmonyOS、iOS 与桌面宿主的结果分别报告，
不以一个平台的成功推断另一个平台通过。

## 文档

- [嵌入指南](docs/embedding.md)：CMake、Android／OHOS 宿主合同、后端选择与检查命令。
- [能力范围与已知限制](docs/compatibility.md)：模块能力、非目标和兼容边界。
- [验证记录](docs/verification.md)：样本实测结果与验证口径。
- [E-mote 能力证据](docs/emote-capability-evidence.md)：支持项、未知项和证据等级。
- [开发规范](AGENT.md)：模块分层、行为保持、测试和提交要求。

## Star 与共建

如果这个项目对你有帮助，欢迎 **Star** 关注后续进展，也欢迎通过 Issue、Pull Request、
兼容性报告和测试用例参与共建。无论是通用引擎修复、新宿主接入，还是新游戏的兼容性验证，
都对项目有价值。

修改前请阅读[开发规范](AGENT.md)。通用引擎修复应在上游完成并附带相应回归测试，再由下游
固定发布后的提交；不要把针对单一游戏或单一宿主的临时绕过直接下沉为通用行为。

## 许可

- 本仓库源代码、构建文件和文档采用 **GNU GPL v3**，见 [LICENSE](LICENSE)。
- `third_party/lua-5.1.5` 采用 MIT 许可证。
- `third_party/stb_vorbis/stb_vorbis.c` 采用 public domain／MIT，见文件头。

部分引擎行为修补与新增模块来源于 [NextScene](https://github.com/reAAAq/KrKr2-Next)
对 artemis-compat 的 vendor 修补。第三方组件按其自身许可证分发，详见
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
