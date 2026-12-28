# SampleShaderEmbedder

Tiny3D Samples 着色器离线跨编译与 C++ 嵌入生成工具。

每个逻辑 Shader 在 `assets/samples/shaders/` 下仅维护一份权威 HLSL 源文件（`.vshader` / `.pshader` / `.cshader` / `.gshader` 及公共 `.cginc`），经 `scc -N` 编译到各目标后端后，由本工具生成确定性的 C++ 嵌入头文件并提交到仓库。普通 Sample 构建直接使用已提交的生成头文件，不依赖 Python 或宿主机 `scc`。

## 目录与文件

- `generate_sample_shaders.py`：跨平台 Python 3 生成与校验工具（仅依赖标准库）。
- `shaders.json`：唯一权威清单，登记输出组、逻辑 Shader、源文件、阶段、入口、符号、宏、变体、编译参数与例外状态。
- `embed-sample-shaders.ps1`：PowerShell 兼容封装，转发到 `generate_sample_shaders.py`，不独立维护第二份映射。

## 目标后端与头文件后缀

| Target (`scc -t`) | 默认宏 | 输出后缀 | 负载格式 |
| --- | --- | --- | --- |
| `hlsl` | `TINY3D_DIRECT3D11=1` | `_hlsl.h` | UTF-8 文本字符串 |
| `glsl` | `TINY3D_OPENGL=1` | `_gl4.h` | UTF-8 文本字符串 |
| `essl` | `TINY3D_OPENGLES=1` | `_gles3.h` | UTF-8 文本字符串 |
| `spirv` | `TINY3D_VULKAN=1` | `_vk.h` | `alignas(4)` 字节数组 + `_SIZE` |
| `msl_macos` | `TINY3D_METAL=1`, `TINY3D_METAL_MACOS=1` | `_msl_osx.h` | UTF-8 文本字符串 |
| `msl_ios` | `TINY3D_METAL=1`, `TINY3D_METAL_IOS=1` | `_msl_ios.h` | UTF-8 文本字符串 |

## 常用命令

工作目录为 `source/Tools/SampleShaderEmbedder/`（或在仓库根目录使用相对路径）：

```powershell
# 生成清单中的全部目标头文件
python generate_sample_shaders.py --all

# 按 Sample / 输出组生成
python generate_sample_shaders.py --sample Common
python generate_sample_shaders.py --sample ReadbackApp

# 按目标后端生成（不会删除其他目标头文件）
python generate_sample_shaders.py --target msl_macos
python generate_sample_shaders.py --sample Common --target glsl

# 严格校验工作区头文件（跳过缓存，从权威源重新编译到临时目录并比对）
python generate_sample_shaders.py --verify
python generate_sample_shaders.py --verify --verbose

# 显式指定 scc 路径或强制跳过缓存
python generate_sample_shaders.py --all --scc ..\..\bin\Windows\Debug\scc.exe --no-cache
```

可选 CMake 目标（需在启用 `TINY3D_BUILD_TOOLS` 且找到 Python 3 时自动注册，普通 Sample 构建不依赖它们）：

- `GenerateSampleShaders`：触发 `generate_sample_shaders.py --all`
- `VerifySampleShaders`：触发 `generate_sample_shaders.py --verify`

## 校验与安全机制

1. **`#pragma` 交叉校验**：清单中的 `stage` 和 `entry` 必须与源文件 `#pragma <stage> <entry>` 精确匹配。
2. **隔离编译**：每个 `(shader, variant, target)` 任务使用独立干净临时目录和独立 `-n` 基础名调用 `scc -N`（每次仅传单个 `-t`），变体间绝不互相覆盖。
3. **产物校验**：
   - 文本目标校验 UTF-8、无 `\0`、非空、方言头（GLSL/ESSL `#version` 与目标版本、MSL `#include <metal_stdlib>` 与 `main0`、HLSL `main`）。
   - SPIR-V 校验完整 5-word 头部、4 字节对齐、指令流完整无截断、`OpEntryPoint` 存在且 `ExecutionModel` 与入口名均与清单匹配。
4. **增量缓存**：缓存在 `assets/samples/shaders/output/.embedder_cache/`（已被 `.gitignore` 忽略）。缓存键涵盖生成器版本、`scc` 及核心动态库指纹、所有编译参数与宏、源文件以及递归解析的全部 `#include`（`.cginc`）内容哈希；若存在无法定位的 `#include` 则自动强制重新编译。
5. **原子更新**：本次请求全部任务编译校验通过后才按字节比对更新发生变化的头文件；任一任务失败则绝不改动任何工作区文件。
6. **`--verify` 语义**：不使用缓存，完整重编译到临时目录并报告 `MISSING` / `STALE` / `EXTRA` 文件，明确区分 `UNSUPPORTED` 与 `UNVERIFIED` 目标；存在任何编译错误或差异时返回非零退出码。

## Samples 公共运行时接口

`source/Samples/Common/SampleShaderSource.h/.cpp` 提供统一的内嵌源选择与 `ShaderVariant` 创建助手：

- 文本通过 `makeTextShaderBlob(...)` 构造（长度不含末尾 `\0`）；SPIR-V 通过 `makeBinaryShaderBlob(...)` 构造（绝不使用 `strlen`，并校验 20 字节头、4 字节对齐和魔数）。
- `SampleShaderTarget` 显式区分 `kMslMacOS` 与 `kMslIOS`，未知 Renderer 一律返回 `kUnknown` 并记录含 Sample / Shader / Stage / Renderer 的错误日志，绝不静默回退为 HLSL。
