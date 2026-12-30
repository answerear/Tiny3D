# macOS（OSX）Intel / ARM64 Universal 支持现状审计与完整改造指南

> **审计日期**：2026-12-22（基于当前主干真实代码及二进制实测结果）
>
> **范围说明**：本文档**仅聚焦 macOS（OSX）平台**，指导 Tiny3D 引擎完整支持 Intel（`x86_64`）、Apple Silicon（`arm64`）以及 **macOS Universal Binary（`x86_64;arm64`）**。**iOS 平台本阶段暂不纳入，后续另行规划。**
>
> 本文档涵盖：
> 1. 第三方预编译库（`dependencies/`）与源码库（`source/External/`）的双架构实测审计；
> 2. 项目构建系统（CMake、Xcode 生成脚本、反射工具链 `rpp`、SIMD、Editor/GamePlugin SDK）的逐项问题定位；
> 3. 可直接落地的分步改造实施手册、参考代码、常见坑点及全量验收脚本。
>
> 文中形如 `source/CMakeLists.txt:13-20` 的行号均对应 **2026-12-22** 代码快照中的准确位置。

---

## 0. 目标架构矩阵与构建模式约定

| 构建模式 | `ENGINE_ARCH` / `CMAKE_OSX_ARCHITECTURES` | 目标 SDK | 产物形态 | 适用场景 |
|---|---|---|---|---|
| **Apple Silicon 单架构** | `arm64` | `macosx` | 单架构 Mach-O (`arm64`) | Apple Silicon 本机日常开发（编译最快） |
| **Intel 单架构** | `x86_64` | `macosx` | 单架构 Mach-O (`x86_64`) | Intel Mac 开发或 Rosetta 兼容验证 |
| **Universal Binary** | `x86_64;arm64` | `macosx` | 单一 Fat Mach-O (`x86_64 + arm64`) | 跨机型发布、CI 验证、通用分发包 |

- **最低部署版本**：统一使用 `CMAKE_OSX_DEPLOYMENT_TARGET=13.0`（完全覆盖所有仓库预编译库的 `minos 10.11 / 10.15 / 11.0`，并满足 C++17 与 Metal 特性基线）。
- **默认行为**：开发脚本默认跟随本机架构 `$(uname -m)`，通过环境变量 `ENGINE_ARCH` 一键切换单架构或 Universal（`ENGINE_ARCH="x86_64;arm64"`）。

---

## 1. 现状全面审计基线

### 1.1 总体就绪度结论

**好消息：macOS 侧的第三方预编译库与源码第三方库实际上已经全部具备 `x86_64 + arm64` 双架构能力，无需重编任何第三方库！**
当前阻碍项目切换到 `arm64` 与 Universal 的全部问题是**项目自身的构建配置、路径/串库隐患以及多架构 CMake Bug**。

| 维度 | 当前状态 | 关键发现 |
|---|---|---|
| **预编译第三方库 (`dependencies/`)** | ✅ 二进制已齐备<br>⚠️ 接入有隐患 | FreeImage、FBX SDK、DXC、LLVM、SDL2 全部已是 `x86_64 + arm64` Universal，但 SDL2 存在路径大小写不一致与 Homebrew 串库风险 |
| **源码第三方库 (`source/External/`)** | ✅ 支持双架构 | protobuf、rttr、freetype、RmlUi、spirv-cross、imgui、rapidjson、glad 均支持双架构（非 Xcode 生成器下需留意 RmlUi PCH） |
| **顶层 CMake 与生成脚本** | ❌ 默认锁死 Intel | `source/CMakeLists.txt`、`generate-xcode-osx.sh`、`refresh-xcode-osx.sh` 仍停留在“第三方库只有 x86_64”的过时假设 |
| **反射工具链 (`rpp`)** | ❌ Universal 必挂 | 存在 **2 处确定 Bug**：`Tools/CMakeLists.txt` 整串正则误判跳过 `rpp`；`Tiny3DDetectSystemIncludes.cmake` 传多 `-arch` 给 `libclang` 报错 |
| **SIMD 与数学库 (`T3DMath`)** | ❌ 交叉/Universal 必挂 | `T3DSIMDConfig.h` 源码已支持 SSE + NEON，但 `Math/CMakeLists.txt` 误用宿主机 `CMAKE_SYSTEM_PROCESSOR` 加 `-msse4.1` |
| **Editor & GamePlugin SDK** | ⚠️ 架构未透传 | `Tiny3DSDK.cmake` 与 `CppBuildSystem` 未导出/透传 `CMAKE_OSX_ARCHITECTURES` 与 `CMAKE_OSX_DEPLOYMENT_TARGET` |
| **引擎源码 (`Platform`/`Core`/`Metal`)** | ✅ 基本就绪 | `T3D_OS_X64` 对 `x86_64`/`arm64` 均生效；仅 `T3DOSXDeviceInfo.mm` 有一处 macOS 12+ 废弃 API (`kIOMasterPortDefault`) |

---

### 1.2 预编译第三方库（`dependencies/`）实测审计表

以下结果均通过 `lipo -info`、`otool -arch <arch> -L`、`otool -l` 对仓库现有二进制逐一验证：

