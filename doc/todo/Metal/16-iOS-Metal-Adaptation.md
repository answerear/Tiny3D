# 16 — iOS Metal 增量适配（可选扩展）

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[07-Array-Cube-Mip-RT-Subresource-And-Mips.md](./07-Array-Cube-Mip-RT-Subresource-And-Mips.md)。独立可选，不依赖 08～15，不阻塞 macOS。
> **状态**：`P3-3` 实施计划，未实施；外部前置待批，当前不能认定可构建或运行。
> **粗估**：3～5 人天（窗口与生命周期 1～2、能力及构建 1、设备验证 1～2；不含待批外部工作）。

## 1. 目标与边界

在 `source/Plugins/Renderer/Metal/` 内复用 01～07 的 Runtime 与纯 C++ Base，让 iOS 上的窗口、图形管线、贴图及呈现可验证。不移植 macOS Editor、Console 或 `MetalRHIProbe.app`。不改 Core、公共枚举、其他后端。E-5a/b 的 MSL 源码与选择权限不等于批准 iOS 端口、样例工程、平台或资源改包。

## 2. 独立待批前置（逐项确认）

1. **构建与平台**：`Plugins/Renderer/CMakeLists.txt` 的 iOS 默认 Metal 开关被注释，先显式传缓存开关；改父级、工具链、平台实现或依赖须另批。核验 iOS SDK、宿主反射工具、SDL2、FreeImage、rttr 等的设备和模拟器切片及平台标记；同为 arm64 也不能混用。`T3DiOSFactory.cpp` 的 `createPlatformZipAssetManager()` 返回空；使用文件系统需验证 Bundle 路径，若依赖 Zip 则先补齐平台实现。
2. **样例与签名**：`01-HelloApp`、`05-GeometryApp`、`06-TextureApp` 各自的 iOS CMake、Info.plist 和入口须核实。现有脚本有固定 `iphoneos`、`9.0`、旧签名标识、重复 `com.tiny3d.hello`、复制目录通配符等问题。需独立 Bundle ID、正确 SDK 和最低系统版本、实际目标目录、可用的插件链接/注册与签名方案。`05-GeometryApp` / `06-TextureApp` 的 `T3D_OS_IOS` 着色器分支当前是占位，须经 iOS 样例接入确认后提供非空 MSL。
3. **配置与资源**：`assets/config/iOS/Tiny3D.cfg` 仍指向 `R3DRenderer` / `Reference3D`，Hello 的复制路径也与 Texture 不同。待批后按当前配置格式选择 `MetalRenderer` / `Metal`，部署归档、解码器及 `assets/samples/textures/blocks.ttex` 等真实资源。额外样例改包见 E-10。涉及离线资产时按 [03](./03-MSL-Reflection-And-Console-Toolchain.md) 的 E-3/4/11/5c 审批，在宿主临时目录单独生成并回载 `msl_ios`；与 `msl_macos` 同占 `kMSL`，必须分包，不覆盖原资产。
4. **实测环境**：分别确认可用的 Metal 模拟器、对应 runtime 和受信任且开启开发者模式的真机、团队证书与描述文件。两条线独立记录，不能相互代验；无审批、依赖、签名、设备或验证工具的分项记**阻塞**。

## 3. `P3-3` 后端实现与错误处理

