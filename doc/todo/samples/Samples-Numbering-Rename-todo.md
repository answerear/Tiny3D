# Tiny3D Samples 编号及重命名方案

> **登记日期**：2026-12-30
>
> **状态**：已实施（2026-12-30）。Windows（VS2019 x64）、Shader 生成校验及 UI 契约测试已验证通过；Android / macOS / iOS / Linux 需在对应平台环境或 CI 中补充验证（见第 7.3 节）。
>
> **范围**：[`source/Samples/`](../../../source/Samples/) 下的 36 个示例。`PlatformApp`、`FrameworkApp` 计划废弃，本次不编号、不改名、不删除。公共目录 `Common` 和第三方示例不参与编号。

## 1. 设计目的

给示例目录增加统一的数字前缀，让读者按名称排序时，能从早期的数学、几何和场景示例逐步浏览到光照、后处理及 GPU 功能验证。教程、技术文档和书籍也可以用编号引用示例。

源码目录、IDE 工程显示名和 Windows 可执行文件使用同一编号，方便从教程定位到工程及其运行程序。除相机示例按入门顺序提前外，其余示例按创建时间排列，编号不代表严格的难度等级。

## 2. 命名与排序规则

- 格式为 `NN-原名称`，只使用两位数字和一个半角连字符作为前缀，保留原名称的拼写和大小写。例如目录和工程均为 `01-HelloApp`，可执行文件为 `01-HelloApp.exe`。
- 按首次进入 Git 的提交时间（UTC+8）升序排列，唯一例外是将 `CameraApp` 放在 `IntersectionApp` 之后、`GeometryApp` 之前。调整后从 `01` 起连续编号，不为排除项预留空号。
- 同一天的不同提交按具体时间排序；同一提交新增多个示例时，沿用该提交中 CMake 的注册顺序。
- 已重命名的示例沿用原创建时间。旧名称被新示例复用时，新示例按自身创建时间编号。
- 后续新示例从 `37` 顺延，避免因调整学习顺序而反复修改已有路径和文档引用。

## 3. 新旧名称对照表

下表按编号连续排列。分组仅用于阅读，不增加目录层级。首次入库日期保留真实记录，不因调整教学顺序而改变。

### 3.1 基础功能（2022—2024 年）

| 首次入库日期 | 原名称 | 新目录名 / 工程显示名 | Windows 可执行文件 |
| --- | --- | --- | --- |
| 2022-04-15 | `HelloApp` | `01-HelloApp` | `01-HelloApp.exe` |
| 2022-04-15 | `TransformationApp` | `02-TransformationApp` | `02-TransformationApp.exe` |
| 2022-04-15 | `IntersectionApp` | `03-IntersectionApp` | `03-IntersectionApp.exe` |
| 2023-12-05 | `CameraApp` | `04-CameraApp` | `04-CameraApp.exe` |
| 2022-04-20 | `GeometryApp` | `05-GeometryApp` | `05-GeometryApp.exe` |
| 2022-04-20 | `TextureApp` | `06-TextureApp` | `06-TextureApp.exe` |
| 2024-04-24 | `SceneApp` | `07-SceneApp` | `07-SceneApp.exe` |

### 3.2 光照、阴影、动画与资源（2025 年）

| 首次入库日期 | 原名称 | 新目录名 / 工程显示名 | Windows 可执行文件 |
| --- | --- | --- | --- |
| 2025-03-20 | `DirectionalLightApp` | `08-DirectionalLightApp` | `08-DirectionalLightApp.exe` |
| 2025-05-05 | `PointLightApp` | `09-PointLightApp` | `09-PointLightApp.exe` |
| 2025-05-16 | `SpotLightApp` | `10-SpotLightApp` | `10-SpotLightApp.exe` |
| 2025-05-17 | `LightApp` | `11-LightApp` | `11-LightApp.exe` |
| 2025-06-23 | `ShadowApp` | `12-ShadowApp` | `12-ShadowApp.exe` |
| 2025-07-14 | `SkeletalAnimationApp` | `13-SkeletalAnimationApp` | `13-SkeletalAnimationApp.exe` |
| 2025-10-15 | `ResourceApp` | `14-ResourceApp` | `14-ResourceApp.exe` |

### 3.3 引擎功能扩展（2026 年 7—10 月）