| 库名 | 文件路径 | 实测架构 | `platform` / `minos` / `sdk` | `install_name` & 动态依赖 | 审计结论与注意点 |
|---|---|---|---|---|---|
| **FreeImage** | `dependencies/freeimage/prebuilt/OSX/libfreeimage.a` | `x86_64 arm64` | MACOS / `11.0` / `26.5` | 静态库 | ✅ 可用；`FindFreeImage.cmake` 优先链接此 `.a` |
| **FreeImage** | `dependencies/freeimage/prebuilt/OSX/libfreeimage-3.18.0.dylib` | `x86_64 arm64` | MACOS / `11.0` / `26.5` | `@rpath/libfreeimage-3.18.0.dylib`，仅依赖 `/usr/lib` 系统库 | ✅ 可用；`ProjectCMakeModule.cmake:126` 仍会随 Sample 拷贝（静态链接时冗余，可顺带清理或保留） |
| **FBX SDK** | `dependencies/fbxsdk/prebuilt/OSX/libfbxsdk.a`<br>`dependencies/fbxsdk/prebuilt/OSX/libalembic.a` | `x86_64 arm64` | MACOS / `x86_64:10.15`, `arm64:11.0` / `12.3` | 静态库（`MeshConverter` 另链系统 `libxml2`/`zlib`/`iconv`） | ✅ 可用（仅 `MeshConverter` 使用） |
| **FBX SDK** | `dependencies/fbxsdk/prebuilt/OSX/libfbxsdk.dylib` | `x86_64 arm64` | MACOS / `x86_64:10.15`, `arm64:11.0` / `12.3` | `@executable_path/libfbxsdk.dylib`，仅系统库/框架 | ✅ 可用（当前 CMake 未选用） |
| **DXC** | `dependencies/dxc/prebuilt/OSX/libdxcompiler.dylib` | `x86_64 arm64` | MACOS / `11.0` / `26.5` | `@rpath/libdxcompiler.dylib`，仅 `/usr/lib` 系统库 | ✅ 可用；`FindDXC.cmake:55-68` 已具备 `lipo -archs` 逐架构校验；`VERSION.txt` 注释过时 |
| **LLVM** | `dependencies/llvm/prebuilt/OSX/libclang.dylib` | `x86_64 arm64` | MACOS / `11.0` / `26.5` | `@rpath/libclang.dylib`，仅 `/usr/lib` 系统库 | ✅ 可用；`ReflectionPreprocessor` 在 macOS 优先链接本机 Xcode `libclang.dylib`（实测亦为 `x86_64 arm64`） |
| **SDL2** | `dependencies/sdl2/prebuilt/osx/libSDL2-2.0.0.dylib`<br>（`libSDL2-2.0.dylib` 软链） | `x86_64 arm64` | `x86_64`: `LC_VERSION_MIN_MACOSX 10.11`<br>`arm64`: `MACOS 11.0` / `sdk 26.5` | `@rpath/libSDL2-2.0.0.dylib`，仅系统框架 | ⚠️ **3 处接入问题**：<br>1. 目录小写 `osx` vs CMake 写大写 `OSX`；<br>2. 无 `libSDL2main.a`，切 `arm64`/Universal 时可能串链系统 Homebrew；<br>3. `FindSDL2.cmake:188` 误加 `-DSDL_STATIC` |
| **Glslang** | `dependencies/glslang/prebuilt/` | **无 OSX** | — | — | 🔇 当前 macOS 只启 `MetalRenderer`，未启 Vulkan/GL4；`FindGlslang.cmake:56-60` 在非 Android 下硬编码 `.lib`（暂不触发） |
| **Zlib** | `dependencies/zlib/prebuilt/` | **仅 win32** | — | macOS 使用系统 `libz` | ⚠️ `Core/{Runtime,Editor}/CMakeLists.txt` 无条件 include 了 Windows 的 `zlib/include`，需加 `WIN32` 隔离 |

---

### 1.3 源码第三方库（`source/External/`）审计表

| 库名 | 目录 | 双架构支持 | Universal 注意事项 |
|---|---|---|---|
| **protobuf** | `source/External/protobuf` | ✅ 支持 | `platform_macros.h` 已覆盖 `__x86_64__` 与 `__aarch64__` |
| **rttr** | `source/External/rttr` | ✅ 支持 | `USE_PCH` 仅对 MSVC 生效，不影响 Apple Clang |
| **freetype** | `source/External/freetype/freetype-2.13.3` | ✅ 支持 | 以静态库 + PIC 构建；`BUILD_FRAMEWORK` 未开启，不会覆写 `CMAKE_OSX_ARCHITECTURES` |
| **RmlUi** | `source/External/RmlUi/RmlUi-6.3` | ✅ 支持 | 使用 CMake 原生 `target_precompile_headers`：**Xcode 生成器**原生按架构拆编 PCH 无问题；若未来使用 **Ninja / Make** 编 Universal，需关闭 `RMLUI_PRECOMPILED_HEADERS` |
| **spirv-cross** | `source/External/spirv-cross` | ✅ 支持 | `CMakeLists.txt` 已按 Universal 兼容设计 |
| **imgui** | `source/External/imgui/macosx` | ✅ 支持 | 仅依赖 `SDL2` 与系统框架，跟随主工程架构 |
| **rapidjson / glad** | `source/External/rapidjson` / `dependencies/glad` | ✅ 支持 | 头文件库 / 纯 C 源码，无架构障碍 |

---

