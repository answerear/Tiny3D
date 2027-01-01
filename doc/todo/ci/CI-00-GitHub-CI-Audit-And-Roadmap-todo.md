# CI-00：GitHub CI 现状全面审计、共性缺陷修复与多平台演进总纲

> **审计日期**：2027-01-01（基于当前 `Refactor` 分支真实代码与二进制实测）
> **当前 Workflow**：`.github/workflows/build.yml`
> **状态**：待实施（仅完成审计与方案定稿，尚未修改任何构建或 Workflow 文件）

## 文档导航

| 编号 | 文档 | 覆盖范围 | 接入就绪度 |
|---|---|---|---|
| **CI-00** | [CI-00-GitHub-CI-Audit-And-Roadmap-todo.md](./CI-00-GitHub-CI-Audit-And-Roadmap-todo.md) | 现状审计、共性构建缺陷修复、Git LFS 带宽治理、Workflow 总体架构与分阶段路线图 | — |
| **CI-01** | [CI-01-Windows-Build-And-Test-Plan-todo.md](./CI-01-Windows-Build-And-Test-Plan-todo.md) | Windows x64 纯构建方案（VS 2022 `v143` + Vulkan SDK + 全量编译） | 🟢 **高**（修复共性 Bug 后即可上线） |
| **CI-02** | [CI-02-macOS-Build-And-Test-Plan-todo.md](./CI-02-macOS-Build-And-Test-Plan-todo.md) | macOS 纯构建方案（Apple Silicon `arm64` / Universal `x86_64;arm64` + Metal + Xcode `libclang`） | 🟢 **高**（Universal 构建链已就绪，可直接上线） |
| **CI-03** | [CI-03-Android-Build-Plan-todo.md](./CI-03-Android-Build-Plan-todo.md) | Android 纯构建方案（NDK `24.0.8215888` + AGP `8.5.0` + Gradle `8.9` + Host `rpp` 交叉编译） | 🟡 **中**（Windows Runner 可直接跑；Linux Runner 需先解耦 Host `rpp`） |
| **CI-04** | [CI-04-iOS-Build-Plan-todo.md](./CI-04-iOS-Build-Plan-todo.md) | iOS 纯构建方案（Simulator / Device 现状硬阻断分析与分阶段接入路径） | 🔴 **阻塞**（缺 SDL2 iOS 预编译、旧 toolchain 与 Metal 适配前置） |

---

## 1. 现状审计结论

`.github/workflows/build.yml` 最后一次实质更新停留在 **2026-09-20**（`commit 6552f407`），且早在 **2026-05-03**（`commit 46fab8d6`）就注释掉了 `push` 自动触发，仅剩手动 `workflow_dispatch`。

结合当前 GitHub Actions 托管 Runner 环境与仓库最新构建链路，**即使现在手动触发该 Workflow，也会必然失败**，同时还暴露出多项隐性构建 Bug、资源配额风险与多平台覆盖空白。

### 1.1 问题总览表（按严重度分级）

