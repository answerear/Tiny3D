# CI-03：Android CI 实施方案

> **所属总纲**：[CI-00-GitHub-CI-Audit-And-Roadmap-todo.md](./CI-00-GitHub-CI-Audit-And-Roadmap-todo.md)
> **目标平台**：Android（API 26+，`arm64-v8a` & `x86_64`）
> **覆盖后端**：OpenGL ES 3、OpenGL ES 2、Vulkan、Null
> **就绪度**：🟡 中（短期可在 Windows Runner 直接落地；中期推荐改造 Host `rpp` 支持 Linux Runner 以大幅降本提速）

---

## 1. 当前 Android 构建链路审计

对照当前仓库配置（`source/Platform/Android/`、`source/Samples/*/Android/`）：

| 组件 / 配置项 | 当前仓库实际值 | 位置 |
|---|---|---|
| **AGP** | `8.5.0` | `source/Platform/Android/build.gradle:10` |
| **Gradle Wrapper** | `8.9`（自带 `gradlew` / `gradlew.bat`） | `source/Platform/Android/gradle/wrapper/gradle-wrapper.properties:6` |
| **JDK** | Java 17+（AGP 8.5 最低要求 JDK 17） | — |
| **Android SDK** | `compileSdk 33`、`targetSdk 33`、`minSdk 26`、`Build-Tools 33.0.2` | `source/Platform/Android/Tiny3D/build.gradle:15-67` |
| **Android NDK** | `24.0.8215888`（自带 CMake 3.18.1） | `source/Platform/Android/Tiny3D/build.gradle:68` |
| **ABI** | `arm64-v8a`、`x86_64` | `source/Platform/Android/Tiny3D/build.gradle:29` |
| **Runtime 部署脚本** | `tiny3d-sample-runtime.gradle` + `DeploySampleAssets.cmake`（支持 `-PTINY3D_BUILD_RMLUI=ON/OFF`） | `source/Platform/Android/tiny3d-sample-runtime.gradle` |
| **Host 反射工具 (`rpp`)** | ⚠️ **强绑定 Windows + VS 2022** | `source/Platform/Android/tiny3d-build-host-rpp.gradle:34, 52-57` |
| **Host 资源打包工具 (`BundleBuilder`)** | ⚠️ **强绑定 Windows + VS 2022**（仅 `14-ResourceApp` & `16-SkyboxApp`） | `source/Samples/14-ResourceApp/Android/app/build.gradle:78-105` |
| **Android 预编译库** | `dependencies/sdl2/prebuilt/android/`、`dependencies/freeimage/prebuilt/Android/`、`dependencies/glslang/prebuilt/Android/`（均未走 LFS，直接随 git 检出） | `dependencies/*/prebuilt/[Aa]ndroid/` |

### 1.2 Android CI 面临的 4 个真实坑点

1. **Host `rpp` 与 `BundleBuilder` 写死 Windows 路径和 VS 2022 生成器**：
   - `source/Platform/Android/tiny3d-build-host-rpp.gradle:34` 硬编码 `bin/Windows/${buildTypeCapitalized}/rpp.exe`，第 `52-57` 行硬编码 `cmake -G "Visual Studio 17 2022" -A x64`。
   - 各 `build.gradle`（`Tiny3D/build.gradle:38,47`、`01-HelloApp/Android/app/build.gradle:30,39` 等）也直接写死了 `-DTINY3D_HOST_RPP=.../bin/Windows/.../rpp.exe`。
   - **直接后果**：在不做 Gradle 脚本改造之前，Android CI **无法跑在 `ubuntu-latest` 上**，只能在 `windows-2022` 上跑。
