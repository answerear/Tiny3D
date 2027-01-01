# CI-01：Windows CI 修复与质量门禁实施方案

> **所属总纲**：[CI-00-GitHub-CI-Audit-And-Roadmap-todo.md](./CI-00-GitHub-CI-Audit-And-Roadmap-todo.md)
> **目标平台**：Windows x64（Visual Studio 2022 / MSVC `v143`）
> **覆盖后端**：D3D11、OpenGL 4、Vulkan、Null
> **就绪度**：🟢 高（完成 CI-00 §2 共性构建修复后可立即上线）

---

## 1. 当前 `.github/workflows/build.yml` 逐项问题与改造对照

| 现状（`.github/workflows/build.yml`） | 问题 | 修复后方案 |
|---|---|---|
| `on: workflow_dispatch`（`# push:` 注释） | CI 完全停用，无 PR 门禁 | 恢复 `pull_request` / `push`（带 `paths-ignore`）+ 夜间 `schedule` + `workflow_dispatch` |
| `runs-on: windows-latest` | 滚动镜像已迁至 `windows-2025`，破坏硬编码 VS 路径 | 锁定 `windows-2022`（或按需升级后统一改用 `vswhere` 探测，不再硬编码安装路径） |
| `Install MSVC v142 toolset`（21-33 行） | 每次在线装 `v141`+`v142` 耗时 5~10 分钟、硬编码 `2022\Enterprise`、不检查退出码 | **直接删除该步骤**；全面切到 VS 2022 预装默认 `v143` 工具集（与 `generate-vs2022-x64-debug.bat`、Android `tiny3d-build-host-rpp.gradle` 一致） |
| `ilammy/msvc-dev-cmd@v1`（`toolset: '14.29'`） | 依赖已删除的 v142 | 保留 `ilammy/msvc-dev-cmd@v1` 但去掉 `toolset: '14.29'`（或使用 CMake 原生推导 + 默认 `v143` 环境） |
| `pip install openpyxl pandas` + `Pre-generate Language.h`（35-59 行） | `excel_to_hpp.py` 已有标准库 fallback；configure 阶段会覆盖重生成 | 删除 `pip install` 与重复的 `Pre-generate Language.h` 步骤，仅保留 `actions/setup-python@v5` |
| 未安装 Vulkan SDK | `VKRenderer` / `VKRendererEditor` / `VKRendererConsole` 全部静默跳过 | 新增 Vulkan SDK 安装步骤（带缓存）并校验 `Vulkan_FOUND` |
| `cmake -G "Visual Studio 17 2022" -T v142 -A x64 ...`（69 行） | 缺 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`（CMake 4.x 报错）；绑死 `-T v142` | 改为 `cmake -S source -B source/vs2022-x64 -G "Visual Studio 17 2022" -A x64 -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ...` |
| `cmake --build . --config ... -- /maxcpucount`（75 行） | 触发 `14-ResourceApp`/`16-SkyboxApp` 并发 `BundleBuilder` 写冲突 `MSB3073` | 在 CI-00 §2.3 抽取 `Tiny3DSamplesBundle` 单目标后，安全保留 `/maxcpucount` |
| 未运行任何测试与校验 | 代码能编过但逻辑回归、反射异常、Shader 失步无法发现 | 新增无头单测执行 + `VerifySampleShaders` + 反射校验 |
| 上传 4 个反射目录 + 全量 `bin`/`lib`（79-97 行） | 漏掉 3 个反射目录；Debug PDB 体积极大 | 补全 7 个反射目录；按需上传精简运行时包（排除 `*.pdb` 或仅 Release/手动触发上传） |

---

## 2. 关键子项设计细节

### 2.1 Visual Studio 2022 (`v143`) 迁移核查

已确认仓库内所有 Windows 预编译依赖均不按 `v142` 锁定：
- `dependencies/sdl2/prebuilt/windows/x64/`：C ABI 动态库 `SDL2.dll` + `SDL2.lib`；
- `dependencies/freeimage/prebuilt/win32/x64/`：C ABI 动态库 `FreeImage.dll`；
- `dependencies/dxc/prebuilt/Windows/x64/`：COM C++ ABI 动态库 `dxcompiler.dll`；
- `dependencies/llvm/prebuilt/Windows/x64/`：C ABI 动态库 `libclang.dll`；
- `dependencies/fbxsdk/prebuilt/Windows/x64/{debug,release}/`：动态库 `libfbxsdk.dll`（`FindFBXSDK.cmake` 已移除 `MSVC_VERSION` 分支）；
- `dependencies/glslang/prebuilt/Windows/x64/{Debug,Release}/`：静态库；**首次切换 `v143` 跑 CI 时需重点观察链接阶段**（MSVC `v142` 与 `v143` 二进制 ABI 兼容，`_ITERATOR_DEBUG_LEVEL` 在相同 Debug/Release 配置下兼容；但若 `glslang` 开启了 `/GL` 全程序优化，不同小版本工具集链接可能报 `LNK1257`/`C1047`，如遇到则记录为需以 `v143` 重编 `glslang` 或关闭 `/GL`）。

### 2.2 Vulkan SDK 安装与缓存

使用官方或社区成熟 Action（如 `humbletim/setup-vulkan-sdk` 或直接下载 LunarG 静默安装包并配合 `actions/cache@v4`）：

```yaml
      - name: Setup Vulkan SDK
        uses: humbletim/setup-vulkan-sdk@v1.2.0
        with:
          vulkan-version: '1.3.296.0'
          vulkan-use-cache: true
          vulkan-components: 'com.lunarg.vulkan.core'
