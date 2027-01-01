# CI-04：iOS CI 现状阻断分析与分阶段纯构建接入方案

> **所属总纲**：[CI-00-GitHub-CI-Audit-And-Roadmap-todo.md](./CI-00-GitHub-CI-Audit-And-Roadmap-todo.md)
> **目标平台**：iOS（Simulator `arm64` / `x86_64` & Device `arm64`）
> **覆盖后端**：Metal（计划）、Null
> **CI 范围**：仅编译构建（每日北京时间 04:00 自动构建 + 按需手动启动，不做运行验证）
> **关联设计文档**：[doc/todo/Metal/16-iOS-Metal-Adaptation.md](../Metal/16-iOS-Metal-Adaptation.md)
> **就绪度**：🔴 **阻塞**（存在 6 项硬阻断，当前无法直接跑通构建，需先完成 Stage 0 前置工程治理）

---

## 1. 当前 iOS 构建链路硬阻断审计

对当前代码与 `dependencies/` 实测排查后，确认 iOS 存在以下 **6 项硬阻断**，在解决前任何 iOS CI 都会在 Configure 或 Link 阶段失败：

| 编号 | 阻断项 | 实测现状与位置 | 影响 |
|---|---|---|---|
| **I-01** | **SDL2 iOS 预编译库缺失** | `source/CMakeLists.txt:100` 指向 `dependencies/sdl2/prebuilt/iOS`，但 `dependencies/sdl2/prebuilt/` 下仅有 `android`、`osx`、`windows`，**根本没有 `iOS` 目录**。 | 头文件/静态库链接失败 |
| **I-02** | **FreeImage iOS 预编译库过时且不支持 Apple Silicon Simulator** | `dependencies/freeimage/prebuilt/iOS/` 仅保留 2022 年的 5 个 `.a`（`armv7`/`armv7s`/`i386`/`x86_64`/`arm64`），`generate-xcode-ios.sh` 试图用 `lipo` 合并全部架构。现代 Xcode（15+/16+）已移除 `armv7`/`i386`，且 **Device `arm64` 与 Apple Silicon Simulator `arm64` 同架构名不同平台标记，不能用 `lipo` 合并到同一个 `.a`**，必须拆成 `.xcframework` 或分目录存放。 | 在 `macos-14`/`macos-15` (Apple Silicon) 上无法构建 iOS Simulator `arm64` |
| **I-03** | **Toolchain 严重过时** | `source/CMake/Toolchains/iOS.cmake` 基于 CMake 2.8.4：默认架构写死 `armv7` / `i386`（第 147-149 行）、强制 `CMAKE_OSX_DEPLOYMENT_TARGET ""`（第 39 行）、硬编码旧路径 `/Applications/Xcode.app/...` 与过时签名 `iPhone Developer`（第 210 行）、且用 `CMAKE_SYSTEM_NAME Darwin` 而非现代 CMake 原生 `CMAKE_SYSTEM_NAME iOS`。 | 现代 CMake 3.20+/4.x 与新版 Xcode 下行为异常、无法适配无签名 CI |
| **I-04** | **iOS 反射交叉编译 (`TINY3D_HOST_RPP`) 未接通** | iOS 交叉编译时 `TINY3D_BUILD_TOOLS=OFF`，不会编译 `ReflectionPreprocessor`；但 `source/CMakeLists.txt:555-614` 启用了原生反射（`TINY3D_REFLECT_CMAKE_NATIVE=ON`），要求通过 `-DTINY3D_HOST_RPP=/path/to/rpp` 提供 macOS 宿主机 `rpp`。此外 `Tiny3DDetectSystemIncludes.cmake:237-255` 在 `APPLE` 分支未区分 iOS 与 macOS 的 target triple（未给 `libclang` 传 `-miphoneos-version-min` / `-mios-simulator-version-min` 或 `--target`）。 | Configure 报错找不到 `rpp`，或生成错误的 macOS 条件编译反射代码 |
| **I-05** | **渲染后端与平台层未就绪** | `source/Plugins/Renderer/CMakeLists.txt:43-46` 中 iOS 的 `GLES2`/`GLES3`/`METAL` 全部被注释（仅剩 `NullRenderer`）；`Metal/Runtime/CMakeLists.txt` 当前对 `APPLE` 统一链 Cocoa；`source/CMakeLists.txt:103` 仍残留 `-std=c++11`；`source/CMakeLists.txt:162-167` 对 iOS 依然默认 `TINY3D_BUILD_SHARED_LIBS=TRUE`（虽注释称 iOS 仅支持静态库）。 | Metal 无法在 iOS 编译链接 |
| **I-06** | **Sample 工程不可全量开启** | `source/Samples/16-SkyboxApp/CMakeLists.txt:166` 对 iOS 直接 `message(FATAL_ERROR "SkyboxApp is not supported on iOS yet")`；`34~37` 号新 Sample 无 iOS 适配；旧 Sample 硬编码 `XCODE_ATTRIBUTE_SDKROOT "iphoneos"`、`IPHONEOS_DEPLOYMENT_TARGET "9.0"`、`CODE_SIGN_IDENTITY "iPhone Developer"`，导致切换 Simulator 也会被强制覆写成 `iphoneos`。 | 只要开 `TINY3D_BUILD_SAMPLES=ON`，Configure 即直接失败 |