- `Runtime/CMakeLists.txt`：目前 `APPLE` 统一链 Cocoa。拆分 `TINY3D_OS_IOS` 与 macOS，iOS 链 UIKit、QuartzCore、Metal，保留 ObjC++ ARC 与 Base，排除 AppKit 及 macOS 专用子目标。框架/设备不可用要报错，不静默切 Null。
- `Source/T3DMetalWindow.mm`：`T3DSDLMobileWindow.cpp::getSystemInfo` 用 `sdlInfo.info.uikit.window` 填 `SysWMInfo.window`，它是 `UIWindow *`，不是 `UIView *` 或 GL framebuffer。主线程取实际宿主视图，挂载并持有 `CAMetalLayer` 子层；不替换 SDL 窗口。按 `view.bounds` 设置 frame，按 `contentScaleFactor` 或该窗口屏幕的 scale 同步 `contentsScale` 和取整像素 `drawableSize`，避免重复缩放。`displaySyncEnabled`、Cocoa 导入和 backing 通知仅留 macOS。
- 初始化、布局/旋转、前后台切换统一刷新尺寸；后台及零尺寸停止取 drawable，收尾在途帧并平衡 02 信号量。恢复时按实际 drawable 重建深度模板、MSAA/Resolve 和 viewport；销毁先移除观察者和自有图层。缺宿主、device、异常 nil drawable 或附件创建失败分别返回 `T3D_ERR_METAL_LAYER`、`T3D_ERR_METAL_DEVICE`、`T3D_ERR_METAL_DRAWABLE`、`T3D_ERR_METAL_TEXTURE`，记录平台、尺寸、格式，不提交空帧冒充成功。
- `Source/T3DMetalMapping.mm` 与 `Source/T3DMetalContext.mm` 的 `MetalMapPixelFormat`、`HasStencil`、`GetMetalFormatSupport`、`fillCapabilities` 同步收敛。按 SDK 可用性、GPU family 和真实样本数核验深度模板、边框采样、过滤及混合；隔离 `Depth24Unorm_Stencil8` 等不可用符号，优先验证 `Depth32Float_Stencil8`。不支持的组合拒绝创建，能力表不置位。用 Shared / Private；Memoryless 只用于设备支持且无跨 Pass 保存需求的附件，禁用 Managed。
- 保留 BC1～BC7 的 macOS 分支。`Core/Include/Kernel/T3DConstant.h` 的 `PixelFormat` 目前没有 ASTC、ETC2/EAC，不能在插件里虚构枚举。首轮只验现有可映射格式；新增压缩格式及块布局、上传和资产转换需另案批准，不计入本篇完成项。

## 4. Xcode 构建、运行与四层验收

下列是**前置解决后**的 Bash 操作，仓库根执行，不用 macOS `metal_run`。不要直接运行 `source/Projects/generate-xcode-ios.sh`：它会删除输出目录、合并旧架构并硬编码团队。旧 `source/CMake/Toolchains/iOS.cmake` 默认 armv7/i386；显式传 SDK、架构和 `IOS_PLATFORM`。若所选 CMake/Xcode 不兼容旧工具链或工程仍覆盖 SDK/输出路径，停在配置层报阻塞。

```bash
xcodebuild -version
xcodebuild -showsdks
xcrun simctl list devices available
xcrun devicectl list devices
```

每次选一条线、一个样例。预设 `IOS_SDK`（`iphonesimulator` 或 `iphoneos`）、`IOS_UDID`（对应 Xcode destination ID）、`IOS_MIN`（项目批准的最低版本）、`IOS_APP`（三个目标之一）。模拟器另设 `SIM_ARCH`（按宿主与依赖选 `arm64` 或 `x86_64`）；真机另设 `IOS_TEAM`。只对获准测试设备执行安装。示例要求前置工程已按目标实际目录打包，且工程内已有可用签名配置。

