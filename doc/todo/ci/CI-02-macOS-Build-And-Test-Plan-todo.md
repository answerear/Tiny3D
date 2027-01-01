# CI-02：macOS (OSX) CI 纯构建实施方案

> **所属总纲**：[CI-00-GitHub-CI-Audit-And-Roadmap-todo.md](./CI-00-GitHub-CI-Audit-And-Roadmap-todo.md)
> **目标平台**：macOS 13.0+（Apple Silicon `arm64`、Intel `x86_64`、Universal `x86_64;arm64`）
> **覆盖后端**：Metal、Null
> **CI 范围**：仅编译构建（每日北京时间 02:00 自动构建 + 按需手动启动，不做运行验证）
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
3. **LFS 裁剪节省 205 MB**：
   因为 macOS 上 `ReflectionPreprocessor` 优先链接本机 Xcode 自带的 `libclang.dylib`（`xcrun --find clang`），正常情况下完全不需要拉取 205 MB 的 `dependencies/llvm/prebuilt/OSX/libclang.dylib`，整个 macOS CI 的 LFS 冷拉量仅 **~93 MB**！
4. **触发策略与职责边界**：
   GitHub 托管 `macos-15` 为 Apple Silicon (`arm64`) 机器，计费是 Linux 的 10 倍。按项目统一约定，**不启用 `push` / `pull_request` 自动触发，且仅做编译构建、不做运行验证**：
   - **每日凌晨 02:00 `schedule`（`0 18 * * *`）**：近 24 小时有非文档代码提交时才自动构建，跑 **Universal (`x86_64;arm64`)** + `Debug` / `Release`；
   - **手动 `workflow_dispatch`**：需要随时构建时手动触发，可自由选择 `arm64`（单切片最快，约 10~15 分钟）、`x86_64` 或 `x86_64;arm64`，以及 `Debug` / `Release`。

---

## 2. 参考 Workflow 草案（`.github/workflows/ci-macos.yml`）

```yaml
name: CI - macOS

# 仅每日凌晨 02:00 自动构建 + 按需手动启动，不在每次提交/PR 时触发；仅编译构建，不做运行验证
on:
  schedule:
    - cron: '0 18 * * *' # 北京时间凌晨 02:00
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
  plan:
    runs-on: ubuntu-latest
    outputs:
      should_build: ${{ steps.check.outputs.should_build }}
      matrix: ${{ steps.check.outputs.matrix }}
    steps:
      - name: Checkout (for 24h commit check)
        if: github.event_name == 'schedule'
        uses: actions/checkout@v4
        with:
          lfs: false
          fetch-depth: 50
      - name: Decide whether to build & generate matrix
        id: check
        run: |
          if [ "${{ github.event_name }}" = "schedule" ]; then
            CHANGED=$(git log --since="24 hours ago" --name-only --pretty=format: \
              | grep -vE '^($|doc/|\.cursor/|\.vscode/|.*\.md$)' || true)
            if [ -z "${CHANGED}" ]; then
              echo "No code changes in last 24h; skipping nightly macOS build."
              echo "should_build=false" >> "$GITHUB_OUTPUT"
              echo 'matrix={"include":[]}' >> "$GITHUB_OUTPUT"
              exit 0
            fi
            echo "should_build=true" >> "$GITHUB_OUTPUT"
            echo 'matrix={"include":[{"name":"universal-Debug","arch":"x86_64;arm64","build_type":"Debug"},{"name":"universal-Release","arch":"x86_64;arm64","build_type":"Release"}]}' >> "$GITHUB_OUTPUT"
          else
            echo "should_build=true" >> "$GITHUB_OUTPUT"
            ARCH="${{ inputs.arch }}"
            BT="${{ inputs.build_type }}"
            echo "matrix={\"include\":[{\"name\":\"manual-${BT}\",\"arch\":\"${ARCH}\",\"build_type\":\"${BT}\"}]}" >> "$GITHUB_OUTPUT"
          fi

  build:
    needs: plan
    if: needs.plan.outputs.should_build == 'true'
    runs-on: macos-15
    timeout-minutes: 50
    strategy:
      fail-fast: false
      matrix: ${{ fromJson(needs.plan.outputs.matrix) }}

    env:
      BUILD_DIR: source/xcode-osx
      ENGINE_ARCH: ${{ matrix.arch }}
      BUILD_TYPE: ${{ matrix.build_type }}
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

## 3. 前置修复项与验收清单

### 3.1 需顺带修复的 macOS Release 小问题
- `source/Editor/TinyEditor/CMakeLists.txt:224-247` 与 `source/Editor/TinyLauncher/CMakeLists.txt:195-218`：将 `POST_BUILD` 里硬编码的 `${CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG}` / `${CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG}` 改为按当前构建配置（`$<TARGET_FILE_DIR:...>` / `$<CONFIG>`）解析，否则 `universal-Release` 会在 `TinyEditor` 的 `POST_BUILD` 报错。

### 3.2 验收清单
- [ ] `macos-15` 上 `arm64` Debug 全量编过（含 `MetalRenderer`、`T3DRmlUi`、`TinyEditor`、`TinyLauncher`、Tools、全部 Samples）。
- [ ] `x86_64;arm64` Universal Debug 与 Release 均编译通过。
- [ ] 若某台 Runner 上未找到 Xcode `libclang.dylib`（极罕见），明确报错或按需回退拉取仓库 `libclang.dylib`。