| 首次入库日期 | 原名称 | 新目录名 / 工程显示名 | Windows 可执行文件 |
| --- | --- | --- | --- |
| 2026-07-14 | `BehaviourApp` | `15-BehaviourApp` | `15-BehaviourApp.exe` |
| 2026-08-03 | `SkyboxApp` | `16-SkyboxApp` | `16-SkyboxApp.exe` |
| 2026-08-05 | `PrefabApp` | `17-PrefabApp` | `17-PrefabApp.exe` |
| 2026-08-13 | `InputApp` | `18-InputApp` | `18-InputApp.exe` |
| 2026-09-07 | `PostProcessingApp` | `19-PostProcessingApp` | `19-PostProcessingApp.exe` |
| 2026-09-22 | `ComputeApp` | `20-ComputeApp` | `20-ComputeApp.exe` |
| 2026-10-09 | `RmlUiApp` | `21-RmlUiApp` | `21-RmlUiApp.exe` |
| 2026-10-30 | `DynamicBatchApp` | `22-DynamicBatchApp` | `22-DynamicBatchApp.exe` |

### 3.4 高级渲染技术（2026 年 11 月）

| 首次入库日期 | 原名称 | 新目录名 / 工程显示名 | Windows 可执行文件 |
| --- | --- | --- | --- |
| 2026-11-25 | `HDRApp` | `23-HDRApp` | `23-HDRApp.exe` |
| 2026-11-25 | `SRGBApp` | `24-SRGBApp` | `24-SRGBApp.exe` |
| 2026-11-26 | `PointLightShadowApp` | `25-PointLightShadowApp` | `25-PointLightShadowApp.exe` |
| 2026-11-26 | `OcclusionCullingApp` | `26-OcclusionCullingApp` | `26-OcclusionCullingApp.exe` |
| 2026-11-27 | `SoftParticleApp` | `27-SoftParticleApp` | `27-SoftParticleApp.exe` |
| 2026-11-27 | `OITApp` | `28-OITApp` | `28-OITApp.exe` |

### 3.5 高级渲染与 GPU 功能验证（2026 年 12 月）

| 首次入库日期 | 原名称 | 新目录名 / 工程显示名 | Windows 可执行文件 |
| --- | --- | --- | --- |
| 2026-12-17 | `TextureUpdateApp` | `29-TextureUpdateApp` | `29-TextureUpdateApp.exe` |
| 2026-12-18 | `ClearColorMRTApp` | `30-ClearColorMRTApp` | `30-ClearColorMRTApp.exe` |
| 2026-12-21 | `ReflectionProbeApp` | `31-ReflectionProbeApp` | `31-ReflectionProbeApp.exe` |
| 2026-12-22 | `HiZOcclusionApp` | `32-HiZOcclusionApp` | `32-HiZOcclusionApp.exe` |
| 2026-12-22 | `ReversedZApp` | `33-ReversedZApp` | `33-ReversedZApp.exe` |
| 2026-12-25 | `ResizeWindowApp` | `34-ResizeWindowApp` | `34-ResizeWindowApp.exe` |
| 2026-12-25 | `ReadbackApp` | `35-ReadbackApp` | `35-ReadbackApp.exe` |
| 2026-12-25 | `GPUQueryApp` | `36-GPUQueryApp` | `36-GPUQueryApp.exe` |

## 4. 特殊情况与历史依据

### 4.1 CameraApp 排在 IntersectionApp 之后

`CameraApp`（`8c1d5c14`）虽晚于 `GeometryApp` 和 `TextureApp` 入库，但按入门顺序排在 `03-IntersectionApp` 之后，编号为 `04-CameraApp`。这样可以先学习变换和相交测试，再了解相机。

### 4.2 GeometryApp 与 TextureApp 同时创建

两者在提交 `738a8724` 中同时加入。当时 CMake 先注册 `GeometryApp`，再注册 `TextureApp`，因此分别编号为 `05` 和 `06`。

### 4.3 DirectionalLightApp 与 LightApp 的历史关系

- 2025-03-20（`c1c702b4`）：首次创建 `LightApp`，即后来的方向光示例。
- 2025-05-02（`27b87650`）：原 `LightApp` 重命名为 `DirectionalLightApp`。
- 2025-05-17（`05e36180`）：重新创建 `LightApp`，展示方向光、点光源和聚光灯的组合效果。

因此 `DirectionalLightApp` 沿用首次创建日期，编号为 `08`；当前的 `LightApp` 编号为 `11`，排在三个单光源示例之后。

## 5. 修改范围

目录名、工程显示名和 Windows 可执行文件主名必须完全一致。内部标识沿用原名，避免影响依赖关系和动态库加载。以 `HelloApp` 为例：