```bash
(
  set -eu
  : "${IOS_SDK:?}" "${IOS_UDID:?}" "${IOS_MIN:?}" "${IOS_APP:?}"
  case "$IOS_APP" in HelloApp|GeometryApp|TextureApp) ;; *) exit 2 ;; esac
  case "$IOS_SDK" in
    iphonesimulator)
      platform=SIMULATOR; arch="${SIM_ARCH:?}"; dest="iOS Simulator"
      signing=(CODE_SIGNING_ALLOWED=NO) ;;
    iphoneos)
      platform=OS; arch=arm64; dest=iOS
      signing=("DEVELOPMENT_TEAM=${IOS_TEAM:?}" "CODE_SIGN_IDENTITY=Apple Development") ;;
    *) exit 2 ;;
  esac
  build="$(mktemp -d "${TMPDIR:-/tmp}/tiny3d-$IOS_SDK.XXXXXX")"
  sdk="$(xcrun --sdk "$IOS_SDK" --show-sdk-path)"
  printf '构建目录：%s\n' "$build"
  cmake -S source -B "$build" -G Xcode \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/source/CMake/Toolchains/iOS.cmake" \
    -DIOS=ON -DIOS_PLATFORM="$platform" -DCMAKE_IOS_SDK_ROOT="$sdk" \
    -DCMAKE_IOS_DEVELOPER_ROOT="$(xcrun --sdk "$IOS_SDK" --show-sdk-platform-path)/Developer" \
    -DCMAKE_OSX_ARCHITECTURES="$arch" -DDEPLOYMENT_TARGET="$IOS_MIN" \
    -DCMAKE_XCODE_GENERATE_SCHEME=ON -DTINY3D_BUILD_RENDERSYSTEM_METAL=ON \
    -DTINY3D_BUILD_SAMPLES=ON -DTINY3D_BUILD_TOOLS=OFF -DTINY3D_BUILD_EDITOR=OFF
  project="$build/Tiny3D.xcodeproj"
  xcodebuild -project "$project" -list
  for target in MetalRenderer "$IOS_APP"; do
    xcodebuild -project "$project" -scheme "$target" -configuration Debug \
      -sdk "$IOS_SDK" -destination "platform=$dest,id=$IOS_UDID" \
      "ARCHS=$arch" "IPHONEOS_DEPLOYMENT_TARGET=$IOS_MIN" \
      "CONFIGURATION_BUILD_DIR=$build/products" "${signing[@]}" build
  done
  app="$build/products/$IOS_APP.app"
  test -d "$app"
  bid="$(plutil -extract CFBundleIdentifier raw -o - "$app/Info.plist")"
  test -n "$bid"
  test "$bid" != com.tiny3d.hello
  if [[ "$platform" == SIMULATOR ]]; then
    xcrun simctl bootstatus "$IOS_UDID" -b
    xcrun simctl install "$IOS_UDID" "$app"
    SIMCTL_CHILD_MTL_DEBUG_LAYER=1 SIMCTL_CHILD_MTL_SHADER_VALIDATION=1 \
      SIMCTL_CHILD_MTL_DEBUG_LAYER_ERROR_MODE=assert \
      xcrun simctl launch --console "$IOS_UDID" "$bid"
  else
    codesign --verify --strict "$app"
    xcrun devicectl device install app --device "$IOS_UDID" "$app"
    xcrun devicectl device process launch --device "$IOS_UDID" --console \
      --environment-variables '{"MTL_DEBUG_LAYER":"1","MTL_SHADER_VALIDATION":"1","MTL_DEBUG_LAYER_ERROR_MODE":"assert"}' "$bid"
  fi
)
```

确认本机 Xcode 支持对应 `devicectl` 参数；如无命令行启动支持，在生成工程选择同一 scheme、Debug 与目标设备，用 **Product → Run**。在 Scheme Diagnostics 开启 Metal API/Shader Validation、GPU Frame Capture，确认进程实际启用验证。仅有构建日志或启动 PID 不算出图。

1. **构建**：每条线记录 SDK、架构、目标、签名状态、Bundle ID 和包内插件/资源，确认 `MetalRenderer` 没被 `find_package(Metal)` 跳过。
2. **启动**：分别安装、启动三个 App，核实真实 renderer、device、UIKit layer、首帧 drawable 与 present。`HelloApp::applicationDidFinishLaunching` 只打日志，不单独证明绘制。
3. **功能命中**：`05-GeometryApp` 必须有 MSL VS/PS、有效 PSO 与实际 draw，`06-TextureApp` 必须加载 `blocks.ttex` 并命中上传、纹理/采样器绑定和采样绘制；旋转、进后台再恢复，检查尺寸变化与新帧提交。
4. **结果**：留存设备日志与帧捕获，比对几何、贴图、方向、比例及恢复后连续呈现；无验证错误、挂起或旧附件残留。零执行、回退、SKIP 均不能 PASS，缺任何一条环境只能报告该项阻塞。

## 5. 执行勾选清单

- [ ] `P3-3`：外部平台、样例、打包和两类测试环境分别获批并就绪。
- [ ] 完成 UIKit、ARC、尺寸及生命周期处理，验证错误与恢复路径。
- [ ] 校验实际格式、能力位、存储模式及不支持组合；不扩展 Core。
- [ ] 模拟器和真机分别完成三个样例的四层验收并留证。