2. **Host `rpp` configure 同样受 CMake 4.x 影响（G-01）**：
   - `tiny3d-build-host-rpp.gradle:52-57` 调用的是宿主机 PATH 里的 `cmake`（GitHub Windows Runner 上是 CMake 4.x），若未完成 CI-00 §2.1（升级 `rttr`/`protobuf` 或在 gradle `commandLine` 传 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`），`buildHostRppDebug` 阶段会失败（注意 `TINY3D_BUILD_RTTR_TOOL=ON` 跳过了 `External`，但如果顶层未升至 3.5 会挂；而 `14-ResourceApp` 的 `buildHostBundleBuilder` 是全量 host configure，会加载 `rttr`/`protobuf`，**必然受 G-01 影响**）。
3. **NDK `24.0.8215888` & `Build-Tools 33.0.2` 不再默认预装在托管 Runner 上**：
   - GitHub Runner 默认预装的是较新版 NDK（如 NDK 26/27）和 Build-Tools 34/35。
   - CI 必须通过 `sdkmanager` 显式安装 `platforms;android-33`、`build-tools;33.0.2`、`ndk;24.0.8215888`、`cmake;3.18.1`（或将 NDK 缓存起来）。
4. **避免在一次 CI 里重复编译全部 20+ 个 Sample Android 工程**：
   - 每个 Sample 的 `Android/app/build.gradle` 都独立挂接了 `../../../../CMakeLists.txt`，逐一编译 20 个工程等于把整棵引擎交叉编译 20 遍（耗时数小时）！
   - 合理做法是**精选代表性工程组合**即可实现 100% 引擎 + 插件 + 打包链路覆盖：
     - `source/Platform/Android`（独立 `Tiny3D` AAR，验证 `TINY3D_BUILD_SAMPLES=FALSE`）；
     - `source/Samples/01-HelloApp/Android`（标准最小运行时 APK + GLES3 + `DeploySampleAssets`）；
     - `source/Samples/21-RmlUiApp/Android`（验证 RmlUi + FreeType Android 交叉编译与 APK 打包，及 `TINY3D_BUILD_RMLUI=ON`）；
     - `source/Samples/14-ResourceApp/Android`（夜间任务：验证 `Host BundleBuilder` + `BundleFSArchive` 完整打包链路）。

---

## 2. 两阶段落地方案对比

| 维度 | 方案 A：短期直接落地（`windows-2022` Runner） | 方案 B：中期降本方案（`ubuntu-latest` Runner） |
|---|---|---|
| **前置代码改动** | 极少（仅需完成 CI-00 §2.1 + 检查 `sdkmanager`） | 需改造 `tiny3d-build-host-rpp.gradle` 与各 `build.gradle` 支持按宿主机 OS 选择 `rpp`（Linux 用 `Ninja`/`Unix Makefiles` + `libclang-dev`） |
| **Runner 费用倍率** | 2x | **1x（最省）** |
| **编译速度** | 较慢（Windows 文件 IO + MSVC host 编译） | 快（Linux 下 NDK Ninja + ccache 极快） |
| **LFS 需求** | ~92 MB（Windows `libclang.dll` + `SDL2.dll`） | **0 MB**（Linux 直接 `apt install libclang-dev libsdl2-dev` 编 host `rpp`） |
| **与本地开发一致性** | 与当前 `README.md §3` 完全一致 | 额外赋予 Linux/macOS 开发者编译 Android 的能力 |

**推荐策略**：**Phase 4a 先用方案 A（`windows-2022`）零阻塞上线 Android CI**；待稳定后在 **Phase 4b 改造 Gradle Host 工具跨平台化**，切换到 `ubuntu-latest`（并可顺带复用方案 A 验证 Windows 宿主机交叉编译）。

---

## 3. 方案 A 参考 Workflow 草案（`.github/workflows/ci-android.yml`）

```yaml
name: CI - Android

on:
  pull_request:
    paths:
      - 'source/CMakeLists.txt'
      - 'source/CMake/**'
      - 'source/Platform/**'
      - 'source/System/**'
      - 'source/Math/**'
      - 'source/Log/**'
      - 'source/Utils/**'
      - 'source/Framework/**'
      - 'source/Core/**'
      - 'source/Plugins/**'
      - 'source/External/**'
      - 'source/Tools/ReflectionPreprocessor/**'
      - 'source/Samples/*/Android/**'
      - 'assets/config/Android/**'
      - '.github/workflows/ci-android.yml'
  push:
    branches: [main, Refactor]
    paths-ignore:
      - 'doc/**'
      - '**.md'
      - '.cursor/**'
      - '.vscode/**'
  schedule:
    - cron: '0 19 * * *' # 北京时间凌晨 03:00
  workflow_dispatch:
    inputs:
      project:
        description: 'Android project to build'
        required: false
        default: '01-HelloApp'
        type: choice
        options: ['Tiny3D-AAR', '01-HelloApp', '21-RmlUiApp', '14-ResourceApp']
      build_type:
        description: 'Gradle build variant'
        required: false
        default: 'Debug'
        type: choice
        options: ['Debug', 'Release']

concurrency:
  group: ci-android-${{ github.ref }}
  cancel-in-progress: true