| 对象 | 当前值 | 建议值 | 处理方式 |
| --- | --- | --- | --- |
| 源码目录 | `HelloApp` | `01-HelloApp` | 修改 |
| IDE 工程显示名 | `HelloApp` | `01-HelloApp` | 同步修改 |
| Windows 可执行文件 | `HelloApp.exe` | `01-HelloApp.exe` | 同步修改 |
| CMake Target | `HelloApp` | `HelloApp` | 不变 |
| C++ 类名及源文件名 | `HelloApp`、`HelloApp.cpp`、`HelloApp.h` | 原名 | 不变 |
| Android 动态库 | `libHelloApp.so` | `libHelloApp.so` | 不变 |
| Android 包名 / Apple Bundle ID | 现有标识 | 现有标识 | 不变 |
| Android 应用显示名、窗口标题 | 现有显示文字 | 可加 `01-` 前缀 | 可选，单独确认 |

## 6. 具体改法

### 6.1 源码目录与 CMake

按第 3 节移动目录，保留目录内部结构。修改 [`source/Samples/CMakeLists.txt`](../../../source/Samples/CMakeLists.txt) 中对应的 `add_subdirectory`，保留原有平台和功能条件。例如：

```cmake
add_subdirectory(01-HelloApp)
add_subdirectory(04-CameraApp)
```

检查各示例 `CMakeLists.txt` 中写死的源码路径和 `GENERATED_DIR`。已经基于 `CMAKE_CURRENT_SOURCE_DIR` 正确定位的路径无需改写。保留 `set_project_name(HelloApp)` 等目标定义，以及 [`source/CMakeLists.txt`](../../../source/CMakeLists.txt) 中按目标名建立的依赖。

仅改目录名不会改变工程显示名或 `.exe` 名。建议在各示例调用的 `tiny3d_deploy_sample(target)` 中，从示例源码目录提取一次名称，供 Visual Studio 工程显示和 Windows 输出共用：

```cmake
get_filename_component(sample_name "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
if (CMAKE_GENERATOR MATCHES "Visual Studio")
    set_property(TARGET ${target} PROPERTY PROJECT_LABEL "${sample_name}")
endif ()
if (TINY3D_OS_WINDOWS)
    set_property(TARGET ${target} PROPERTY OUTPUT_NAME "${sample_name}")
endif ()
```

例如，构建目标仍为 `HelloApp`，Visual Studio 显示 `01-HelloApp`，Windows 生成 `01-HelloApp.exe`。其他 IDE 的显示名按对应生成器或工程设置验证，不将 Windows 的输出名规则套用到 Android 动态库。

### 6.2 Shader 生成工具

同步更新 [`shaders.json`](../../../source/Tools/SampleShaderEmbedder/shaders.json) 中指向示例目录的 `outputDir`。例如：

- 原路径：`source/Samples/ReadbackApp/Generated`
- 新路径：`source/Samples/35-ReadbackApp/Generated`

公共输出 `source/Samples/Common` 保持不变。验证生成脚本与 CMake 引用指向同一目录，避免重新生成时又创建旧目录。

### 6.3 跨平台工程与脚本

- Windows：检查 Visual Studio 工程显示名、调试启动路径、安装和打包脚本。将直接引用旧 `.exe` 的命令改为新文件名；CMake 内优先通过 `$<TARGET_FILE:HelloApp>` 获取实际产物路径。
- Android：检查 Gradle、NDK、工程打开说明和清理脚本，区分目录名、目标名与动态库名。特别注意 [`source/Platform/Android/tiny3d-sample-runtime.gradle`](../../../source/Platform/Android/tiny3d-sample-runtime.gradle) 第 20 行目前直接以示例目录名作为 CMake 目标名并判断 `RmlUiApp`：

  ```groovy
  // 修改前
  def sample = projectDir.parentFile.parentFile.name

  // 修改后（剥离 NN- 编号前缀以匹配保持原名的 CMake Target）
  def sample = projectDir.parentFile.parentFile.name.replaceFirst(/^\d+-/, '')
  ```

  其余 `settings.gradle`、`build.gradle` 的相对路径仅依赖目录层级，重命名后不受影响。
- macOS、iOS、Linux：检查 Xcode、Makefile 或 Ninja 生成的路径，以及资源复制和打包步骤。

### 6.4 测试与文档

- [`source/Tests/UIContract/CMakeLists.txt`](../../../source/Tests/UIContract/CMakeLists.txt) 目前用 `Samples/${sample}` 拼接头文件目录。改名后建议读取对应 Target 的 `SOURCE_DIR`，不再假定目标名等于目录名。
- 同步更新 [`README.md`](../../../README.md)、[《一起动手实现 3D 渲染引擎》](../../一起动手实现3D渲染引擎.md) 和其他仍指向示例源码的有效链接。保留历史记录中用于说明当时状态的原名称。