| 编号 | 严重度 | 类别 | 位置 | 现状问题摘要 |
|---|---|---|---|---|
| **G-01** | **P0 必然失败** | CMake 4.x 兼容 | `source/External/rttr/CMakeLists.txt:34`<br>`source/External/protobuf/cmake/CMakeLists.txt:2`<br>`.github/workflows/build.yml:69` | 托管 Runner 已升级 CMake 4.x，彻底移除 `< 3.5` 兼容。顶层 `source/CMakeLists.txt:8` 虽已升至 3.5，但 `rttr`（3.0）与 `protobuf`（3.1.3）仍低于 3.5，且 CI 未传 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`，Configure 阶段立刻报错。 |
| **G-02** | **P0 必然/高频失败** | Runner & 工具集 | `.github/workflows/build.yml:9, 21-33, 44-48, 69` | 使用滚动标签 `windows-latest`（已迁移至 `windows-2025`），却硬编码 `2022\Enterprise` 路径现场调用 `vs_installer.exe` 安装 `v141`+`v142`（`14.29`），且 `Start-Process` 未检查退出码。实际上项目已全面兼容 VS 2022 默认 `v143`。 |
| **G-03** | **P0 严重隐性 Bug** | 反射系统头丢失 | `source/CMakeLists.txt:64-65`<br>`source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake:75-118`<br>`source/Tools/ReflectionPreprocessor/Source/T3DReflectionPreprocessor.cpp:749-761` | 顶层硬编码 `CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION=10.0.17763.0`，未装该老旧 SDK 时 `Tiny3DDetectSystemIncludes.cmake` 静默丢弃全部 Windows SDK（`ucrt`/`um`/`shared`）路径，`rpp` 又清空 `%INCLUDE%`，导致 `ReflectionSettings.json` 丢失 Windows SDK 头文件。 |
| **G-04** | **P0 高频并发冲突** | 并行写竞争 | `.github/workflows/build.yml:75`<br>`source/Samples/14-ResourceApp/CMakeLists.txt:82-96`<br>`source/Samples/16-SkyboxApp/CMakeLists.txt:78-92` | CI 开启 `/maxcpucount` 并行构建，但 `14-ResourceApp` 与 `16-SkyboxApp` 的 `POST_BUILD` 都会并发调用 `BundleBuilder` 写入同一目录 `assets/samples/bundle`，触发已知的 `MSB3073` 竞争失败。 |
| **G-05** | **P0 配额风险** | Git LFS 带宽 | `.gitattributes`<br>`.github/workflows/build.yml:16-19` | 全仓 LFS 跟踪 59 个文件，实测总大小 **~1.55 GB**。`actions/checkout@v4 (lfs: true)` 全量拉取一次即可打穿 GitHub 免费账号 **1 GB/月** 的 LFS 带宽上限；矩阵 2 个 job 一次运行即消耗 ~3.1 GB。 |
| **G-06** | **P1 产物残缺** | Editor/Launcher 资源 | `source/Editor/TinyEditor/CMakeLists.txt:103-139`<br>`source/Editor/TinyLauncher/CMakeLists.txt:102-108` | 两次对同一语言 txt 文件执行 `cmake -E rename`，第二次（Release）必然失败；`TinyEditor` 仅拷贝 `Assets/editor` 到 Debug 未拷到 Release；`build.yml` 预生成步骤与 `TINY3D_COPY_RESOURCE=ON` 重复，且多余安装 `pandas/openpyxl`。 |
| **G-07** | **P1 归档滞后** | 反射与构建产物 | `.github/workflows/build.yml:79-97` | 反射产物仅上传 4 个目录，遗漏 `Editor/TinyLauncher`、`Editor/TinyEditor`、`Plugins/RmlUi` 共 3 个目录；`bin/` + `lib/` 含全部 PDB 与冗余拷贝，Debug 归档体积极大。 |
| **G-08** | **P1 后端盲区** | Vulkan 未覆盖 | `.github/workflows/build.yml`<br>`source/Plugins/Renderer/CMakeLists.txt:165-171` | Windows Runner 默认无 `VULKAN_SDK`，CMake 静默跳过 `VKRenderer`/`VKRendererEditor`/`VKRendererConsole`，Vulkan 后端零 CI 编译检查。 |
| **G-09** | **P1 平台/定时空白** | 覆盖度缺失 | `.github/workflows/` | 仅覆盖 Windows，无 macOS / Android / iOS；当前仅留手动触发，缺少每日凌晨错峰定时自动构建。 |

---

## 2. 共性构建缺陷根因分析与修复方案

以下问题属于**仓库构建系统本身的缺陷**（不仅影响 CI，也会影响本地开发），建议在重写 Workflow 之前或同步优先修复。

### 2.1 修复 G-01：CMake 4.x 兼容性

**现状定位**：
- `source/CMakeLists.txt:8` 已升级至 `cmake_minimum_required(VERSION 3.5)`；
- `source/External/rttr/CMakeLists.txt:34` 仍为 `cmake_minimum_required (VERSION 3.0)`；
- `source/External/protobuf/cmake/CMakeLists.txt:2` 仍为 `cmake_minimum_required(VERSION 3.1.3)`；
- `source/External/freetype/freetype-2.13.3/CMakeLists.txt:113` 为 `VERSION 3.0...3.5`（因带上限 `...3.5`，在 CMake 4.x 下合法）；
- `source/Platform/Android/tiny3d-build-host-rpp.gradle:52-57` 与 `source/Samples/14-ResourceApp/Android/app/build.gradle:91-95` 等 Gradle 脚本调用 host `cmake` 时同样未传 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`。