---

## 2. 分阶段解封与 CI 接入路径

iOS 不应强行一步到位，建议按 **Stage 0 → Stage 1 → Stage 2 → Stage 3** 渐进接入，每个 Stage 均可独立验收。

### Stage 0：前置依赖与工具链现代化（必须先于 CI 启用）

1. **补齐并规范 iOS 预编译依赖（支持 XCFramework 或分 SDK 目录）**：
   - **SDL2**：编译并提供 `dependencies/sdl2/prebuilt/iOS/`（拆 `iphoneos/arm64` 与 `iphonesimulator/{arm64,x86_64}`，或直接放 `SDL2.xcframework`），同步更新 `FindSDL2.cmake`。
   - **FreeImage**：拆分为 `dependencies/freeimage/prebuilt/iOS/iphoneos/libfreeimage.a`（`arm64`）与 `iphonesimulator/libfreeimage.a`（`arm64 + x86_64`），移除废弃的 `armv7`/`armv7s`/`i386` 切片与 `generate-xcode-*.sh` 里的 `lipo` 拼接。
2. **迁移至现代 CMake 原生 iOS 交叉编译（淘汰或重写 `iOS.cmake`）**：
   - CMake 3.14+ 已原生支持 iOS：
     - 模拟器：`-G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0`
     - 真机：`-G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0`
   - 清理 `source/CMakeLists.txt:103` 中残留的 `-std=c++11`（保留统一 C++17）；明确 iOS 下动态库/Framework 与静态库策略（iOS 8+ 支持嵌入 `.framework` / `.dylib`，但需统一签名与 `@rpath`，若走静态库则修复 `TINY3D_BUILD_SHARED_LIBS` 默认值与插件静态注册机制）。
3. **打通 iOS 的 Host `rpp` 与 `libclang` 反射探测**：
   - 在 `source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake` 的 `APPLE` 分支中区分 `IOS` 与 macOS：
     - 传入正确的 `-isysroot`（`iphonesimulator` 或 `iphoneos` SDK 路径）；
     - 显式传入对应的 `--target`（例如真机 `arm64-apple-ios15.0`，模拟器 `arm64-apple-ios15.0-simulator` 或 `x86_64-apple-ios15.0-simulator`），确保 `libclang` 正确定义 `TARGET_OS_IPHONE` / `TARGET_OS_SIMULATOR` 宏。
   - 在 CI 中采用**两步构建**：先在本机 macOS Runner 上用 `-DTINY3D_BUILD_RTTR_TOOL=ON` 编出宿主机 `rpp`（约 1~2 分钟），再通过 `-DTINY3D_HOST_RPP=...` 传给 iOS CMake configure。

### Stage 1：iOS 核心库 + Null/Metal 插件 CI（Simulator 无签名，首个可落地里程碑）

- **目标**：验证 `TINY3D_BUILD_SAMPLES=OFF`、`TINY3D_BUILD_TOOLS=OFF`、`TINY3D_BUILD_EDITOR=OFF`、`TINY3D_BUILD_RMLUI=OFF`（后续再开 `ON`）下，全部核心引擎库（`T3DPlatform`、`T3DSystem`、`T3DLog`、`T3DUtils`、`T3DMath`、`T3DFramework`、`T3DCore`）与插件（`NullRenderer`、`FileSystemArchive`、`FreeImageCodec`，待 `16-iOS-Metal-Adaptation.md` 落地后加入 `MetalRenderer`）能在 **iOS Simulator (`arm64`)** 上干净编过。
- **签名**：Simulator 构建完全不需要 Apple Developer 证书（`CODE_SIGNING_ALLOWED=NO`）。
- **成本**：与 macOS 共用 `macos-15` Runner，无额外硬件依赖。

### Stage 2：iOS 代表性 Sample Simulator CI（对接 `16-iOS-Metal-Adaptation.md`）