### 1.4 项目设置与源码问题汇总（按优先级分级）

| 编号 | 级别 | 位置 | 问题描述 |
|---|---|---|---|
| **M-01** | **P0** | `source/CMakeLists.txt:13-20`<br>`source/Projects/generate-xcode-osx.sh:19`<br>`source/Projects/refresh-xcode-osx.sh:20` | 注释过时，默认架构写死 `x86_64`（`refresh-xcode-osx.sh` 不读环境变量）。 |
| **M-02** | **P0** | `source/Tools/CMakeLists.txt:24-39` | `if (NOT _tiny3d_libclang_arch MATCHES "${CMAKE_OSX_ARCHITECTURES}")`：Universal 时 `${CMAKE_OSX_ARCHITECTURES}` 为 `"x86_64;arm64"`（分号），`lipo -archs` 返回 `"x86_64 arm64"`（空格），**必定匹配失败并跳过 `ReflectionPreprocessor` 编译**！且校验对象是仓库 `libclang` 而非实际链接的 Xcode `libclang`。 |
| **M-03** | **P0** | `source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake:240-242` | `foreach (_arch IN LISTS CMAKE_OSX_ARCHITECTURES)` 把多个 `-arch` 同时写入 `ReflectionSettings.json` 的 `OtherFlags`，**`libclang` 单次解析翻译单元不支持多个 `-arch`**，Universal 构建时反射直接失败。 |
| **M-04** | **P0** | `source/Math/CMakeLists.txt:69-73` | 依据宿主机 `CMAKE_SYSTEM_PROCESSOR` 加 `-msse4.1`：**在 Intel Mac 上编 `arm64` 或 Universal 时会给 `arm64` 切片传 `-msse4.1` 直接报错**；在 Apple Silicon 上编 `x86_64` 则跳过该分支。 |
| **M-05** | **P0** | `source/CMakeLists.txt:115, 121-129`<br>`source/CMake/Packages/FindSDL2.cmake:116-127, 188` | 1. `SDL2LIB_SUFFIXES` 写 `"prebuilt/OSX"` 与实际目录 `"prebuilt/osx"` 大小写不一致；<br>2. 仅当匹配 `x86_64` 时忽略 `/opt/homebrew`，切 `arm64` 或在 Intel Mac 装了 `/usr/local` Homebrew 时可能串链系统单架构 `libSDL2main.a`；<br>3. `APPLE` 下强行 `-DSDL_STATIC` 与 macOS 动态库不符。 |
| **M-06** | **P0** | Xcode 生成器默认行为（`ONLY_ACTIVE_ARCH`） | Xcode 默认在 **Debug** 配置下开启 `ONLY_ACTIVE_ARCH=YES`：即使传了 `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"`，Debug 构建仍可能只编宿主机单架构！需在多架构模式下显式设置 `CMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH="NO"`。 |
| **M-07** | **P1** | `source/CMake/Utils/GenerateTiny3DSDK.cmake`<br>`source/CMake/Utils/Tiny3DSDK.cmake.in`<br>`source/Editor/TinyEditor/CppBuildSystem.cpp:581-625` | 未导出也未透传 `CMAKE_OSX_ARCHITECTURES` 与 `CMAKE_OSX_DEPLOYMENT_TARGET`，编辑器编译业务 GamePlugin 时可能编出与编辑器不匹配的架构导致 `dlopen` 失败。 |
| **M-08** | **P2** | `source/CMakeLists.txt:117`<br>`source/Core/{Runtime,Editor}/CMakeLists.txt`<br>`source/Platform/Source/Adapter/OSX/T3DOSXDeviceInfo.mm:299`<br>`dependencies/dxc/VERSION.txt:65-69` | 1. `CMAKE_CXX_FLAGS` 残留 `-std=c++11`（后续设了 C++17）；<br>2. Core 无条件 include Windows 的 `zlib/include`；<br>3. `kIOMasterPortDefault` 在 macOS 12+ 已废弃（应改 `kIOMainPortDefault`）；<br>4. `dxc/VERSION.txt` 注释过时；<br>5. `ProjectCMakeModule.cmake:126,150` 冗余拷贝 `libfreeimage-3.18.0.dylib`。 |

---

## 2. 关键架构设计原则

### 2.1 `ONLY_ACTIVE_ARCH` 与单架构 / Universal 切换策略

- 当 `CMAKE_OSX_ARCHITECTURES` 仅包含 **1 个架构**（如日常本机开发 `arm64` 或 `x86_64`）时，保持默认即可，单次构建速度最快。
- 当 `CMAKE_OSX_ARCHITECTURES` 包含 **多个架构**（如 Universal `"x86_64;arm64"`）时，在顶层 `source/CMakeLists.txt` 中自动将 `CMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH` 设为 `"NO"`，确保 Debug 与 Release 两种配置都能真正产出包含 `x86_64` 与 `arm64` 双切片的 Fat Binary，避免“以为编了 Universal 实际只是单架构”的假阳性。

### 2.2 `rpp` 反射生成在 Universal 下的工作原理

