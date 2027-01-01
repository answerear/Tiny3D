# CI-02：macOS (OSX) CI 实施方案

> **所属总纲**：[CI-00-GitHub-CI-Audit-And-Roadmap-todo.md](./CI-00-GitHub-CI-Audit-And-Roadmap-todo.md)
> **目标平台**：macOS 13.0+（Apple Silicon `arm64`、Intel `x86_64`、Universal `x86_64;arm64`）
> **覆盖后端**：Metal、Null
> **前置参考**：[doc/todo/osx/Apple-Universal-Support-Plan-todo.md](../osx/Apple-Universal-Support-Plan-todo.md)
> **就绪度**：🟢 高（仓库近期已完成 macOS Universal、Xcode `libclang` 反射、SIMD 与平台层收口）

---

## 1. 当前 macOS 构建链路审计

近期仓库提交（`e1ba4ffb`、`e765f5ad`、`58329a84`、`5814ea5d`~`942407b3`）已经解决了 macOS CI 的绝大部分历史障碍：

| 能力项 | 当前状态 | 代码位置 |
|---|---|---|
| **预编译第三方库 Universal** | ✅ 全部齐备 | FreeImage、FBX SDK、DXC、LLVM、SDL2 均含 `x86_64 + arm64` 双切片 |
| **防 Homebrew 串库** | ✅ 已实现 | `source/CMakeLists.txt:129-135` 忽略 `/opt/homebrew` 与 `/usr/local` |
| **Universal `ONLY_ACTIVE_ARCH=NO`** | ✅ 已实现 | `source/CMakeLists.txt:21-25` 多架构自动关闭 `ONLY_ACTIVE_ARCH` |
| **`rpp` 链接本机 Xcode `libclang`** | ✅ 已实现 | `source/Tools/ReflectionPreprocessor/CMakeLists.txt:51-84` & `source/Tools/CMakeLists.txt:24-61` |
| **Universal 下 `rpp` 单 `-arch` 解析** | ✅ 已实现 | `source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake:242-254` |
| **多语言 `Language.h`（无 pandas）** | ✅ 已实现 | `source/Editor/TinyEditor/CMakeLists.txt:149-185` 直接调 `Python3` + `excel_to_hpp.py` |
| **Xcode Sample 命名与签名** | ✅ 已处理 | `source/Projects/generate-xcode-osx.sh:38-43` 不硬编码 `DEVELOPMENT_TEAM`；`rpp` 关闭代码签名 |
| **CMake 4.x 兼容（`rttr`/`protobuf`）** | ❌ 需先修 G-01 | `macos-14` / `macos-15` 预装 CMake 4.x（或高版本 3.x），需传 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` 或升级子项目 |

### 1.1 CI 特别注意点

1. **避免代码签名报错**：
   GitHub Actions macOS Runner 上没有 Apple Developer 证书。Xcode 生成器构建 `.app` bundle 时，如果某个目标触发默认签名可能报 `No signing certificate found`。CI 执行 `xcodebuild` / `cmake --build` 时应显式传递：
   ```bash
   CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY=""
   ```
   > `source/Editor/TinyEditor/CMakeLists.txt:220` 与部分 Sample 带有 `XCODE_ATTRIBUTE_OTHER_CODE_SIGN_FLAGS "--deep"`，在 `CODE_SIGNING_ALLOWED=NO` 下不会触发签名；如个别 Sample 仍尝试 ad-hoc 签名失败，需确认是否加上 `AD_HOC_CODE_SIGNING_ALLOWED=YES` 或清理 `--deep`。
2. **CMake `TinyEditor` / `TinyLauncher` 的 `POST_BUILD` 拷贝路径隐患**：
   `source/Editor/TinyEditor/CMakeLists.txt:224-247` 与 `TinyLauncher/CMakeLists.txt:195-218` 硬编码了 `${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}` 和 `${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}/*`：
   - **仅编 `Release` 时**，`Debug` 输出目录不存在或为空，`POST_BUILD` 的 `cmake -E copy "${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}/*" ...` 会失败！
   - **修复建议**：将上述两处改为使用 `$<TARGET_FILE_DIR:${BIN_NAME}>` 与 `$<TARGET_FILE_DIR:T3DCoreEditor>`（或按 `$<CONFIG>` 取目录），使 macOS Release 构建同样可独立通过。
3. **无头单元测试的 `rpath` / 动态库加载**：
   `CoreObjectLifecycleTests`、`CoreEditorObjectLifecycleTests`、`EditorUndoRedoTests` 已通过 `source/CMakeLists.txt:427-432` 在 macOS 上注册，均为无窗口命令行可执行文件。运行时需确保 `DYLD_LIBRARY_PATH` 或 `BUILD_RPATH` 包含 `source/lib/OSX/<Config>` 与 `dependencies/sdl2/prebuilt/osx`（若 `BUILD_RPATH` 未覆写则 CMake 构建树默认会自动带入）。
4. **LFS 裁剪节省 205 MB**：
   因为 macOS 上 `ReflectionPreprocessor` 优先链接本机 Xcode 自带的 `libclang.dylib`（`xcrun --find clang`），正常情况下完全不需要拉取 205 MB 的 `dependencies/llvm/prebuilt/OSX/libclang.dylib`，整个 macOS CI 的 LFS 冷拉量仅 **~93 MB**！
5. **Runner 成本与架构矩阵**：
   GitHub 托管 `macos-14` / `macos-15` 为 Apple Silicon (`arm64`) 机器，计费是 Linux 的 10 倍。因此：
   - **PR / Push**：仅跑 `arm64` + `Debug`（单切片，编译速度最快，约 10~15 分钟）；
   - **夜间 `schedule` / 手动触发**：跑 **Universal (`x86_64;arm64`)** + `Debug` / `Release`，并用 `lipo -archs` + `otool -L` 强制校验所有核心库、插件、工具和代表性 Sample 均具备双切片且**零 Homebrew 依赖**。

---

## 2. 产物架构与依赖污染自动校验脚本

在 Universal 构建完成后，CI 应执行如下自动验收（杜绝假 Universal 与 Homebrew 串库回归）：

```bash
set -euo pipefail
CONFIG="${BUILD_TYPE}"
LIB_DIR="source/lib/OSX/${CONFIG}"
BIN_DIR="source/bin/OSX/${CONFIG}"

check_binary() {
  local bin="$1"
  local expected_archs="$2"
  test -f "$bin" || { echo "MISSING: $bin"; exit 1; }
  local actual_archs
  actual_archs="$(lipo -archs "$bin")"
  for arch in $expected_archs; do
    if [[ ! " ${actual_archs} " =~ " ${arch} " ]]; then
      echo "ARCH MISMATCH: $bin has [${actual_archs}], missing ${arch}"
      exit 1
    fi
  done
  if otool -L "$bin" | grep -E '(/opt/homebrew/|/usr/local/)' >/dev/null; then
    echo "HOMEBREW POLLUTION detected in $bin:"
    otool -L "$bin"
    exit 1
  fi
  echo "OK [$actual_archs]: $bin"
}

EXPECTED="${ENGINE_ARCH//;/ }"
check_binary "${LIB_DIR}/libT3DPlatform.dylib" "${EXPECTED}"
check_binary "${LIB_DIR}/libT3DCore.dylib" "${EXPECTED}"
check_binary "${LIB_DIR}/libMetalRenderer.dylib" "${EXPECTED}"
check_binary "${BIN_DIR}/rpp.app/Contents/MacOS/rpp" "${EXPECTED}"
```

---

## 3. 参考 Workflow 草案（`.github/workflows/ci-macos.yml`）

```yaml
name: CI - macOS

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
    - cron: '30 18 * * *' # 北京时间凌晨 02:30
  workflow_dispatch:
    inputs:
      arch:
        description: 'macOS architecture'
        required: false
        default: 'arm64'
        type: choice
        options: ['arm64', 'x86_64', 'x86_64;arm64']
      build_type:
        description: 'Build configuration'
        required: false
        default: 'Debug'
        type: choice
        options: ['Debug', 'Release']

concurrency:
  group: ci-macos-${{ github.ref }}
  cancel-in-progress: true

jobs:
  build-and-test:
    runs-on: macos-15
    timeout-minutes: 50
    strategy:
      fail-fast: false
      matrix:
        include:
          - name: arm64-Debug
            arch: 'arm64'
            build_type: 'Debug'
            run_on_pr: true
          - name: universal-Debug
            arch: 'x86_64;arm64'
            build_type: 'Debug'
            run_on_pr: false
          - name: universal-Release
            arch: 'x86_64;arm64'
            build_type: 'Release'
            run_on_pr: false
    if: >-
      (github.event_name == 'pull_request' && matrix.run_on_pr) ||
      (github.event_name == 'push' && matrix.run_on_pr) ||
      (github.event_name == 'schedule') ||
      (github.event_name == 'workflow_dispatch' && matrix.run_on_pr)

    env:
      BUILD_DIR: source/xcode-osx
      ENGINE_ARCH: ${{ github.event_name == 'workflow_dispatch' && inputs.arch || matrix.arch }}
      BUILD_TYPE: ${{ github.event_name == 'workflow_dispatch' && inputs.build_type || matrix.build_type }}
      # 优先使用 Xcode 自带 libclang，跳过 205 MB 的 dependencies/llvm/prebuilt/OSX/libclang.dylib
      LFS_INCLUDE: >-
        dependencies/dxc/prebuilt/OSX/**,
        dependencies/fbxsdk/prebuilt/OSX/**,
        dependencies/freeimage/prebuilt/OSX/**,
        dependencies/sdl2/prebuilt/osx/**

    steps:
      - name: Checkout (without LFS)
        uses: actions/checkout@v4
        with:
          lfs: false

      - name: Cache Git LFS objects
        uses: actions/cache@v4
        with:
          path: .git/lfs/objects
          key: lfs-macos-${{ hashFiles('.gitattributes', 'dependencies/dxc/prebuilt/OSX/**', 'dependencies/fbxsdk/prebuilt/OSX/**', 'dependencies/freeimage/prebuilt/OSX/**', 'dependencies/sdl2/prebuilt/osx/**') }}
          restore-keys: |
            lfs-macos-

      - name: Pull macOS Git LFS dependencies
        run: |
          include_list=$(echo "${LFS_INCLUDE}" | tr -d ' \n')
          git lfs pull --include="${include_list}"

      - name: Print Toolchain Info
        run: |
          xcodebuild -version
          cmake --version
          python3 --version
          xcrun --find clang

      - name: Configure (Xcode)
        run: |
          cmake -S source -B "${BUILD_DIR}" \
            -G Xcode \
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
            -DCMAKE_C_COMPILER="$(xcrun -find cc)" \
            -DCMAKE_CXX_COMPILER="$(xcrun -find c++)" \
            -DCMAKE_OSX_ARCHITECTURES="${ENGINE_ARCH}" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
            -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
            -DTINY3D_BUILD_RTTR_TOOL=OFF \
            -DTINY3D_COPY_RESOURCE=ON

      - name: Build All
        run: |
          cmake --build "${BUILD_DIR}" \
            --config "${BUILD_TYPE}" \
            -- \
            -jobs "$(sysctl -n hw.ncpu)" \
            CODE_SIGNING_ALLOWED=NO \
            CODE_SIGNING_REQUIRED=NO \
            CODE_SIGN_IDENTITY=""

      - name: Verify Architectures & No Homebrew Pollution
        run: |
          set -euo pipefail
          LIB_DIR="source/lib/OSX/${BUILD_TYPE}"
          BIN_DIR="source/bin/OSX/${BUILD_TYPE}"
          EXPECTED="${ENGINE_ARCH//;/ }"

          check_bin() {
            local bin="$1"
            test -f "$bin" || { echo "MISSING: $bin"; exit 1; }
            local actual
            actual="$(lipo -archs "$bin")"
            for a in $EXPECTED; do
              [[ " ${actual} " =~ " ${a} " ]] || { echo "ARCH MISMATCH: $bin -> [$actual], want $a"; exit 1; }
            done
            if otool -L "$bin" | grep -E '(/opt/homebrew/|/usr/local/)' >/dev/null; then
              echo "HOMEBREW POLLUTION in $bin"
              otool -L "$bin"
              exit 1
            fi
            echo "OK [$actual]: $bin"
          }

          check_bin "${LIB_DIR}/libT3DPlatform.dylib"
          check_bin "${LIB_DIR}/libT3DCore.dylib"
          check_bin "${LIB_DIR}/libMetalRenderer.dylib"
          check_bin "${BIN_DIR}/rpp.app/Contents/MacOS/rpp"

      - name: Build & Run Headless Unit Tests
        run: |
          set -euo pipefail
          for target in CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests; do
            cmake --build "${BUILD_DIR}" \
              --config "${BUILD_TYPE}" \
              --target "${target}" \
              -- \
              CODE_SIGNING_ALLOWED=NO \
              CODE_SIGNING_REQUIRED=NO \
              CODE_SIGN_IDENTITY=""
          done

          BIN_DIR="source/bin/OSX/${BUILD_TYPE}"
          export DYLD_LIBRARY_PATH="${PWD}/source/lib/OSX/${BUILD_TYPE}:${PWD}/dependencies/sdl2/prebuilt/osx:${DYLD_LIBRARY_PATH:-}"
          for target in CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests; do
            echo "=== Running ${target} ==="
            "${BIN_DIR}/${target}"
          done

      - name: Upload Reflection Files (on failure)
        if: failure()
        uses: actions/upload-artifact@v4
        with:
          name: Generated-Reflection-macOS-${{ matrix.name }}
          path: |
            source/xcode-osx/System/Generated/
            source/xcode-osx/Math/Generated/
            source/xcode-osx/Core/Runtime/Generated/
            source/xcode-osx/Core/Editor/Generated/
            source/xcode-osx/Editor/TinyLauncher/Generated/
            source/xcode-osx/Editor/TinyEditor/Generated/
            source/xcode-osx/Plugins/RmlUi/Generated/
          retention-days: 7
          if-no-files-found: warn
```

---

## 4. 前置修复项与验收清单

### 4.1 需顺带修复的 macOS Release 小问题
- `source/Editor/TinyEditor/CMakeLists.txt:224-247` 与 `source/Editor/TinyLauncher/CMakeLists.txt:195-218`：将 `POST_BUILD` 里硬编码的 `${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}` / `${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}` 改为按当前构建配置（`$<TARGET_FILE_DIR:...>` / `$<CONFIG>`）解析，否则 `universal-Release` 会在 `TinyEditor` 的 `POST_BUILD` 报错。

### 4.2 验收清单
- [ ] `macos-15` 上 `arm64` Debug 全量编过（含 `MetalRenderer`、`T3DRmlUi`、`TinyEditor`、`TinyLauncher`、Tools、全部 Samples）。
- [ ] `x86_64;arm64` Universal Debug 与 Release 均编过，且 `lipo -archs` 实测所有核心库、插件与 `rpp` 均为双切片。
- [ ] `otool -L` 校验零 `/opt/homebrew/` 或 `/usr/local/` 依赖污染。
- [ ] 3 个跨平台无头单测（`CoreObjectLifecycleTests`、`CoreEditorObjectLifecycleTests`、`EditorUndoRedoTests`）全部通过。
- [ ] 若某台 Runner 上未找到 Xcode `libclang.dylib`（极罕见），明确报错或按需回退拉取仓库 `libclang.dylib`。