在完成 [doc/todo/Metal/16-iOS-Metal-Adaptation.md](../Metal/16-iOS-Metal-Adaptation.md) 中针对 `01-HelloApp`、`05-GeometryApp`、`06-TextureApp` 的 CMake 与 Metal 适配后：
- 清理上述 Sample 中硬编码的 `XCODE_ATTRIBUTE_SDKROOT "iphoneos"`、`IPHONEOS_DEPLOYMENT_TARGET "9.0"` 与 `CODE_SIGN_IDENTITY "iPhone Developer"`，使其遵循顶层传入的 SDK / Deployment Target；
- 在 `source/Samples/CMakeLists.txt` 中为 iOS 维护受支持的 Sample 白名单（或修复 `16-SkyboxApp` 在 iOS 下跳过而非 `FATAL_ERROR`）；
- CI 中仅编译这 3 个 Sample 的 `.app`，不启动模拟器运行验证。

### Stage 3：iOS 真机（`iphoneos` / `arm64`）CI

- **无签名编译验证（推荐默认）**：使用 `-sdk iphoneos CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY=""`，无需在 GitHub Secrets 中托管 Apple 证书即可验证真机 SDK 编译与链接（捕获 Simulator 与真机 API 差异，例如 Metal GPU Family / 废弃符号差异）。
- **签名 `.ipa` 归档（仅发布 Tag / 手动触发）**：若未来需要分发真机测试包，通过 GitHub Secrets 注入 Base64 编码的 `.p12` 证书与 `.mobileprovision` 描述文件，借助临时 Keychain 完成 `xcodebuild archive` + `-exportArchive`。

---

## 3. 参考 Workflow 草案（`.github/workflows/ci-ios.yml`，Stage 1~3 就绪后启用）

```yaml
name: CI - iOS

# 仅每日凌晨 04:00 自动构建 + 按需手动启动，不在每次提交/PR 时触发；仅编译构建，不做运行验证
# Stage 0 未完成前建议先注释掉 schedule，仅留 workflow_dispatch，解封后再打开 schedule
on:
  schedule:
    - cron: '0 20 * * *' # 北京时间凌晨 04:00（Stage 1 就绪后启用）
  workflow_dispatch:
    inputs:
      sdk:
        description: 'iOS SDK target'
        required: false
        default: 'iphonesimulator'
        type: choice
        options: ['iphonesimulator', 'iphoneos']
      build_type:
        description: 'Build configuration'
        required: false
        default: 'Debug'
        type: choice
        options: ['Debug', 'Release']
      build_samples:
        description: 'Build iOS samples (requires Stage 2)'
        required: false
        default: false
        type: boolean

concurrency:
  group: ci-ios-${{ github.ref }}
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
              echo "No code changes in last 24h; skipping nightly iOS build."
              echo "should_build=false" >> "$GITHUB_OUTPUT"
              echo 'matrix={"include":[]}' >> "$GITHUB_OUTPUT"
              exit 0
            fi
            echo "should_build=true" >> "$GITHUB_OUTPUT"
            echo 'matrix={"include":[{"name":"simulator-arm64","sdk":"iphonesimulator","arch":"arm64","build_type":"Debug"},{"name":"device-arm64-unsigned","sdk":"iphoneos","arch":"arm64","build_type":"Debug"}]}' >> "$GITHUB_OUTPUT"
          else
            echo "should_build=true" >> "$GITHUB_OUTPUT"
            SDK="${{ inputs.sdk }}"
            BT="${{ inputs.build_type }}"
            echo "matrix={\"include\":[{\"name\":\"manual-${SDK}\",\"sdk\":\"${SDK}\",\"arch\":\"arm64\",\"build_type\":\"${BT}\"}]}" >> "$GITHUB_OUTPUT"
          fi

  build-ios:
    needs: plan
    if: needs.plan.outputs.should_build == 'true'
    runs-on: macos-15
    timeout-minutes: 50
    strategy:
      fail-fast: false
      matrix: ${{ fromJson(needs.plan.outputs.matrix) }}

    env:
      HOST_RPP_BUILD_DIR: source/build-rpp-host-osx
      IOS_BUILD_DIR: source/xcode-ios-${{ matrix.name }}
      IOS_DEPLOYMENT_TARGET: '15.0'
      BUILD_TYPE: ${{ matrix.build_type }}
      BUILD_SAMPLES: ${{ github.event_name == 'workflow_dispatch' && inputs.build_samples && 'ON' || 'OFF' }}

    steps:
      - name: Checkout (without LFS)
        uses: actions/checkout@v4
        with:
          lfs: false

      # iOS 宿主机编 rpp 优先链接 Xcode 自带 libclang，无需拉取 205 MB OSX libclang.dylib；
      # 待 SDL2 / FreeImage iOS 预编译加入 LFS 后，在此按需添加对应 --include。
      - name: Print Xcode & iOS SDKs
        run: |
          xcodebuild -version
          xcodebuild -showsdks
          cmake --version

      - name: Build Host ReflectionPreprocessor (macOS rpp)
        run: |
          cmake -S source -B "${HOST_RPP_BUILD_DIR}" \
            -G Xcode \
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
            -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
            -DTINY3D_BUILD_RTTR_TOOL=ON \
            -DTINY3D_BUILD_SAMPLES=OFF \
            -DTINY3D_BUILD_EDITOR=OFF \
            -DTINY3D_COPY_RESOURCE=OFF
          cmake --build "${HOST_RPP_BUILD_DIR}" \
            --config Release \
            --target ReflectionPreprocessor \
            -- \
            CODE_SIGNING_ALLOWED=NO \
            CODE_SIGNING_REQUIRED=NO \
            CODE_SIGN_IDENTITY=""
          RPP_BIN="${PWD}/source/bin/OSX/Release/rpp.app/Contents/MacOS/rpp"
          test -x "${RPP_BIN}"
          echo "HOST_RPP=${RPP_BIN}" >> "$GITHUB_ENV"

      - name: Configure iOS (${{ matrix.sdk }} / ${{ matrix.arch }})
        run: |
          cmake -S source -B "${IOS_BUILD_DIR}" \
            -G Xcode \
            -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
            -DCMAKE_SYSTEM_NAME=iOS \
            -DCMAKE_OSX_SYSROOT="${{ matrix.sdk }}" \
            -DCMAKE_OSX_ARCHITECTURES="${{ matrix.arch }}" \
            -DCMAKE_OSX_DEPLOYMENT_TARGET="${IOS_DEPLOYMENT_TARGET}" \
            -DIOS=ON \
            -DTINY3D_HOST_RPP="${HOST_RPP}" \
            -DTINY3D_BUILD_RTTR_TOOL=OFF \
            -DTINY3D_BUILD_TOOLS=OFF \
            -DTINY3D_BUILD_EDITOR=OFF \
            -DTINY3D_BUILD_SAMPLES="${BUILD_SAMPLES}" \
            -DTINY3D_BUILD_RENDERSYSTEM_METAL=ON \
            -DTINY3D_COPY_RESOURCE=OFF

      - name: Build iOS (${{ matrix.sdk }} / ${{ matrix.arch }})
        run: |
          cmake --build "${IOS_BUILD_DIR}" \
            --config "${BUILD_TYPE}" \
            -- \
            -sdk "${{ matrix.sdk }}" \
            -jobs "$(sysctl -n hw.ncpu)" \
            CODE_SIGNING_ALLOWED=NO \
            CODE_SIGNING_REQUIRED=NO \
            CODE_SIGN_IDENTITY=""
```