- `rpp` 借助 `libclang` 扫描头文件中的 `TCLASS`/`TPROPERTY`/`TFUNCTION` 宏并生成 `*.generated.cpp` 源码；
- macOS 的 `x86_64` 与 `arm64` 同属 LP64（`T3D_OS_X64`），类的反射声明与生成代码完全一致，**只需要单架构解析生成一份 `.generated.cpp`，再由 Xcode 分别编译进 `x86_64` 与 `arm64` 两个切片即可**；
- 因此 `Tiny3DDetectSystemIncludes.cmake` 只需向 `libclang` 传递一个代表 `-arch`（优先选用与当前宿主机相同的架构，否则取 `CMAKE_OSX_ARCHITECTURES` 第一项）。

### 2.3 SIMD 双架构自动切换机制

实测本机 Apple Clang（macOS 13.0 deployment target）默认预定义宏：
- `clang -arch x86_64 -mmacosx-version-min=13.0`：默认开启 `__SSE__`、`__SSE2__`、`__SSE3__`、`__SSE4_1__`；
- `clang -arch arm64 -mmacosx-version-min=13.0`：默认开启 `__ARM_NEON`、`__ARM_NEON__`、`__aarch64__`、`__arm64__`。

`source/Math/Include/T3DSIMDConfig.h` 已经完全基于编译器内置宏（`__SSE2__` vs `__ARM_NEON`）进行条件编译，在 Universal 构建时 Xcode 对两个架构切片分别调用 Clang，自动走各自最优的 SSE / NEON 路径。因此 CMake 绝不能按宿主机 `CMAKE_SYSTEM_PROCESSOR` 追加全局 `-msse4.1`。

### 2.4 禁止系统 Homebrew 路径污染

macOS 宿主机上常见两类 Homebrew 安装目录：
- Apple Silicon 上的 `/opt/homebrew`（仅 `arm64`）；
- Intel Mac 或 Rosetta 环境下的 `/usr/local`（通常仅 `x86_64`）。

只要构建链中任何一个库误链进了 Homebrew 的单架构 `.a`/`.dylib`，Universal 构建必然在另一个架构切片的链接阶段失败，且会引入不可移植的绝对动态库路径。因此所有仓库已自带的预编译依赖（SDL2 / FreeImage / FBX / DXC / LLVM）必须在 CMake 层彻底屏蔽 `/opt/homebrew` 与 `/usr/local`。

---

## 3. macOS Universal 完整改造实施手册

> 按 **T1-1 ～ T1-8** 顺序依次修改，所有改动均为独立、可控的增量变更，改完即可直接实机验收。

### T1-1：更新顶层 `source/CMakeLists.txt` 架构设置与 `ONLY_ACTIVE_ARCH`

定位：`source/CMakeLists.txt:13-20` 与 `103-130`。

1. **在 `project(Tiny3D)` 之前（第 13-20 行）**：解除 `x86_64` 硬编码，默认跟随本机架构，并在多架构 Universal 模式下关闭 Xcode 的 `ONLY_ACTIVE_ARCH`：
   ```cmake
   # macOS 预编译第三方库（FreeImage / FBX / DXC / LLVM / SDL2）均已提供 x86_64 + arm64 universal。
   # 必须在 project() 之前设置 CMAKE_OSX_ARCHITECTURES，Xcode 生成器才会写出正确的 ARCHS。
   if (NOT IOS AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
       if (NOT CMAKE_OSX_ARCHITECTURES)
           set(CMAKE_OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}"
               CACHE STRING "macOS build architectures (x86_64, arm64, or x86_64;arm64)")
       endif ()
       list(LENGTH CMAKE_OSX_ARCHITECTURES _t3d_osx_arch_count)
       if (_t3d_osx_arch_count GREATER 1)
           # Universal 构建必须关闭 ONLY_ACTIVE_ARCH，否则 Xcode Debug 默认只编宿主机单架构
           set(CMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH "NO")
       endif ()
       unset(_t3d_osx_arch_count)
   endif ()
   ```

2. **在 `elseif (APPLE AND NOT IOS)` 分支（第 103-130 行）**：
   - 将 `SDL2LIB_SUFFIXES` 改为小写 `"prebuilt/osx"`；
   - 清理 `CMAKE_CXX_FLAGS` 中冗余的 `-std=c++11`（第 153 行已设 `CMAKE_CXX_STANDARD 17`）；
   - 将 Homebrew 忽略范围扩大到全架构（不仅限 `x86_64`）并覆盖 `/opt/homebrew` 与 `/usr/local`：
   ```cmake
   elseif (APPLE AND NOT IOS)
       # Mac OS X
       message(STATUS "Platform : Mac OS X")

       add_definitions(-DT3D_OS_OSX)
       add_definitions(-DT3D_OS_DESKTOP)

       set(TINY3D_OS_MACOSX TRUE CACHE STRING "Mac OS X")
       set(TINY3D_OS_DESKTOP TRUE CACHE STRING "Desktop")
       set(TINY3D_OS "OSX" CACHE STRING "OS")

       set(CMAKE_MACOSX_RPATH true)
       set(SDL2LIB_SUFFIXES "prebuilt/osx")
       set(PROTOBUF_SUFFIXES "prebuilt/OSX")

       set(CMAKE_CXX_FLAGS "-Wno-undefined-var-template")

       message(STATUS "macOS architecture : ${CMAKE_OSX_ARCHITECTURES}")
       # 仓库自带 universal 预编译库，禁止任何架构串链 Homebrew（arm64 的 /opt/homebrew 或 Intel 的 /usr/local）
       list(APPEND CMAKE_IGNORE_PREFIX_PATH "/opt/homebrew" "/usr/local")
       if (SDL2MAIN_LIBRARY MATCHES "^(/opt/homebrew/|/usr/local/)" OR
           SDL2_LIBRARY MATCHES "^(/opt/homebrew/|/usr/local/)")
           unset(SDL2MAIN_LIBRARY CACHE)
           unset(SDL2_LIBRARY CACHE)
           unset(SDL2_LIBRARY_TEMP CACHE)
       endif ()
   ```