jobs:
  build-android:
    runs-on: windows-2022
    timeout-minutes: 60
    strategy:
      fail-fast: false
      matrix:
        include:
          - id: Tiny3D-AAR
            dir: source/Platform/Android
            task: ':Tiny3D:assembleDebug'
            rmlui: 'ON'
            needs_bundlebuilder: false
            run_on_pr: true
          - id: 01-HelloApp
            dir: source/Samples/01-HelloApp/Android
            task: ':app:assembleDebug'
            rmlui: 'ON'
            needs_bundlebuilder: false
            run_on_pr: true
          - id: 01-HelloApp-NoRmlUi
            dir: source/Samples/01-HelloApp/Android
            task: ':app:assembleDebug'
            rmlui: 'OFF'
            needs_bundlebuilder: false
            run_on_pr: false
          - id: 21-RmlUiApp
            dir: source/Samples/21-RmlUiApp/Android
            task: ':app:assembleDebug'
            rmlui: 'ON'
            needs_bundlebuilder: false
            run_on_pr: false
          - id: 14-ResourceApp
            dir: source/Samples/14-ResourceApp/Android
            task: ':app:assembleDebug'
            rmlui: 'ON'
            needs_bundlebuilder: true
            run_on_pr: false
    if: >-
      (github.event_name == 'pull_request' && matrix.run_on_pr) ||
      (github.event_name == 'push' && matrix.id == '01-HelloApp') ||
      (github.event_name == 'schedule') ||
      (github.event_name == 'workflow_dispatch' && matrix.id == inputs.project)

    steps:
      - name: Checkout (without LFS)
        uses: actions/checkout@v4
        with:
          lfs: false

      - name: Compute LFS include list
        id: lfs-list
        shell: bash
        run: |
          LIST="dependencies/llvm/prebuilt/Windows/x64/**,dependencies/sdl2/prebuilt/windows/x64/**"
          if [ "${{ matrix.needs_bundlebuilder }}" = "true" ]; then
            LIST="${LIST},dependencies/freeimage/prebuilt/win32/x64/**"
          fi
          echo "include=${LIST}" >> "$GITHUB_OUTPUT"

      - name: Cache Git LFS objects
        uses: actions/cache@v4
        with:
          path: .git/lfs/objects
          key: lfs-android-win-${{ matrix.needs_bundlebuilder }}-${{ hashFiles('.gitattributes', 'dependencies/llvm/prebuilt/Windows/x64/**', 'dependencies/sdl2/prebuilt/windows/x64/**') }}
          restore-keys: |
            lfs-android-win-${{ matrix.needs_bundlebuilder }}-

      - name: Pull minimal Windows Host LFS dependencies
        shell: bash
        run: |
          git lfs pull --include="${{ steps.lfs-list.outputs.include }}"

      - name: Setup JDK 17
        uses: actions/setup-java@v4
        with:
          distribution: 'temurin'
          java-version: '17'

      - name: Setup Gradle cache
        uses: gradle/actions/setup-gradle@v4

      - name: Install required Android SDK / NDK 24 / CMake 3.18.1
        shell: pwsh
        run: |
          $sdkRoot = $env:ANDROID_SDK_ROOT
          if (-not $sdkRoot) { $sdkRoot = $env:ANDROID_HOME }
          $sdkmanager = Join-Path $sdkRoot "cmdline-tools/latest/bin/sdkmanager.bat"
          & $sdkmanager --sdk_root="$sdkRoot" `
            "platforms;android-33" `
            "build-tools;33.0.2" `
            "ndk;24.0.8215888" `
            "cmake;3.18.1"
          if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

      - name: Build Android (${{ matrix.id }})
        shell: cmd
        working-directory: ${{ matrix.dir }}
        run: |
          set TASK=${{ matrix.task }}
          if "${{ github.event_name }}"=="workflow_dispatch" if "${{ inputs.build_type }}"=="Release" (
            set TASK=%TASK:Debug=Release%
          )
          call gradlew.bat %TASK% -PTINY3D_BUILD_RMLUI=${{ matrix.rmlui }} --no-daemon --stacktrace
          if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%

      - name: Verify APK / AAR contents
        shell: pwsh
        run: |
          $outputs = Get-ChildItem -Path "${{ matrix.dir }}" -Recurse -Include *.apk,*.aar |
            Where-Object { $_.FullName -match '\\build\\outputs\\' }
          if (-not $outputs) { throw "No APK or AAR output found!" }
          $outputs | Format-Table FullName, Length -AutoSize

          # 校验每个 APK 包含 arm64-v8a 与 x86_64 两个 ABI 的核心 so
          Add-Type -AssemblyName System.IO.Compression.FileSystem
          foreach ($f in $outputs | Where-Object { $_.Extension -eq '.apk' }) {
            $zip = [System.IO.Compression.ZipFile]::OpenRead($f.FullName)
            $entries = $zip.Entries.FullName
            $zip.Dispose()
            foreach ($abi in @('arm64-v8a', 'x86_64')) {
              if (-not ($entries -contains "lib/$abi/libT3DCore.so")) {
                throw "$($f.Name) missing lib/$abi/libT3DCore.so"
              }
              if (-not ($entries -contains "lib/$abi/libGLES3Renderer.so")) {
                throw "$($f.Name) missing lib/$abi/libGLES3Renderer.so"
              }
              if ('${{ matrix.rmlui }}' -eq 'ON' -and -not ($entries -contains "lib/$abi/libT3DRmlUi.so")) {
                throw "$($f.Name) missing lib/$abi/libT3DRmlUi.so"
              }
              if ('${{ matrix.rmlui }}' -eq 'OFF' -and ($entries -contains "lib/$abi/libT3DRmlUi.so")) {
                throw "$($f.Name) unexpectedly contains lib/$abi/libT3DRmlUi.so when RMLUI=OFF"
              }
            }
            Write-Host "APK verified: $($f.Name)"
          }

      - name: Upload APK / AAR (manual or schedule)
        if: github.event_name == 'workflow_dispatch' || github.event_name == 'schedule'
        uses: actions/upload-artifact@v4
        with:
          name: Tiny3D-Android-${{ matrix.id }}
          path: |
            ${{ matrix.dir }}/**/build/outputs/apk/**/*.apk
            ${{ matrix.dir }}/**/build/outputs/aar/**/*.aar
          retention-days: 7
          if-no-files-found: warn