---

## 4. 实施前置勾选清单

### Stage 0（解封阻断）
- [ ] **I-01**：补充 `dependencies/sdl2/prebuilt/iOS/`（区分 `iphoneos` / `iphonesimulator` 或使用 XCFramework）并更新 `FindSDL2.cmake`。
- [ ] **I-02**：重建 `dependencies/freeimage/prebuilt/iOS/`，分离 `iphoneos` (`arm64`) 与 `iphonesimulator` (`arm64 + x86_64`)，移除 `armv7`/`i386`。
- [ ] **I-03**：迁移到现代 CMake `-DCMAKE_SYSTEM_NAME=iOS`（或重写 `source/CMake/Toolchains/iOS.cmake`），清理 `source/CMakeLists.txt:103` 的 `-std=c++11`。
- [ ] **I-04**：在 `Tiny3DDetectSystemIncludes.cmake` 中为 iOS 补齐 `iphonesimulator`/`iphoneos` target triple，验证宿主机 `rpp` 交叉生成 iOS 反射代码。
- [ ] **I-05**：完成 [16-iOS-Metal-Adaptation.md](../Metal/16-iOS-Metal-Adaptation.md) 中 `MetalRenderer` 的 UIKit / iOS 链接拆分。

### Stage 1 ~ 3（CI 上线）
- [ ] **Stage 1**：`ci-ios.yml` 在 `iphonesimulator` (`arm64`) 下无签名编过核心库 + `MetalRenderer` + 基础插件。
- [ ] **Stage 2**：清理 `01-HelloApp`、`05-GeometryApp`、`06-TextureApp` 的旧 iOS CMake 属性并在 CI 开启白名单 Sample 构建。
- [ ] **Stage 3**：开启 `iphoneos` (`arm64`) 无签名真机编译验证；按需配置发布签名流水线。