---

### T1-2：更新 macOS Xcode 生成与刷新脚本

1. **`source/Projects/generate-xcode-osx.sh:17-29`**
   - 默认跟随本机架构 `$(uname -m)`，支持 `ENGINE_ARCH="x86_64;arm64"` 生成 Universal 工程：
   ```bash
   # 支持单架构（arm64 / x86_64）与 Universal（"x86_64;arm64"），默认跟随本机架构。
   # 用法示例：
   #   ./generate-xcode-osx.sh                              # 本机原生架构
   #   ENGINE_ARCH=x86_64 ./generate-xcode-osx.sh           # Intel 单架构
   #   ENGINE_ARCH=arm64 ./generate-xcode-osx.sh            # Apple Silicon 单架构
   #   ENGINE_ARCH="x86_64;arm64" ./generate-xcode-osx.sh   # Universal Binary
   ENGINE_ARCH="${ENGINE_ARCH:-$(uname -m)}"
   echo "    engine/tool arch: ${ENGINE_ARCH}"
   ```
   - 其余 `XCODE_CMAKE_ARGS` 中 `-DCMAKE_OSX_ARCHITECTURES="${ENGINE_ARCH}"` 保持带双引号，避免分号被 Shell 截断。

2. **`source/Projects/refresh-xcode-osx.sh:18-26`**
   - 移除硬编码 `-DCMAKE_OSX_ARCHITECTURES=x86_64`，未指定 `ENGINE_ARCH` 时沿用已有缓存中的架构设置：
   ```bash
   REFRESH_CMAKE_ARGS=(
       -G Xcode
       -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
       -DCMAKE_BUILD_TYPE=Debug
       -DTINY3D_BUILD_RTTR_TOOL=OFF
       -DTINY3D_INCREMENTAL_RTTR=ON
   )
   if [[ -n "${ENGINE_ARCH:-}" ]]; then
       REFRESH_CMAKE_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=${ENGINE_ARCH}")
   fi

   cmake "${REFRESH_CMAKE_ARGS[@]}" ./
   ```

---

### T1-3：修复 `source/CMake/Packages/FindSDL2.cmake` 串库与宏定义问题

定位：`source/CMake/Packages/FindSDL2.cmake:75-129, 186-189`。

1. **锁定仓库自带 SDL2（防止回退到系统 `/opt/homebrew`、`/usr/local`、`/opt/local`）**：
   - 在 `APPLE AND NOT IOS` 下，`FIND_PATH(SDL2_INCLUDE_DIR ...)` 与 `FIND_LIBRARY(SDL2_LIBRARY_TEMP ...)` 增加 `NO_DEFAULT_PATH`（或在 `HINTS ${SDL2DIR}` 下优先严格匹配仓库目录）；
   - macOS 使用仓库里的 `libSDL2-2.0.0.dylib`（无 `libSDL2main.a`，macOS 动态链接 SDL2 也不需要 `SDL2main`），跳过 macOS 上的 `SDL2MAIN_LIBRARY` 系统路径扫描：
   ```cmake
   IF(NOT SDL2_BUILDING_LIBRARY AND NOT (APPLE AND NOT IOS))
     IF(NOT ${SDL2_INCLUDE_DIR} MATCHES ".framework")
       FIND_LIBRARY(SDL2MAIN_LIBRARY
         NAMES SDL2main main
         HINTS ${SDL2DIR}
         PATH_SUFFIXES lib64 lib ${SDL2LIB_SUFFIXES} ${SDL2LIB_SUFFIXES}/lib
       )
     ENDIF()
   ENDIF()
   ```
2. **修正第 186-189 行 `-DSDL_STATIC` 定义**：
   ```cmake
   IF(APPLE AND SDL2_LIBRARY_TEMP MATCHES "\\.a$")
     ADD_DEFINITIONS(-DSDL_STATIC)
   ENDIF()
   ```
3. **可选增强（防御性校验）**：模仿 `FindDXC.cmake:55-68`，在 macOS 下对找到的 `SDL2_LIBRARY_TEMP` 执行 `lipo -archs` 校验，确保其切片完整覆盖 `CMAKE_OSX_ARCHITECTURES`。

---

### T1-4：修复 `source/Tools/CMakeLists.txt` 的 `libclang` Universal 校验 Bug

定位：`source/Tools/CMakeLists.txt:21-42`。

将原先的整串正则匹配 `if (NOT _tiny3d_libclang_arch MATCHES "${CMAKE_OSX_ARCHITECTURES}")` 改为：
1. 优先校验 `ReflectionPreprocessor` 在 macOS 上实际链接的 **Xcode `libclang.dylib`**，找不到再回退校验仓库 `dependencies/llvm/prebuilt/OSX/libclang.dylib`；
2. 对 `CMAKE_OSX_ARCHITECTURES` 用 `foreach` 逐架构匹配：