```

Configure 后应显式校验 CMake 缓存，防止 `VKRenderer` 再次静默跳过：
```powershell
$cache = Get-Content source/vs2022-x64/CMakeCache.txt -Raw
if ($cache -notmatch 'Vulkan_LIBRARY:FILEPATH=.*vulkan-1\.lib') {
  Write-Error "Vulkan SDK was not detected by CMake; VKRenderer would be silently skipped!"
  exit 1
}
```

### 2.3 自动化测试与静态校验门禁

当前仓库 `source/Tests/` 下已有 3 个测试目录（所有测试 target 均声明为 `EXCLUDE_FROM_ALL`，`ALL_BUILD` 默认不会编译它们，CI 必须显式 `--target` 构建并运行）：

| 测试目标 | 所在目录 | 依赖窗口 / GPU | CI 可运行性 |
|---|---|---|---:|
| `CoreObjectLifecycleTests` | `source/Tests/CoreObjectLifecycle` | 否（纯 `T3DCore` 内存对象生命周期） | ✅ 直接运行 |
| `CoreEditorObjectLifecycleTests` | `source/Tests/CoreObjectLifecycle` | 否（纯 `T3DCoreEditor` 对象生命周期） | ✅ 直接运行 |
| `EditorUndoRedoTests` | `source/Tests/EditorUndoRedo` | 否（纯 Undo/Redo 核心逻辑 V1~V12） | ✅ 直接运行 |
| `UIContractTests` | `source/Tests/UIContract` | 否（Core UI 契约） | ✅ 直接运行 |
| `RmlModelTests` | `source/Tests/UIContract` | 否（RmlUi 数据模型适配器） | ✅ 直接运行 |
| `RmlUiAppUITests` / `DynamicBatchAppUITests` / `ClearColorMRTAppUITests` | `source/Tests/UIContract` | ⚠️ 走 `Agent` 主循环与渲染插件 | 需确认是否支持 `NullRenderer` 无头模式；若依赖 D3D11/GL4 窗口，则仅编译校验（或配合 WARP/NullRenderer 后续启用运行） |

此外，还可纳入两项高价值校验：
1. **内嵌 Sample Shader 一致性校验**：
   ```cmd
   cmake --build source/vs2022-x64 --config Debug --target VerifySampleShaders
   ```
   对应 `source/CMakeLists.txt:530-538`，确保 `assets` / 权威 HLSL 源码与 `Samples/Common/SampleShaders_*.h` 保持同步。
2. **反射产物非空与系统头校验**：
   在 Configure 后检查 `source/vs2022-x64/Reflect/Core/Runtime/Debug/ReflectionSettings.json` 中 `SystemIncludePath` 必须同时包含 `MSVC` 与 `Windows Kits/10/Include/.../ucrt`；Build 后可调用 `source/Projects/verify-reflection-output.ps1` 验证反射生成完整性。

### 2.4 条件编译开关矩阵（夜间任务）

建议夜间 `schedule` 额外增加一组配置验证 `TINY3D_BUILD_RMLUI=OFF`（确保关闭 RmlUi 后 Core、Samples、DeploySampleAssets 不会出现漏宏或链接错误）。

### 2.5 完整反射产物归档清单（7 个模块）

对照 `source/CMakeLists.txt:567-613`，补齐全部 7 个反射产物目录：
```yaml
          path: |
            source/vs2022-x64/System/Generated/
            source/vs2022-x64/Math/Generated/
            source/vs2022-x64/Core/Runtime/Generated/
            source/vs2022-x64/Core/Editor/Generated/
            source/vs2022-x64/Editor/TinyLauncher/Generated/
            source/vs2022-x64/Editor/TinyEditor/Generated/
            source/vs2022-x64/Plugins/RmlUi/Generated/