```

---

## 4. 方案 B（Linux Runner 迁移）所需前置改造清单

若后续希望把 Android CI 迁移到更便宜、更快的 `ubuntu-latest`（并支持 Linux / macOS 宿主机开发 Android），需先完成以下 3 处解耦：

1. **泛化 `source/Platform/Android/tiny3d-build-host-rpp.gradle`**：
   - 根据 `org.gradle.internal.os.OperatingSystem.current()` 动态选择宿主机平台目录与生成器：
     - Windows：`-G "Visual Studio 17 2022" -A x64`，产出 `bin/Windows/<Config>/rpp.exe`；
     - macOS：`-G Ninja`（或 `Unix Makefiles`），产出 `bin/OSX/<Config>/rpp`（或 `rpp.app/Contents/MacOS/rpp`）；
     - Linux：`-G Ninja`，产出 `bin/Linux/<Config>/rpp`（需在 `source/Tools/ReflectionPreprocessor/CMakeLists.txt` Linux 分支补齐 `libclang` 链接与 `clang-resource` 查找）。
   - 将 `TINY3D_HOST_RPP` 注入收拢到 `tiny3d-build-host-rpp.gradle` 统一写入 `variant.externalNativeBuild.cmake.arguments`，删除 20+ 个 Sample `build.gradle` 中硬编码的 `bin/Windows/.../rpp.exe`。
2. **同样泛化 `14-ResourceApp` 与 `16-SkyboxApp` 中的 `buildHostBundleBuilder`**：
   - 抽取共用脚本 `source/Platform/Android/tiny3d-build-host-bundlebuilder.gradle`，与 `rpp` 保持相同的跨宿主机逻辑。
3. **在 `ubuntu-latest` 中启用 `ccache` / `android-sdk` 缓存**：
   - 将 NDK `24.0.8215888` 与 Gradle 缓存持久化，预计单次 PR 构建可压至 8~12 分钟以内。

---

## 5. 验收清单

- [ ] `source/Platform/Android`（`Tiny3D` AAR）在 CI 中成功构建。
- [ ] `01-HelloApp` Debug APK 在 `TINY3D_BUILD_RMLUI=ON` 与 `OFF` 下均构建成功，且 APK 内 `.so` 校验脚本通过。
- [ ] `21-RmlUiApp` Debug APK 构建成功且包含 `libT3DRmlUi.so`、`librmlui_core.so` 及 `assets/samples/ui/**`。
- [ ] `14-ResourceApp` Debug APK 构建成功（Host `BundleBuilder` + `BundleFSArchive` 链路通畅）。
- [ ] （中期）完成 Host `rpp` 跨平台改造并验证 `ubuntu-latest` Android CI。