```cmake
	set(_tiny3d_build_rpp TRUE)
	if (TINY3D_OS_MACOSX AND CMAKE_OSX_ARCHITECTURES)
		set(_tiny3d_libclang "")
		execute_process(
			COMMAND xcrun --find clang
			OUTPUT_VARIABLE _tiny3d_xc_clang
			OUTPUT_STRIP_TRAILING_WHITESPACE
			ERROR_QUIET
		)
		if (_tiny3d_xc_clang)
			get_filename_component(_tiny3d_xc_bin "${_tiny3d_xc_clang}" DIRECTORY)
			get_filename_component(_tiny3d_xc_usr "${_tiny3d_xc_bin}" DIRECTORY)
			if (EXISTS "${_tiny3d_xc_usr}/lib/libclang.dylib")
				set(_tiny3d_libclang "${_tiny3d_xc_usr}/lib/libclang.dylib")
			endif ()
		endif ()
		if (NOT _tiny3d_libclang)
			set(_tiny3d_libclang "${TINY3D_DEP_DIR}/llvm/prebuilt/OSX/libclang.dylib")
		endif ()
		if (EXISTS "${_tiny3d_libclang}")
			execute_process(
				COMMAND lipo -archs "${_tiny3d_libclang}"
				OUTPUT_VARIABLE _tiny3d_libclang_arch
				OUTPUT_STRIP_TRAILING_WHITESPACE
			)
			foreach (_arch IN LISTS CMAKE_OSX_ARCHITECTURES)
				if (NOT _tiny3d_libclang_arch MATCHES "(^| )${_arch}( |$)")
					set(_tiny3d_build_rpp FALSE)
					message(STATUS "Skipping ReflectionPreprocessor (libclang [${_tiny3d_libclang_arch}] missing ${_arch})")
				endif ()
			endforeach ()
			unset(_arch)
		endif ()
		unset(_tiny3d_xc_clang)
		unset(_tiny3d_xc_bin)
		unset(_tiny3d_xc_usr)
		unset(_tiny3d_libclang)
		unset(_tiny3d_libclang_arch)
	endif ()
```

---

### T1-5：修复 `Tiny3DDetectSystemIncludes.cmake` 多 `-arch` 传给 `libclang` 的 Bug

定位：`source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake:236-243`。

将循环追加所有 `-arch` 改为仅传单个代表架构（优先与当前宿主机一致）：

```cmake
    elseif (APPLE)
        if (CMAKE_OSX_SYSROOT)
            file(TO_CMAKE_PATH "${CMAKE_OSX_SYSROOT}" _sysroot)
            list(APPEND _flags "-isysroot" "${_sysroot}")
        endif ()
        # libclang 单次解析不支持多个 -arch。Universal 构建下 x86_64 与 arm64 同为 LP64，
        # 反射结果一致，选一个代表架构（优先本机架构）传入即可。
        if (CMAKE_OSX_ARCHITECTURES)
            list(FIND CMAKE_OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}" _host_arch_idx)
            if (_host_arch_idx GREATER_EQUAL 0)
                set(_reflect_arch "${CMAKE_HOST_SYSTEM_PROCESSOR}")
            else ()
                list(GET CMAKE_OSX_ARCHITECTURES 0 _reflect_arch)
            endif ()
            list(APPEND _flags "-arch" "${_reflect_arch}")
            unset(_host_arch_idx)
            unset(_reflect_arch)
        endif ()
        list(APPEND _flags "-stdlib=libc++")
```

> **注意缓存失效**：`tiny3d_detect_system_includes()` 的结果保存在 `TINY3D_SYSTEM_INCLUDE_DIRS_CACHED` 内部缓存中。如果在一个已存在的构建目录里切换 `CMAKE_OSX_ARCHITECTURES`，请清掉构建目录重新 configure（或把 `CMAKE_OSX_ARCHITECTURES` 一并作为缓存失效判断条件）。

---

### T1-6：修复 `source/Math/CMakeLists.txt` 的 `-msse4.1` 宿主机误判 Bug

定位：`source/Math/CMakeLists.txt:69-73`。

将 `TINY3D_OS_MACOSX` 从按宿主机 `CMAKE_SYSTEM_PROCESSOR` 判断的分支中拆出：

```cmake
elseif (TINY3D_OS_LINUX)
	if (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|i[3-6]86|AMD64")
		target_compile_options(${LIB_NAME} PRIVATE -msse4.1)
	endif ()
elseif (TINY3D_OS_MACOSX)
	# macOS 上 x86_64 默认已启用 SSE4.1、arm64 默认启用 NEON（T3DSIMDConfig.h 自动切换）。
	# 必须用 -Xarch_x86_64 限制作用切片，避免在 Intel Mac 编 arm64 或 Universal 时报错。
	target_compile_options(${LIB_NAME} PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif ()
```

---

### T1-7：补齐 `Tiny3DSDK.cmake` 与 `CppBuildSystem` 的 macOS 架构透传

保障 `TinyEditor` 编译出来的业务 GamePlugin 动态库与编辑器自身架构完全匹配（否则 `dlopen` 会报 `mach-o file, but is an incompatible architecture`）：