## 7. 评审与实施清单

### 7.1 待评审

- [x] 核对第 3 节的 36 组目录名、工程显示名及 Windows 可执行文件名。
- [x] 确认是否将编号扩展到 Android 应用显示名和窗口标题（维持第 5 节方案：不改 Android 包名/库名/Bundle ID，仅调整目录与 Windows 可执行文件名/VS 显示名）。

### 7.2 评审通过后实施

- [x] 保留现有工作区改动（`14-ResourceApp`、`16-SkyboxApp`、`FrameworkApp` 原有未暂存改动均完整保留），按对照表完成全部 36 个目录迁移，同步构建、Shader、脚本、测试和文档路径。
- [x] 核对 `01` 至 `36` 连续且唯一，目录与原名一一对应，范围外目录（`Common`、`PlatformApp`、`FrameworkApp`）不变。
- [x] 在 Windows 构建目录（`source/vs2019-x64`）重新配置生成工程，核对全部 36 个 `.vcxproj` 的 `<ProjectName>`、`Tiny3D.sln` 路径及 Debug/Release `<TargetName>` 均为 `NN-<OriginalName>`。
- [x] 核对 CMake 逻辑目标名、Android 动态库名（`tiny3d-sample-runtime.gradle` 已剥离 `^\d+-` 前缀）、平台条件（`TINY3D_BUILD_RMLUI`、`TINY3D_OS_DESKTOP`）与功能开关未改变。
- [x] 验证 Shader 重新生成（`--verify`）、UI 测试和代表性示例运行，确认无残留旧路径或重新生成的旧目录。
- [x] 记录各平台验证结果，明确列出未验证的平台及原因。

### 7.3 验证结果记录（2026-12-30）

- **已验证通过**：
  - **路径扫描**：`source/`、`assets/`、`.github/` 全量扫描，无旧 `Samples/<OriginalName>` 失效引用；`source/Samples/` 仅包含 `01-HelloApp` .. `36-GPUQueryApp` 及 `Common`、`FrameworkApp`、`PlatformApp`。
  - **Shader 嵌入校验**：`python source/Tools/SampleShaderEmbedder/generate_sample_shaders.py --verify` 退出码 `0`（`compiled=530 | matched=61 | missing=0 | stale=0 | extra=0`），未重建旧目录。
  - **Windows（VS2019 x64）配置与工程审计**：`cmake -B source/vs2019-x64` 成功；14 个 RTTR 反射 `GENERATED_DIR` 全部解析为 `Samples/NN-<OriginalName>/Generated`；36/36 示例的 `.sln` 工程路径、`<ProjectName>` 及 Debug/Release `<TargetName>` 均为 `NN-<OriginalName>`。
  - **Windows（VS2019 Debug x64）编译**：代表性目标 `HelloApp`（`01-HelloApp.exe`）、`IntersectionApp`（`03-IntersectionApp.exe`）、`CameraApp`（`04-CameraApp.exe`）、`RmlUiApp`（`21-RmlUiApp.exe`）、`HDRApp`（`23-HDRApp.exe`）、`ReadbackApp`（`35-ReadbackApp.exe`）及全部 3 个 UI 契约测试（`RmlUiAppUITests`、`DynamicBatchAppUITests`、`ClearColorMRTAppUITests`）编译通过。
  - **Windows 运行验证**：`03-IntersectionApp.exe` 运行通过（`totalFailures=0`）；`RmlUiAppUITests.exe` 运行通过（退出码 `0`）；`18-InputApp.exe` 在 Direct3D11 与 OpenGL 4 下画面渲染正常（已修复 `ReflectionPreprocessor` 中 `parseProjectHeaderPath` 用 `replaceAll` 误删路径里 `-I` 子串导致 `18-InputApp` 的 `CubeControllerBehaviour` 未生成 RTTR 注册代码的问题）。
- **未在本环境验证的平台及原因**：
  - **Android**：已同步 [`source/Platform/Android/tiny3d-sample-runtime.gradle`](../../../source/Platform/Android/tiny3d-sample-runtime.gradle) 剥离 `^\d+-` 前缀，但当前构建机未配置 `JAVA_HOME` / JDK（`java` 不在 `PATH` 且默认 Android Studio JBR 不存在），未运行 Gradle 构建及真机启动测试。
  - **macOS / iOS / Linux**：当前环境为 Windows 宿主机，未在对应操作系统上运行 Xcode / Ninja / Makefile 构建与运行验证。