**修复方案（双保险）**：
1. **代码侧根治**：
   - 将 `source/External/rttr/CMakeLists.txt:34` 改为 `cmake_minimum_required(VERSION 3.5)`（或 `VERSION 3.5...3.27`）；
   - 将 `source/External/protobuf/cmake/CMakeLists.txt:2` 改为 `cmake_minimum_required(VERSION 3.5)`（注意检查其子目录 `third_party/googletest` 是否被启用；若关闭了 `protobuf_BUILD_TESTS` 则不会加载）；
   - 检查顶层 `source/CMakeLists.txt` 的 `cmake_minimum_required(VERSION 3.5)` 同步确认无废弃 policy 报错。
2. **CI 侧兜底**：
   - 在所有桌面端 CMake configure 命令中，以及通过环境变量 `CMAKE_POLICY_VERSION_MINIMUM=3.5`（CMake 4.0+ 支持 `CMAKE_POLICY_VERSION_MINIMUM` cache 变量，通过 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` 传入）作为防御性配置，防止未来新增第三方子项目再次踩坑。

---

### 2.2 修复 G-03：Windows SDK `10.0.17763.0` 硬编码导致 `rpp` 丢失系统头

**完整故障链（已在本机 `source/vs2019-x64/Reflect/Core/Runtime/Debug/ReflectionSettings.json` 实证复现）**：

1. `source/CMakeLists.txt:64-65` 在 `project(Tiny3D)` 之后硬编码覆写了两个变量：
   ```cmake
   set(CMAKE_SYSTEM_VERSION 10.0.17763)
   set(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION 10.0.17763.0)
   ```
2. `source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake:75-82` 读取 `CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION` 作为 Windows SDK 版本，拿到被污染的 `10.0.17763.0`（而非 `project()` 探测到的本机真实 SDK，如 `10.0.22621.0` / `10.0.26100.0`）。
3. 第 `94-113` 行检查 `if (NOT _sdk_version)`——因为 `_sdk_version` 非空（为 `10.0.17763.0`），**不会进入目录扫描兜底**，随后拼接 `${_kits_root}/Include/10.0.17763.0/{ucrt,um,shared,winrt,cppwinrt}`，在未安装 2018 年老旧 SDK 的机器上这 5 个目录全都不存在，被 `_tiny3d_append_existing_dir` 静默跳过。
4. 第 `116` 行判断 `if (_includes)`——此时 MSVC 自己的 3 个目录（`VC/Tools/MSVC/.../include` 等）已经入列，函数直接 `return()`，跳过了第 2 级 `%INCLUDE%` 兜底。
5. 运行期 `source/Tools/ReflectionPreprocessor/Source/T3DReflectionPreprocessor.cpp:749-761` 检测到配置已有 `-isystem`，主动执行 `_putenv("INCLUDE=")` 和 `_putenv("EXTERNAL_INCLUDE=")`，彻底切断 Windows SDK 头文件来源；且 `verifySystemIncludes()`（820-839 行）只判断是否存在任意一个 `-isystem`，不会拦截该残缺配置。

**修复方案（两处同时修复）**：
1. **移除 `source/CMakeLists.txt:64-65` 的过时硬编码**：
   - 删除 `set(CMAKE_SYSTEM_VERSION 10.0.17763)` 与 `set(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION 10.0.17763.0)`，让 CMake Visual Studio 生成器自动使用宿主机已安装的最新 Windows 10/11 SDK（如需指定可在命令行传 `-DCMAKE_SYSTEM_VERSION=...`）。
2. **加固 `source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake:75-115`**：
   - 选定 `_sdk_version` 候选值时，必须校验 `IS_DIRECTORY "${_kits_root}/Include/${_candidate}/um" AND IS_DIRECTORY "${_kits_root}/Include/${_candidate}/ucrt"`，若目录不存在则跳过该候选并回退到自动扫描 `_kits_root/Include/*` 取最高有效版本；
   - 在 MSVC 分支末尾额外校验 `_includes` 中必须同时包含 `vcruntime.h` 所在目录和 `ucrt` 目录（否则 `message(FATAL_ERROR ...)`，避免静默产出残缺的 `ReflectionSettings.json`）。

---

### 2.3 修复 G-04：`14-ResourceApp` 与 `16-SkyboxApp` 并行构建 `BundleBuilder` 竞争

**现状定位**：
- `source/Samples/14-ResourceApp/CMakeLists.txt:82-96` 与 `source/Samples/16-SkyboxApp/CMakeLists.txt:78-92` 各自注册了完全相同的 `POST_BUILD` 命令：
  1. 执行 `bundlebuilder --assets assets/samples/meshes --out assets/samples/bundle --binary`（写同一源码目录）；
  2. 执行 `cmake -E copy_directory assets/samples/bundle $<TARGET_FILE_DIR:...>/Assets/samples/bundle`（写同一运行目录）。
- 当 MSBuild 开启 `/maxcpucount`（或 Ninja 并行构建）时，两个 target 极易同时链接完成并同时重写 `assets/samples/bundle`，导致文件占用报错 `MSB3073`。

**修复方案（彻底解耦，恢复全并发构建）**：
1. 在 `source/Samples/CMakeLists.txt` 中抽取**单一共享自定义目标** `Tiny3DSamplesBundle`（仅在 Windows/桌面有 `BundleBuilder` 时创建）：
   ```cmake
   if (TINY3D_OS_WINDOWS AND TARGET BundleBuilder)
       set(_samples_meshes_dir "${CMAKE_SOURCE_DIR}/../assets/samples/meshes")
       set(_samples_bundle_dir "${CMAKE_SOURCE_DIR}/../assets/samples/bundle")
       set(_bundle_stamp "${CMAKE_BINARY_DIR}/SampleRuntime/$<CONFIG>/.samples_bundle.stamp")

       add_custom_target(Tiny3DSamplesBundle
           COMMAND $<TARGET_FILE:BundleBuilder>
               --assets "${_samples_meshes_dir}"
               --out    "${_samples_bundle_dir}"
               --binary
           COMMAND ${CMAKE_COMMAND} -E copy_directory
               "${_samples_bundle_dir}"
               "$<TARGET_FILE_DIR:BundleBuilder>/Assets/samples/bundle"
           WORKING_DIRECTORY $<TARGET_FILE_DIR:BundleBuilder>
           COMMENT "Building and deploying shared sample bundle")

       add_dependencies(Tiny3DSamplesBundle
           BundleBuilder
           FileSystemArchiveEditor
           MetaFSArchiveEditor
           NullRendererEditor)
       set_property(TARGET Tiny3DSamplesBundle PROPERTY FOLDER "CMakeTargets")
   endif ()
   ```
   > 进阶优化：用 `file(GLOB_RECURSE ... CONFIGURE_DEPENDS)` 配合 `add_custom_command(OUTPUT "${_bundle_stamp}" ...)` 做增量构建，源码未变动时无需重复跑 `BundleBuilder`；同时建议输出到 `${CMAKE_BINARY_DIR}/SampleRuntime/bundle` 避免污染 git 工作区中的 `assets/samples/bundle`。
2. `14-ResourceApp` 与 `16-SkyboxApp` 在 Windows 分支删掉各自的 `POST_BUILD` 打包/拷贝命令，统一改为：
   ```cmake
   add_dependencies(${BIN_NAME} Tiny3DSamplesBundle)
   ```
3. 改造完成后，**CI 与本地脚本均可安全启用 `/maxcpucount`（`-m`）全核并行构建**，Windows CI 构建耗时预计可缩短 40%~60%。

---

### 2.4 修复 G-06：Editor / Launcher 语言文件与资源拷贝缺陷

**现状定位**：
1. `source/Editor/TinyEditor/CMakeLists.txt:108-114` 和 `source/Editor/TinyLauncher/CMakeLists.txt:102-108`：
   - 连续两次 `cmake -E rename` 移动同一个 `lang-en-us.txt` / `lang-zh-hans.txt` 到 `Debug` 和 `Release` 目录，第二次 `rename` 找不到已移走的源文件而静默失败，**Release 产物缺少语言包**。
   - 连续两次 `rename` 生成的 `lang-en-us.h` 和 `lang-zh-hans.h` 到同一个 `Language/Language.h`。
   - 调用 `cmd /c generate-language.bat` 写死 `python`，且把中间文件写回源码树 `source/Tools/LanguageGenerator/...`，污染工作区。
2. `source/Editor/TinyEditor/CMakeLists.txt:103` 只将 `Assets/editor` 拷到 `Debug/Editor`，Release 目录缺失；第 `130-131` 行 `POST_BUILD` 同时拷 `TinyEditorGUI.ini` 到 Debug 和 Release 目录（未用 `$<TARGET_FILE_DIR:${BIN_NAME}>`）。
3. `source/Tools/LanguageGenerator/excel_to_hpp.py` 已经自带标准库 `zipfile + xml.etree` 解析器（第 7-49 行），**无需安装 `pandas` 和 `openpyxl`**。

**修复方案**：
1. 统一 Windows 与 macOS 的做法（参考 `TinyEditor/CMakeLists.txt:150-185` 的 macOS 分支）：
   - 用 `find_package(Python3 COMPONENTS Interpreter REQUIRED)` 直接调用 `excel_to_hpp.py`，直接输出到目标路径，避免在 `Tools/LanguageGenerator/` 目录产生中间文件；
   - 使用 `cmake -E copy_if_different` 替代 `rename` 同步到 Debug 与 Release 目录；
   - `TinyEditor` 的 `Assets/editor` 同步同时覆盖 Debug 与 Release（或统一收敛进 `POST_BUILD` 使用 `$<TARGET_FILE_DIR:${BIN_NAME}>`）；
   - `POST_BUILD` 中 `TinyEditorGUI.ini` 改为拷贝到 `$<TARGET_FILE_DIR:${BIN_NAME}>/TinyEditorGUI.ini`。
2. CI Workflow 中**删除** `pip install openpyxl pandas` 与冗余的 `Pre-generate Language.h` 步骤，仅保留 `actions/setup-python@v5` 即可。

---

## 3. Git LFS 带宽危机与按平台裁剪 + 缓存方案（G-05）

### 3.1 实测 LFS 文件分布（共 59 个文件，总计 ~1.55 GB）

通过 `git lfs ls-files -s` 统计，当前 LFS 体积构成极度不均衡：

| 目录 / 类别 | 文件数 | 体积 | 实际消费平台 | 优化空间 |
|---|---:|---:|---|---|
| `dependencies/fbxsdk/prebuilt/Windows/arm64/**` | 20 | **~480 MB** | **无**（当前无 Windows ARM64 构建） | 🔥 可在所有 CI 排除，甚至评估从仓库移除 |
| `dependencies/glslang/prebuilt/Windows/x64/Debug/**` | 8 | **~472 MB** | 仅 Windows **Debug** | 🔥 Release 与非 Windows 均无需拉取 |
| `dependencies/glslang/prebuilt/Windows/x64/Release/**` | 8 | **~59 MB** | 仅 Windows **Release** | 非 Windows 无需拉取 |
| `dependencies/llvm/prebuilt/OSX/libclang.dylib` | 1 | **205 MB** | 仅 macOS 兜底（实际优先用 Xcode 自带 `libclang.dylib`） | 🔥 macOS CI 优先链接 Xcode，可按需排除 |
| `dependencies/llvm/prebuilt/Windows/x64/libclang.*` | 2 | **~90 MB** | Windows + Android（Windows Host `rpp`） | macOS/iOS 无需拉取 |
| `dependencies/dxc/prebuilt/{Linux,OSX,Windows}/**` | 3 | **104 MB** | 各自对应平台（Linux 25 / OSX 57 / Win 22） | 按平台拉取对应 1 个 |
| `dependencies/fbxsdk/prebuilt/{Linux,OSX,Windows/x64}/**` | 6 | **~61 MB** | 各自对应平台（Linux 11 / OSX 17 / Win x64 33） | 按平台拉取对应平台 |
| `dependencies/freeimage` + `dependencies/sdl2` | 11 | **~33 MB** | 各自对应平台 | 按平台拉取 |
| **全仓合计** | **59** | **~1,550 MB** | — | **按平台裁剪可降低 70%~98% 流量** |

### 3.2 按平台精确拉取（Sparse LFS）策略

所有 Workflow 的 `actions/checkout@v4` **统一关闭 `lfs: false`**，随后配合 `actions/cache@v4` 缓存 `.git/lfs/objects`，仅在缓存未命中时按平台执行 `git lfs pull --include=...`：

| CI Job | `git lfs pull --include` 模式 | 首次冷拉体积 | 命中缓存体积 |
|---|---|---:|---:|
| **Windows Debug** | `dependencies/dxc/prebuilt/Windows/**,dependencies/fbxsdk/prebuilt/Windows/x64/debug/**,dependencies/freeimage/prebuilt/win32/x64/**,dependencies/glslang/prebuilt/Windows/x64/Debug/**,dependencies/llvm/prebuilt/Windows/x64/**,dependencies/sdl2/prebuilt/windows/x64/**` | ~613 MB | **0 MB** |
| **Windows Release** | 同上，将 `debug`/`Debug` 替换为 `release`/`Release` | ~192 MB | **0 MB** |
| **macOS** | `dependencies/dxc/prebuilt/OSX/**,dependencies/fbxsdk/prebuilt/OSX/**,dependencies/freeimage/prebuilt/OSX/**,dependencies/sdl2/prebuilt/osx/**`（若已确认走 Xcode `libclang`，跳过 205 MB 的 `llvm/prebuilt/OSX`） | **~93 MB** | **0 MB** |
| **Android (Windows Host)** | 仅 Host `rpp` 所需：`dependencies/llvm/prebuilt/Windows/x64/**,dependencies/sdl2/prebuilt/windows/x64/**`（若编 `BundleBuilder` 样例再加 `freeimage/win32/x64`） | **~92 MB** | **0 MB** |
| **Android (Linux Host，远期)** | 无 LFS 依赖（或仅 Linux `libclang`） | **~0 MB** | **0 MB** |
| **iOS** | 无（`freeimage/prebuilt/iOS/*.a` 未走 LFS；SDL2 iOS 补齐后按需添加） | **~0 MB** | **0 MB** |

### 3.3 LFS 缓存片段模板（供所有 Workflow 复用）

```yaml
      - name: Checkout (without LFS)
        uses: actions/checkout@v4
        with:
          lfs: false

      - name: Cache Git LFS objects
        id: lfs-cache
        uses: actions/cache@v4
        with:
          path: .git/lfs/objects
          key: lfs-${{ runner.os }}-${{ matrix.build_type || 'default' }}-${{ hashFiles('.gitattributes', 'dependencies/**') }}
          restore-keys: |
            lfs-${{ runner.os }}-${{ matrix.build_type || 'default' }}-

      - name: Pull platform Git LFS dependencies
        shell: bash
        run: |
          git lfs pull --include="${{ env.LFS_INCLUDE }}"
```

> **重要提醒**：即使加了缓存，建议仍评估清理 `dependencies/fbxsdk/prebuilt/Windows/arm64/`（480 MB）或将 `glslang` Debug 静态库（472 MB）改用外部 Release Asset / 包管理下载，从根源上消除 GitHub LFS 免费额度压力。

---

## 4. 目标 CI 总体架构与触发策略

### 4.1 Workflow 拆分设计

建议将单一的 `build.yml` 拆分为**按平台独立且可单独重跑**的 Workflow（或在一个 `ci.yml` 中按 `paths-filter` 分发），推荐拆分为 4 个清晰文件：

```text
.github/workflows/
├── ci-windows.yml     # Windows x64 纯构建
├── ci-macos.yml       # macOS arm64 / Universal 纯构建
├── ci-android.yml     # Android AAR + 代表性 Sample APK 纯构建
└── ci-ios.yml         # iOS 纯构建（前置条件解封后启用）
```

**优点**：
- 单平台故障可独立 `Re-run failed jobs`，互不阻塞；
- 可以为每个平台独立配置矩阵与成本控制（macOS Runner 计费倍率是 Linux 的 10 倍，Windows 是 2 倍）；
- 状态与日志清晰分离（Windows / macOS / Android / iOS 各占独立面板），查看每日凌晨错峰构建结果和手动按平台触发都更直观。

### 4.2 触发策略与职责边界：每日凌晨错峰纯构建 + 按需手动启动

**项目约定**：
1. **仅定时 + 手动，不随提交触发**：不在每次 `push` 或 `pull_request` 时自动触发构建，统一采用**「每日凌晨错峰自动构建（`schedule`，Windows 01:00 起逐小时顺延）+ 随时手动启动（`workflow_dispatch`）」**双模式；
2. **仅编译构建，不做任何运行验证**：CI 职责严格限定在 **Configure + Build（及按需归档产物）**，**不运行**任何单元测试可执行文件、`VerifySampleShaders`、模拟器冒烟或额外运行期校验脚本，保持流水线纯粹、稳定、快速。

| 触发事件 | 触发时机（UTC / 北京时间） | Windows | macOS | Android | iOS（解封后） |
|---|---|---|---|---|---|
| `push` / `pull_request` | — | ❌ 不触发 | ❌ 不触发 | ❌ 不触发 | ❌ 不触发 |
| `schedule`（每日错峰自动构建） | Windows `0 17 * * *`（**01:00**）<br>macOS `0 18 * * *`（**02:00**）<br>Android `0 19 * * *`（**03:00**）<br>iOS `0 20 * * *`（**04:00**） | Debug + Release 全量 + `TINY3D_BUILD_RMLUI=OFF` 纯构建 | Universal (`x86_64;arm64`) Debug + Release 纯构建 | `Tiny3D` AAR + `01-HelloApp`（`RMLUI=ON/OFF`）+ `21-RmlUiApp` + `14-ResourceApp` 纯构建 | Simulator + Device（无签名）纯构建 |
| `workflow_dispatch`（手动触发） | 随时按需 | 可选 `build_type` / `rmlui` / `upload_binaries` | 可选 `arch` / `build_type` | 可选 `project` / `build_type` | 可选 `sdk` / `build_type` / `build_samples` |

#### 每日定时防空转与动态矩阵（`plan` 前置 Job）

所有平台的 Workflow 建议统一加一个仅跑 ~5 秒的 `ubuntu-latest` 前置 Job `plan`：
- **手动触发（`workflow_dispatch`）**：直接输出 `should_build=true`，并根据用户填写的 `inputs` 动态生成精确的 `matrix` JSON，**只启动被选中的配置，绝不空启多余 Runner**；
- **定时触发（`schedule`）**：检查过去 24 小时内是否存在排除纯文档（`doc/**`、`*.md`、`.cursor/**`、`.vscode/**`）后的代码提交；**有新代码提交才输出 `should_build=true` 与完整夜间矩阵，连续多日无提交时自动跳过**，避免白耗 Runner 额度。

```yaml
  plan:
    runs-on: ubuntu-latest
    outputs:
      should_build: ${{ steps.check.outputs.should_build }}
      matrix: ${{ steps.check.outputs.matrix }}
    steps:
      - name: Checkout (shallow history for 24h check)
        if: github.event_name == 'schedule'
        uses: actions/checkout@v4
        with:
          lfs: false
          fetch-depth: 50
      - name: Check changes & build matrix
        id: check
        run: |
          if [ "${{ github.event_name }}" = "schedule" ]; then
            CHANGED=$(git log --since="24 hours ago" --name-only --pretty=format: \
              | grep -vE '^($|doc/|\.cursor/|\.vscode/|.*\.md$)' || true)
            if [ -z "${CHANGED}" ]; then
              echo "No non-doc code changes in last 24h; skipping nightly build."
              echo "should_build=false" >> "$GITHUB_OUTPUT"
              echo 'matrix={"include":[]}' >> "$GITHUB_OUTPUT"
              exit 0
            fi
          fi
          echo "should_build=true" >> "$GITHUB_OUTPUT"
          # 此处按各平台规则输出 matrix JSON（见 CI-01 ~ CI-04）
```

> **GitHub Actions `schedule` 分支注意点**：GitHub 仅对仓库的**默认分支（Default Branch）**按 `cron` 定时触发 `schedule`。若当前主力开发分支是 `Refactor`，需确保仓库 Default Branch 已设为 `Refactor`（或在合并至默认分支后生效）；任何分支均支持随时通过 `workflow_dispatch` 选择目标分支手动启动。

#### 通用治理配置

所有 Workflow 均应配置：
- `concurrency`：`cancel-in-progress: true`（同分支重复手动触发时自动取消旧任务，节省 Runner 分钟数和 LFS 流量）；
- `timeout-minutes`：为每个 Job 设置合理超时（如 Windows 45m、macOS 50m、Android 60m、iOS 50m），避免卡死耗尽额度；
- `upload-artifact`：默认仅上传**轻量诊断产物**（失败时的反射产物或日志），全量二进制包仅在 `workflow_dispatch` 显式勾选（或 Release 夜间构建按需保留）时上传，避免 GB 级 PDB 撑爆存储配额。

---

## 5. 分阶段实施路线图

| 阶段 | 目标 | 核心交付项 | 依赖文档 |
|---|---|---|---|
| **Phase 1：构建系统止血（P0）** | 消除本地与 CI 共性阻断 Bug | 修复 G-01（`rttr`/`protobuf` CMake 3.5）、G-03（移除 `10.0.17763.0` 硬编码并加固 SDK 探测）、G-04（抽取 `Tiny3DSamplesBundle` 目标）、G-06（修复 Editor/Launcher 语言包拷贝） | 本文 §2 |
| **Phase 2：Windows CI 重建上线（P0）** | 恢复主力平台每日凌晨 1 点 + 手动纯构建 | 新建/改造 `ci-windows.yml`（锁 `windows-2022`、切 `v143`、装 Vulkan SDK、LFS 裁剪+缓存、全量构建、补全 7 个反射目录归档） | [CI-01](./CI-01-Windows-Build-And-Test-Plan-todo.md) |
| **Phase 3：macOS CI 上线（P1）** | 保障 Apple Silicon & Universal 与 Metal 编译通过 | 新增 `ci-macos.yml`（`macos-15`、每日凌晨 2 点自动构建 + 手动指定架构） | [CI-02](./CI-02-macOS-Build-And-Test-Plan-todo.md) |
| **Phase 4：Android CI 上线（P1）** | 保障移动端 NDK / Gradle / GLES3 / RmlUi 编译打包 | 先以 Windows Runner 落地 `ci-android.yml`（AAR + 代表性 APK）；中期将 `tiny3d-build-host-rpp.gradle` 泛化支持 Linux Host 以迁移至 `ubuntu-latest` 降本 | [CI-03](./CI-03-Android-Build-Plan-todo.md) |
| **Phase 5：iOS 前置解封与 CI 接入（P2）** | 补齐 iOS 依赖与现代化工具链后接入纯构建 CI | 补齐 SDL2/FreeImage iOS XCFramework、升级 `iOS.cmake`、打通 iOS `TINY3D_HOST_RPP`、推进 `16-iOS-Metal-Adaptation.md`，随后启用 `ci-ios.yml` | [CI-04](./CI-04-iOS-Build-Plan-todo.md) |

---

## 6. 总验收清单

- [ ] **Phase 1**：`source/External/rttr` 与 `source/External/protobuf` 兼容 CMake 4.x（无 `-DCMAKE_POLICY_VERSION_MINIMUM` 也可 configure）。
- [ ] **Phase 1**：Windows `ReflectionSettings.json` 中 `SystemIncludePath` 包含当前本机真实的 MSVC + Windows SDK（`ucrt`/`um`/`shared`）目录。
- [ ] **Phase 1**：Windows 全量并行构建（`cmake --build . --config Debug -- /maxcpucount`）连续 3 次零 `MSB3073` 报错。
- [ ] **Phase 1**：Windows Release 产物 `source/bin/Windows/Release/Editor/Language/` 与 `Launcher/Language/` 均包含 `lang-en-us.txt` 和 `lang-zh-hans.txt`。
- [ ] **Phase 2**：`ci-windows.yml` 在 Debug 与 Release（含 `VKRenderer`）及 `TINY3D_BUILD_RMLUI=OFF` 下纯构建全绿，命中缓存后 LFS 流量为 0。
- [ ] **Phase 3**：`ci-macos.yml` 在 `arm64` 与 Universal (`x86_64;arm64`) 下纯构建全绿。
- [ ] **Phase 4**：`ci-android.yml` 成功构建 `Tiny3D` AAR 与代表 Sample APK（`arm64-v8a` + `x86_64`，含 `TINY3D_BUILD_RMLUI=ON/OFF`）。
- [ ] **Phase 5**：iOS 前置项解封后，`ci-ios.yml` 成功完成 iOS Simulator / Device 无签名编译。