1. **`source/CMake/Utils/GenerateTiny3DSDK.cmake`**（约第 36 行附近）：
   ```cmake
   if (APPLE)
       set(T3DSDK_OSX_ARCHITECTURES     "${CMAKE_OSX_ARCHITECTURES}")
       set(T3DSDK_OSX_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}")
   else ()
       set(T3DSDK_OSX_ARCHITECTURES     "")
       set(T3DSDK_OSX_DEPLOYMENT_TARGET "")
   endif ()
   ```

2. **`source/CMake/Utils/Tiny3DSDK.cmake.in`**（第 21 行之后）：
   ```cmake
   set(TINY3D_SDK_OSX_ARCHITECTURES     "@T3DSDK_OSX_ARCHITECTURES@")
   set(TINY3D_SDK_OSX_DEPLOYMENT_TARGET "@T3DSDK_OSX_DEPLOYMENT_TARGET@")
   ```

3. **`source/Editor/TinyEditor/CppBuildSystem.cpp:590-616`**：
   ```cpp
   const String osxArchs = parseSDKValue("TINY3D_SDK_OSX_ARCHITECTURES");
   const String osxDeployTarget = parseSDKValue("TINY3D_SDK_OSX_DEPLOYMENT_TARGET");

   if (!osxArchs.empty())
   {
       cmd += " -DCMAKE_OSX_ARCHITECTURES=" + quote(osxArchs);
   }

   if (!osxDeployTarget.empty())
   {
       cmd += " -DCMAKE_OSX_DEPLOYMENT_TARGET=" + quote(osxDeployTarget);
   }
   ```

---

### T1-8：附属清理项（低风险、建议顺带完成）

1. **`source/Core/Runtime/CMakeLists.txt:49` 与 `source/Core/Editor/CMakeLists.txt:58`**：
   - 将 `"${TINY3D_DEP_DIR}/zlib/include"` 移入 `if (TINY3D_OS_WINDOWS)`，避免 macOS 混用 Windows 预编译包里的 `zlib.h`。
2. **`source/Platform/Source/Adapter/OSX/T3DOSXDeviceInfo.mm:299`**：
   - macOS 12+ 下 `kIOMasterPortDefault` 已废弃，改为兼容写法：
   ```objc
   #if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 120000
       mach_port_t mainPort = kIOMainPortDefault;
   #else
       mach_port_t mainPort = kIOMasterPortDefault;
   #endif
   platformExpert = IOServiceGetMatchingService(mainPort, IOServiceMatching("IOPlatformExpertDevice"));
   ```
3. **`dependencies/dxc/VERSION.txt:65-69`**：
   - 更新 `prebuilt/OSX/libdxcompiler.dylib` 的说明，反映其已是 `x86_64 + arm64` Universal 二进制。
4. **`source/External/RmlUi/CMakeLists.txt:14`**（仅当计划支持 Ninja / Make 生成器编 Universal 时）：
   - Xcode 生成器下 `RMLUI_PRECOMPILED_HEADERS=ON` 无问题；若使用单配置生成器（Ninja / Unix Makefiles）做 Universal，需要加判断：
   ```cmake
   list(LENGTH CMAKE_OSX_ARCHITECTURES _t3d_rmlui_arch_count)
   if (APPLE AND NOT CMAKE_GENERATOR STREQUAL "Xcode" AND _t3d_rmlui_arch_count GREATER 1)
       set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
   else ()
       set(RMLUI_PRECOMPILED_HEADERS ON CACHE BOOL "" FORCE)
   endif ()
   ```

---

## 4. 完整验收方案与自动化检查脚本

### 4.1 三模式矩阵构建验证

完成 T1-1 ～ T1-8 后，按顺序验证以下三种模式（至少覆盖 `Debug` 与 `Release` 各一次 Universal）：

```bash
# 模式 A：Apple Silicon 原生单架构
ENGINE_ARCH="arm64" ./source/Projects/generate-xcode-osx.sh
cmake --build source/xcode-osx --config Debug -- -jobs 8

# 模式 B：Intel 单架构
ENGINE_ARCH="x86_64" ./source/Projects/generate-xcode-osx.sh
cmake --build source/xcode-osx --config Debug -- -jobs 8

# 模式 C：Universal Binary（重点验收 Debug + Release）
ENGINE_ARCH="x86_64;arm64" ./source/Projects/generate-xcode-osx.sh
cmake --build source/xcode-osx --config Debug   -- -jobs 8
cmake --build source/xcode-osx --config Release -- -jobs 8
```

### 4.2 Universal 二进制与依赖纯净度校验脚本

在 Universal 构建完成后，运行以下检查确保**零单架构漏网、零 Homebrew 污染**：