```

---

## 3. 参考 Workflow 草案（`.github/workflows/ci-windows.yml`）

> 下面草案假设 CI-00 §2 的 4 项共性修复（G-01、G-03、G-04、G-06）已完成；若暂未完成 G-04（`BundleBuilder` 并发竞争），请先临时去掉 `-- /maxcpucount`。

```yaml
name: CI - Windows

on:
  pull_request:
    paths-ignore:
      - 'doc/**'
      - '**.md'
      - '.cursor/**'
      - '.vscode/**'
  push:
    branches: [main, Refactor]
    paths-ignore:
      - 'doc/**'
      - '**.md'
      - '.cursor/**'
      - '.vscode/**'
  schedule:
    - cron: '0 18 * * *' # 北京时间凌晨 02:00
  workflow_dispatch:
    inputs:
      build_type:
        description: 'Build configuration (Debug, Release, or Both)'
        required: false
        default: 'Both'
        type: choice
        options: [Debug, Release, Both]
      upload_binaries:
        description: 'Upload full Windows binaries as workflow artifact'
        required: false
        default: false
        type: boolean

concurrency:
  group: ci-windows-${{ github.ref }}
  cancel-in-progress: true

jobs:
  build-and-test:
    runs-on: windows-2022
    timeout-minutes: 45
    strategy:
      fail-fast: false
      matrix:
        include:
          - build_type: Debug
            rmlui: 'ON'
            lfs_fbx: 'debug'
            lfs_glslang: 'Debug'
            run_on_pr: true
          - build_type: Release
            rmlui: 'ON'
            lfs_fbx: 'release'
            lfs_glslang: 'Release'
            run_on_pr: false
          - build_type: Debug
            rmlui: 'OFF'
            lfs_fbx: 'debug'
            lfs_glslang: 'Debug'
            run_on_pr: false
    if: >-
      (github.event_name == 'pull_request' && matrix.run_on_pr) ||
      (github.event_name == 'push' && matrix.rmlui == 'ON') ||
      (github.event_name == 'schedule') ||
      (github.event_name == 'workflow_dispatch' && matrix.rmlui == 'ON' &&
        (inputs.build_type == 'Both' || inputs.build_type == matrix.build_type))

    env:
      BUILD_DIR: source/vs2022-x64
      LFS_INCLUDE: >-
        dependencies/dxc/prebuilt/Windows/**,
        dependencies/fbxsdk/prebuilt/Windows/x64/${{ matrix.lfs_fbx }}/**,
        dependencies/freeimage/prebuilt/win32/x64/**,
        dependencies/glslang/prebuilt/Windows/x64/${{ matrix.lfs_glslang }}/**,
        dependencies/llvm/prebuilt/Windows/x64/**,
        dependencies/sdl2/prebuilt/windows/x64/**

    steps:
      - name: Checkout (without LFS)
        uses: actions/checkout@v4
        with:
          lfs: false

      - name: Cache Git LFS objects
        uses: actions/cache@v4
        with:
          path: .git/lfs/objects
          key: lfs-win-${{ matrix.build_type }}-${{ hashFiles('.gitattributes', 'dependencies/dxc/prebuilt/Windows/**', 'dependencies/fbxsdk/prebuilt/Windows/x64/**', 'dependencies/freeimage/prebuilt/win32/x64/**', 'dependencies/glslang/prebuilt/Windows/x64/**', 'dependencies/llvm/prebuilt/Windows/x64/**', 'dependencies/sdl2/prebuilt/windows/x64/**') }}
          restore-keys: |
            lfs-win-${{ matrix.build_type }}-

      - name: Pull Windows Git LFS dependencies
        shell: bash
        run: |
          include_list=$(echo "${LFS_INCLUDE}" | tr -d ' \n')
          git lfs pull --include="${include_list}"

      - name: Setup Python
        uses: actions/setup-python@v5
        with:
          python-version: '3.12'

      - name: Setup Vulkan SDK
        uses: humbletim/setup-vulkan-sdk@v1.2.0
        with:
          vulkan-version: '1.3.296.0'
          vulkan-use-cache: true
          vulkan-components: 'com.lunarg.vulkan.core'

      - name: Setup MSVC dev environment (VS 2022 v143)
        uses: ilammy/msvc-dev-cmd@v1
        with:
          arch: x64

      - name: Configure
        shell: pwsh
        run: |
          cmake -S source -B ${{ env.BUILD_DIR }} `
            -G "Visual Studio 17 2022" -A x64 `
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 `
            -DTINY3D_BUILD_RTTR_TOOL=OFF `
            -DTINY3D_COPY_RESOURCE=ON `
            -DTINY3D_BUILD_RMLUI=${{ matrix.rmlui }} `
            -DCMAKE_BUILD_TYPE=${{ matrix.build_type }}

      - name: Verify CMake detection (Vulkan & Reflection SDK headers)
        shell: pwsh
        run: |
          $cache = Get-Content "${{ env.BUILD_DIR }}/CMakeCache.txt" -Raw
          if ($cache -notmatch 'Vulkan_LIBRARY:FILEPATH=.*vulkan-1\.lib') {
            throw "Vulkan SDK not found by CMake!"
          }
          $jsonPath = "${{ env.BUILD_DIR }}/Reflect/Core/Runtime/${{ matrix.build_type }}/ReflectionSettings.json"
          $json = Get-Content $jsonPath -Raw | ConvertFrom-Json
          $hasUcrt = $json.SystemIncludePath | Where-Object { $_ -match '/ucrt$' }
          if (-not $hasUcrt) {
            throw "ReflectionSettings.json is missing Windows SDK ucrt include path: $($json.SystemIncludePath -join '; ')"
          }
          Write-Host "Verified Vulkan SDK and $($json.SystemIncludePath.Count) system include dirs."

      - name: Build All
        shell: pwsh
        run: |
          cmake --build ${{ env.BUILD_DIR }} --config ${{ matrix.build_type }} -- /maxcpucount

      - name: Build & Run Headless Unit Tests
        shell: pwsh
        run: |
          $targets = @(
            'CoreObjectLifecycleTests',
            'CoreEditorObjectLifecycleTests',
            'EditorUndoRedoTests',
            'UIContractTests'
          )
          if ('${{ matrix.rmlui }}' -eq 'ON') {
            $targets += 'RmlModelTests'
          }
          cmake --build ${{ env.BUILD_DIR }} --config ${{ matrix.build_type }} --target $targets -- /maxcpucount

          $binDir = "source/bin/Windows/${{ matrix.build_type }}"
          foreach ($t in $targets) {
            Write-Host "=== Running $t ==="
            Push-Location $binDir
            & "./$t.exe"
            $code = $LASTEXITCODE
            Pop-Location
            if ($code -ne 0) { throw "$t failed with exit code $code" }
          }

      - name: Verify Embedded Sample Shaders
        if: matrix.build_type == 'Debug' && matrix.rmlui == 'ON'
        shell: pwsh
        run: |
          cmake --build ${{ env.BUILD_DIR }} --config Debug --target VerifySampleShaders

      - name: Upload Reflection Files (on failure or Release)
        if: failure() || matrix.build_type == 'Release'
        uses: actions/upload-artifact@v4
        with:
          name: Generated-Reflection-Win-${{ matrix.build_type }}-RmlUi-${{ matrix.rmlui }}
          path: |
            source/vs2022-x64/System/Generated/
            source/vs2022-x64/Math/Generated/
            source/vs2022-x64/Core/Runtime/Generated/
            source/vs2022-x64/Core/Editor/Generated/
            source/vs2022-x64/Editor/TinyLauncher/Generated/
            source/vs2022-x64/Editor/TinyEditor/Generated/
            source/vs2022-x64/Plugins/RmlUi/Generated/
          retention-days: 7
          if-no-files-found: warn

      - name: Upload Build Binaries (manual or Release)
        if: >-
          (github.event_name == 'workflow_dispatch' && inputs.upload_binaries) ||
          (github.event_name == 'push' && matrix.build_type == 'Release' && matrix.rmlui == 'ON')
        uses: actions/upload-artifact@v4
        with:
          name: Tiny3D-Windows-x64-${{ matrix.build_type }}
          path: |
            source/bin/Windows/${{ matrix.build_type }}/
            !source/bin/Windows/${{ matrix.build_type }}/**/*.pdb
            source/lib/Windows/${{ matrix.build_type }}/*.lib
          retention-days: 7
```

---

## 4. 实施注意事项与排查清单

1. **首次切 `v143` 观察 `glslang` 静态库链接**：若 `GL4Renderer`/`VKRenderer` 链接 `dependencies/glslang/prebuilt/Windows/x64` 时报编译器版本不兼容（如 `/GL` 导致的 `C1047`），需要确认是否重编 `glslang` 预编译库或改用 Vulkan SDK 自带的 `glslang`。
2. **`SampleUITests`（`RmlUiAppUITests` 等）**：目前未放入自动运行列表，仅可在确认能在无物理 GPU 的 GitHub Runner（无图形驱动 / 仅软件渲染或 NullRenderer）稳定退出后再加入。
3. **D3D11 Debug Layer**：GitHub Runner 未开启 `Graphics.Tools`，运行期测试不能创建 D3D11 Debug Device；上述 5 个无头单元测试均不创建 D3D11 设备，可安全运行。
4. **验证勾选**：
   - [ ] `v143` 全量 Debug + Release 编译零错误（含 `VKRenderer`、`D3D11Renderer`、`GL4Renderer`、`T3DRmlUi`、`TinyEditor`、`TinyLauncher`、全部 Samples 与 Tools）。
   - [ ] 5 个无头单元测试在 Debug 与 Release 均退出码 0。
   - [ ] `VerifySampleShaders` 在 CI 中通过。
   - [ ] `TINY3D_BUILD_RMLUI=OFF` 矩阵通过。
   - [ ] 第二次运行命中 LFS 缓存，网络拉取量为 0。