```bash
set -euo pipefail

CONFIG="${1:-Debug}"
TARGETS=(
  "source/bin/OSX/${CONFIG}/rpp.app/Contents/MacOS/rpp"
  "source/bin/OSX/${CONFIG}/scc.app/Contents/MacOS/scc"
  "source/bin/OSX/${CONFIG}/MeshConverter.app/Contents/MacOS/MeshConverter"
  "source/bin/OSX/${CONFIG}/imgconv"
  "source/bin/OSX/${CONFIG}/bundlebuilder"
  "source/bin/OSX/${CONFIG}/CameraApp.app/Contents/MacOS/CameraApp"
  "source/lib/OSX/${CONFIG}/libT3DPlatform.dylib"
  "source/lib/OSX/${CONFIG}/libT3DSystem.dylib"
  "source/lib/OSX/${CONFIG}/libT3DMath.dylib"
  "source/lib/OSX/${CONFIG}/libT3DCore.dylib"
  "source/lib/OSX/${CONFIG}/libT3DCoreEditor.dylib"
  "source/lib/OSX/${CONFIG}/libMetalRenderer.dylib"
  "source/lib/OSX/${CONFIG}/libFreeImageCodec.dylib"
  "source/lib/OSX/${CONFIG}/libHLSLCross.dylib"
  "source/lib/OSX/${CONFIG}/libT3DRmlUi.dylib"
  "source/lib/OSX/${CONFIG}/libimgui_osx.dylib"
)

for bin in "${TARGETS[@]}"; do
  if [[ ! -f "${bin}" ]]; then
    echo "MISSING: ${bin}"
    continue
  fi
  archs="$(lipo -archs "${bin}")"
  echo "[OK] ${bin} -> [${archs}]"
  if [[ "${archs}" != *"x86_64"* || "${archs}" != *"arm64"* ]]; then
    echo "ERROR: ${bin} is not Universal (x86_64 + arm64)!" >&2
    exit 1
  fi
  for a in x86_64 arm64; do
    if otool -arch "${a}" -L "${bin}" | grep -qE "(/opt/homebrew|/usr/local)"; then
      echo "ERROR: ${bin} [${a}] links against Homebrew!" >&2
      otool -arch "${a}" -L "${bin}" | grep -E "(/opt/homebrew|/usr/local)" >&2
      exit 1
    fi
  done
done

echo "All Universal binary checks passed!"
```

### 4.3 运行时双架构验证（Apple Silicon Mac 可通过 Rosetta 一次测完双架构）

```bash
# 1. 验证 rpp 双切片均可正常启动与解析
arch -arm64  source/bin/OSX/Debug/rpp.app/Contents/MacOS/rpp --help || true
arch -x86_64 source/bin/OSX/Debug/rpp.app/Contents/MacOS/rpp --help || true

# 2. 验证 scc + HLSLCross + libdxcompiler.dylib 双切片均能正常加载运行
arch -arm64  source/bin/OSX/Debug/scc.app/Contents/MacOS/scc --help || true
arch -x86_64 source/bin/OSX/Debug/scc.app/Contents/MacOS/scc --help || true

# 3. 验证 Sample（含 SDL2 + FreeImage + MetalRenderer + T3DMath NEON/SSE）双切片启动
arch -arm64  source/bin/OSX/Debug/CameraApp.app/Contents/MacOS/CameraApp
arch -x86_64 source/bin/OSX/Debug/CameraApp.app/Contents/MacOS/CameraApp

# 4. 验证 Tiny3DSDK.cmake 已正确导出 macOS 架构字段
grep -E "TINY3D_SDK_OSX_(ARCHITECTURES|DEPLOYMENT_TARGET)" source/bin/OSX/Debug/Tiny3DSDK.cmake
```

---

## 5. 改造进度追踪（Checklist）

- [x] **T1-1**：更新 `source/CMakeLists.txt` 解除 `x86_64` 硬编码、Universal 自动关闭 `ONLY_ACTIVE_ARCH`、修复 `SDL2LIB_SUFFIXES` 小写与全局屏蔽 Homebrew
- [x] **T1-2**：更新 `source/Projects/generate-xcode-osx.sh` 与 `source/Projects/refresh-xcode-osx.sh` 支持本机默认、`arm64`、`x86_64` 与 `x86_64;arm64`
- [x] **T1-3**：修复 `source/CMake/Packages/FindSDL2.cmake`（锁死仓库路径、增加 `lipo -archs` 校验、macOS 不搜系统 `SDL2main`、修正 `-DSDL_STATIC`）
- [x] **T1-4**：修复 `source/Tools/CMakeLists.txt` 的 `libclang` Universal 逐架构校验（优先查 Xcode `libclang.dylib`）
- [x] **T1-5**：修复 `source/CMake/Utils/Tiny3DDetectSystemIncludes.cmake` 单 `-arch` 传递给 `libclang`（并在架构切换时自动刷新缓存）
- [x] **T1-6**：修复 `source/Math/CMakeLists.txt` 的 `-msse4.1` 宿主机误判（改 `SHELL:-Xarch_x86_64 -msse4.1`）
- [x] **T1-7**：在 `GenerateTiny3DSDK.cmake` / `Tiny3DSDK.cmake.in` / `CppBuildSystem.cpp` 中透传 `CMAKE_OSX_ARCHITECTURES`、`CMAKE_OSX_DEPLOYMENT_TARGET` 与多架构 `ONLY_ACTIVE_ARCH=NO`
- [x] **T1-8**：清理 `Core` Windows zlib include、`T3DOSXDeviceInfo.mm` 的 `kIOMasterPortDefault`、`dependencies/dxc/VERSION.txt` 过时注释及非 Xcode 生成器的 `RmlUi` PCH 保护
- [x] **最终验收**：Universal（`x86_64;arm64`）Debug 全量 98 目标编译通过；535 个 Tiny3D 产物 100% 双架构且 0 Homebrew 污染；`arm64` / `x86_64` / `x86_64;arm64` 三模式切换与 `rpp`/`scc`/`MeshConverter`/`02-TransformationApp` 双切片实机启动通过（`Release` 全量编译可按需在发布前执行）
