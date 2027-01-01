# RHI 与 D3D11 后端：支撑现代 3D 引擎的能力缺口

> **登记日期**：2026-11-24
>
> **最近复查**：2027-01-01。G-24 离屏 MSAA Resolve 与跨 Pass 采样已按「首次读取按需解析（Dirty-Tracked On-Demand Resolve）」契约落地，并经 D3D11 / GL4 的 `20-ComputeApp` K45（44/44）、独立可视化 Sample `37-MSAAResolveApp`（6/6 与双后端截图验收）及 `19-PostProcessingApp` / `23-HDRApp` 回归验证。同日完成文档与代码全量复查，已将 **Core / RHI / D3D11 / GL4 / 工具链 / Sample** 的全部剩余未实现项补充入对应章节，并在文末 **§8** 给出按优先级排序的逐项实现清单（Vulkan / Metal / GLES3 跨后端对齐项单列，不纳入 §8 排期）。
>
> **定位**：[D3D11 后端接口清单](D3D11-Renderer-Backend-todo.md) 核对接口实现。本文记录支撑 PBR / HDR 的能力、使用限制、跨后端差异和影响这些能力的正确性问题。**后续逐项实现直接看 §8；已闭环历史排期看 §6，问题证据与验收条件见 §4.2。**
>
> - **接口定义**：`source/Core/Include/RHI/T3DRHIContext.h`
> - **能力集**：`source/Core/Include/RHI/T3DRHICapabilities.h`
> - **引擎枚举**：`source/Core/Include/Kernel/T3DConstant.h`、`source/Core/Include/Render/T3DRenderConstant.h`
> - **D3D11 实现**：`source/Plugins/Renderer/Direct3D11/Window/Source/T3DD3D11Context.cpp`
> - **D3D11 映射**：`source/Plugins/Renderer/Direct3D11/Base/Source/T3DD3D11Mapping.cpp`
>
> G-01～G-19 的「原状 / 原缺口 / 原影响 / 原目标」保留最初登记背景，旧行号仅供定位。当前结论以「状态」、§4.2 与 §7 的迁移说明为准；检索代码时优先使用符号名。

---

## 0. 结论

**G-01～G-19 已有主体实现，但不能整体标为完成。** D3D11 / GL4 的主要场景已有历史验收记录；窗口 Flip 交换链是 D3D11 专项。单项 Sample 通过，并不覆盖错误输入、异步执行、跨 Pass 状态和资源重建。

- **已确认项均已修复**：MRT 附件边界与绑定校验 G-21、纹理失败传播与 resize 回滚 G-22、blit 状态隔离与提交时子资源快照 G-23、动态 CB 写入能力校验 G-13、GL4 重置通知能力判断 G-17、纹理数据布局 / 自动 mip / blit 格式契约 G-25、离屏 MSAA 首次读取按需解析与跨 Pass 直接采样 G-24，均已修复并经 D3D11 / GL4 验证。
- **需专项验证**：真实受控环境设备重置（G-17）、G-21 / G-24 / G-25 单线程模式（`T3D_ENABLE_RHI_THREAD=0`）回归、G-09 窗口作源 blit 缩放 / 独占全屏 / 兜底交换链、以及 `28-OITApp` 缺 shader 无效果降级。G-26 / G-27 仅是调研候选，不作为已确认缺陷。
- **剩余未实现项（完整排期见 §8）**：sRGB 后缓冲、HDRI / BC6H、普通纹理运行时 mip、`SampleMask`、G-20 全部七项、GL4 剩余缺口（sRGB UAV / 压缩纹理缩放跨格式 blit / Linux GLX robustness 验证）、D3D11 资源型 Cubemap 默认 UAV、材质系统 CB 子偏移分配器、着色器/采样器/状态对象调试名、RmlUi/字体迁移 `Texture::update()`、`CascadedShadowApp`、`25-PointLightShadowApp` 监控屏幕、`26-OcclusionCullingApp` 运行时 GPU 性能面板与规范清理、`32-HiZOcclusionApp` 读回时机修复、RenderDoc 抓帧记录、`SampleMeshes.cpp` 与素材 Git LFS 规则。内置材质与延迟管线另见 [引擎能力清单](Tiny3D-Capability-Status-todo.md)。
- **已完成的迁移**：§7.1 所列六个 Sample 已迁至 Core；G-16 由 `30-ClearColorMRTApp` 与 `20-ComputeApp` K38 分工。旧版性能及验收数字只作历史基线。

### 按引擎功能对照

| 引擎功能 | 现状 | 阻塞 / 尾巴 |
|---|---|---|
| 前向渲染、方向光阴影、天空盒、UI | ✅ 可用 | — |
| GPU 剔除、Indirect Draw、Compute 粒子 | ✅ 可用 | — |
| 曲面细分、几何着色器 | ✅ 可用 | — |
| HDR + Bloom + 色调映射 | ✅ RHI 可用（23-HDRApp） | 内置材质仍是 Blinn-Phong；sRGB 后缓冲见 G-09；HDRI 导入见 G-01 / G-02 待做 |
| sRGB / BC 纹理 | ✅ RHI 可用（24-SRGBApp、imgconv） | sRGB 后缓冲（G-09）；BC6H / `.hdr`·`.exr`；GL4 sRGB UAV 与压缩纹理缩放/跨格式 blit；23-HDRApp 场景贴图尚未切到 sRGB + BC |
| 点光源阴影 + 渲染纹理 mip | ⚠️ 六面相机与 VSM mip 已可用（25-PointLightShadowApp）；按格式自动生成能力已在 G-25 落地 | 普通纹理运行时 `generateMips()` 未开放（G-04）；`25-PointLightShadowApp` 监控屏幕未做；无阴影回退跨后端待实测 |
| CSM / 反射探针 / IBL | ⚠️ 反射探针与 Cube 缩放已有场景验收（31-ReflectionProbeApp，D3D11 / GL4），blit 状态隔离与提交时快照见 G-23（已修复）；blit 格式与多 mip 限制已在 G-25 落地 | `CascadedShadowApp` 与分层渲染验证未做 |
| SSAO / SSR / TAA / 运动模糊 / Hi-Z | ✅ Hi-Z 硬件 Min/Max 归约与子资源拷贝可用（32-HiZOcclusionApp，D3D11 / GL4）；⚠️ SSAO / SSR / TAA 待实现 | 缺效果管线实现；`32-HiZOcclusionApp` `scheduleReadbacks()` 触发时机落在帧外导致 11 项读回 SKIP，待修 |
| 延迟渲染 G-Buffer | ⚠️ 已支持 MRT、附件校验（G-21）、按附件清颜色（G-16）与 blit 状态恢复（G-23） | 缺延迟管线 |
| 软粒子、贴花（边测深度边采样深度） | ✅ 可用（D3D11、GL4） | 窗口自带深度不支持只读 |
| GPU 性能分析、RenderDoc 分组、遮挡剔除原语 | ✅ D3D11 / GL4 可用，Core 已利用历史可见性 | G-08 缺 RenderDoc 抓帧记录且着色器/采样器/状态对象无调试名；`26-OcclusionCullingApp` 缺运行时性能面板且存在直引 `T3DForwardRenderPipeline.h` 偏差；`PassInstance` 未接入 G-13 常量缓冲子偏移分配器 |
| 字体 / 图集 / 流式纹理 CPU 更新 | ⚠️ G-15 常用格式与行距已有验证；RGB24 创建 / 更新 / 读回已在 G-25 做 3↔4 字节转换 | RmlUi（`T3DRmlRenderInterface`）/ 字体图集尚未迁移至 `Texture::update()`；流式驻留控制见 G-20 |
| 离屏 MSAA RT 直接采样 | ✅ 可用（37-MSAAResolveApp、20-ComputeApp K45，D3D11 / GL4） | 单线程模式未重跑；深度 MSAA 不走颜色 Resolve 路径 |
| 大场景深度精度（Reversed-Z） | ✅ 可用（33-ReversedZApp，D3D11 / GL4） | — |
| 显存 / 带宽效率 | ⚠️ BC 已可用 | 移动端 ETC2 / ASTC 见 GAP-10；显存预算查询见 G-20 |
| 设备丢失 / 驱动重置 | ⚠️ D3D11 / GL4 检测与 Core 上报均已实现（GL4 已核对 WGL 扩展与 `GL_LOSE_CONTEXT_ON_RESET` 一致策略并实机验证） | K39 覆盖健康态与 Mock，未覆盖受控环境真实 TDR 重置；GL4 Linux GLX 路径待验证；在线重建另立专题（G-17） |

---

## 1. 状态图例

| 标记 | 含义 |
|---|---|
| ✅ 已实现 | 指明的后端与范围已有实现；只在有记录时注明运行验证，不推断其它后端通过 |
| ❌ 缺失 | 功能尚不可用；可能已有声明、占位字段或接口 |
| ⚠️ 受限 / 待修复 | 有主路径，但已发现影响正确性或适用范围的限制 |
| 🔍 待验证 / 待调研 | 尚需运行证据或需求决策；不等于确认故障或已批准开发 |
| 🔧 后端 | 只需改 D3D11 后端，不动 RHI 接口 |

「仅编译」「运行验证」「未验证」分别记录。Null / Console 的签名适配、成功空操作或明确返回不支持，不计为 GPU 功能完成。§2～§4 的优先级沿用最初规划；本轮候选优先级见 §6。

---

## 2. P0：决定能否做现代画质

### G-01 浮点、单 / 双通道与整数像素格式

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 格式与能力表已实现，创建失败传播已在 G-22 落地；RGB24 布局转换已在 G-25 落地。浮点源导入未完成 |
| **实现** | 1) `PixelFormat` 按格式族重排并补齐上述 15 种格式，末尾加 `E_PF_MAX` 哨兵。序列化按枚举名写入，重排不影响已有资源；<br>2) 新增 `PixelFormatUtil`（`Kernel/T3DPixelFormat.h`）集中维护字节数、通道数、类型、是否深度 / 模板，`Image::getBPP`、各后端的深度判断与字节数表都改为调用它；<br>3) `RHICapabilities::formatSupport[]` 按格式记录 `kFormatSupport`* 位（纹理、线性过滤、RT、混合、MSAA、深度模板、UAV、类型化缓冲），提供 `supportsFormat()`，并由 `checkRenderTextureFormat()` 在各后端 `createRenderTexture` 入口统一校验。各后端启动时把整张表打到日志里；<br>4) 填表来源：D3D11 用 `CheckFormatSupport`（深度格式查 typeless / SRV 格式）；GL4.3+ 用 `glGetInternalformativ`，低版本用静态表；GLES3 按 `EXT_color_buffer_float`、`EXT_color_buffer_half_float`、`OES_texture_float_linear`、`EXT_float_blend`、`EXT_texture_norm16` 查表，MSAA 用 ES3.1 的 `GL_NUM_SAMPLE_COUNTS`；Vulkan 用 `vkGetPhysicalDeviceFormatProperties`；Metal 没有查询接口，按 Feature Set Tables 保守填表；<br>5) GL4 / GLES3 的整数格式纹理创建时强制 `GL_NEAREST`，否则纹理不完整；<br>6) 整数格式在所有后端都不报告 MSAA（D3D11 不能 Resolve 整数格式，保持各后端一致）。 |
| **待做** | `ImageConverter` 与 FreeImage 解码路径仍只输出 8 位格式，`.hdr` / `.exr` 导入随 G-02 的 `imgconv` 扩展一起做。`R8G8B8` / `B8G8R8` 的 3↔4 字节布局转换已在 G-25 落地 |
| **原状** | `PixelFormat`（`T3DConstant.h:38`）只有 `PALETTE8`、5 种 16 位、6 种 8 位 RGBA / BGRA 变体与 4 种深度格式。`D3D11Mapping::get(PixelFormat)`（`T3DD3D11Mapping.cpp:49-89`）也只映射这些 |
| **原缺口** | 浮点：`R16G16B16A16_FLOAT`、`R11G11B10_FLOAT`、`R32_FLOAT`、`R16_FLOAT`、`R16G16_FLOAT`、`R32G32_FLOAT`、`R32G32B32A32_FLOAT` 单 / 双通道：`R8_UNORM`、`R8G8_UNORM`、`R16_UNORM`、`R16G16_UNORM` 10 位：`R10G10B10A2_UNORM` 整数：`R32_UINT`、`R16G16_UINT`、`R8G8B8A8_UINT` |
| **原影响** | HDR 场景缓冲、G-Buffer 的法线 / 粗糙度通道、VSM / ESM 阴影、SSAO、速度缓冲、ID 缓冲（编辑器拾取）、浮点 LUT 都无法创建。Compute 的 `kTyped` 结构化缓冲也受同一枚举限制 |
| **原目标** | 1) 扩 `PixelFormat`，按「格式族」分组排列，避免继续用 `format >= E_PF_D24_UNORM_S8_UINT && format <= E_PF_D16_UNORM` 这种区间判断识别深度格式（`T3DD3D11Context.cpp:755`），改为 `isDepthFormat()` 之类的辅助函数； 2) 补全 D3D11 / GL4 / GLES3 / Vulkan / Metal 的映射表与每像素字节数表（`buildSubresourceData`、读回的 `BytesPerPixel` 都依赖它）； 3) `RHICapabilities` 增加按格式查询的能力（是否可作 RT、是否可混合、是否可作 UAV、是否支持线性过滤），D3D11 用 `CheckFormatSupport` 填充。GLES3 上浮点 RT 需要 `EXT_color_buffer_float`，必须可查询 |
| **涉及** | RHI、引擎枚举与序列化、全部后端、`ImageConverter`、FreeImage 解码路径 |

### G-02 sRGB 与块压缩（BC）格式

| 项目 | 内容 |
|---|---|
| **状态** | ✅ sRGB / BC 纹理与部分离线编码已实现；不含 sRGB 后缓冲（G-09）、BC6H 编码。压缩区域拷贝 / blit 的块对齐与边缘 mip 契约已在 G-25 落地 |
| **实现** | 1) `PixelFormat` 新增 `R8G8B8A8_SRGB`、`B8G8R8A8_SRGB` 与 `BC1`～`BC7` 族（`BC1/2/3/7` 带 `_SRGB`，`BC4/5` 带 `_SNORM`，`BC6H_UF16/SF16`）。`PixelFormatUtil` 增加 `isSRGB`、`isCompressed`、`getBlockSize`、`getBytesPerBlock`、`toLinear` / `toSRGB`，以及按块计算的 `getRowPitch`、`getRowCount`、`getSliceSize`、`getMipChainSize`。压缩格式的 bpp 为 0，凡是按像素算字节的地方都要改走这组函数；<br>2) `RHICapabilities::checkCompressedTextureFormat()` 在各后端创建纹理的入口统一校验压缩格式：只允许 2D / Cube、mip 0 宽高是 4 的倍数、不能 MSAA、不能 UAV、能力表要有 Texture 位；<br>3) D3D11：`D3D11Mapping::getResourceFormat()` 在 sRGB 纹理需要 UAV 时把资源建成 typeless，SRV / RTV 仍用 sRGB 视图，`getUAVFormat()` 给出线性视图格式；`buildSubresourceData` 与读回按块行距计算，读回逐行拷贝；<br>4) GL4：sRGB 映射到 `GL_SRGB8_ALPHA8`，BC 映射到 S3TC（`EXT_texture_compression_s3tc`，sRGB 变体还要 `EXT_texture_sRGB`）、RGTC（核心）、BPTC（4.2+ 或 `ARB_texture_compression_bptc`）。压缩纹理用 `glTexStorage`* + `glCompressedTexSubImage*` 上传，读回用 `glGetCompressedTextureSubImage`。D3D11 由 RTV 格式决定是否做 sRGB 编码，GL 由 `GL_FRAMEBUFFER_SRGB` 开关，所以每次切换绘制 FBO 后同步：绑定离屏 FBO 时打开，绑定默认帧缓冲时关闭（后缓冲仍是 UNORM，保持和 D3D11 一致）。sRGB 格式不报告 UAV（GL 的 image 格式没有 sRGB）。压缩纹理不能挂到 FBO，所以 blit 只保留同格式的 `glCopyImageSubData` 路径；<br>5) GLES3：sRGB 为核心格式，不报告 UAV；BC 暂不报告（桌面 ES 驱动才有 S3TC，移动端走 GAP-10 的 ETC2 / ASTC）；<br>6) Vulkan：映射到 `VK_FORMAT_*_SRGB` 与 `VK_FORMAT_BC*_BLOCK`，2D / Cube 上传按 `getSliceSize` 计算每级大小；<br>7) Metal：映射到 `*Unorm_sRGB`，BC 只在 macOS 上可用（按 `supportsBCTextureCompression` 填表），`bytesPerRow` 按块行计算；<br>8) `imgconv` 新增 `--srgb` / `--no-srgb` 与 `--compression none\|bc1\|bc3\|bc4\|bc5\|bc7`，对应 `.meta` 的 `sRGB` / `Compression`。内置编码器 `T3DBlockCompressor` 不依赖第三方库：BC1 / BC3 / BC4 / BC5 用 PCA 端点加最小二乘迭代，BC7 只用 mode 6。输出 sRGB 时 mip 在线性空间降采样。`Compression` 为空时保持原来的 `B8G8R8A8` UNORM 输出并忽略 `sRGB`，已有资源不受影响；BC4 / BC5 总是线性。 |
| **历史验证** | 整个解决方案 Debug 编译通过；`imgconv` 把 `blocks.png` 转成 none / BC1 / BC3 / BC4 / BC5 / BC7 以及 sRGB 变体，在 06-TextureApp 里替换后分别用 D3D11 与 GL4 截图：BC1 / BC3 / BC7 与原图一致、没有块错位，BC4 只剩红色、BC5 只剩红绿（说明确实走了块路径），sRGB 变体在两个后端上一致地变暗（后缓冲还是 UNORM，符合预期）。19-PostProcessingApp、23-HDRApp、20-ComputeApp 在 D3D11 与 GL4 上对比无回归。新增独立的 `24-SRGBApp`（见 7.3）做 sRGB 读回自检：D3D11 8 项全过，GL4 7 项通过、1 项（sRGB UAV）按能力表跳过。 |
| **待做** | sRGB 后缓冲（G-09）；GL4 / GLES3 / Metal 的 sRGB UAV（需要 texture view 或另建线性别名）；BC6H 编码（需要浮点源，随 `.hdr` / `.exr` 导入一起做）；GLES3 的 BC；GL4 压缩纹理的缩放 / 跨格式 blit；Vulkan 后端本身没有 UAV、1D / 3D 以及 Cube 的 mip 上传路径，压缩格式在这些路径上同样不可用；Metal 与 GLES3 的改动未在本机编译 |
| **原状** | `PixelFormat` 没有 sRGB 与 BC 格式。`T3DD3D11Mapping.cpp:178-196` 已经有处理 `*_UNORM_SRGB` 的代码，只是引擎侧到不了这些格式 |
| **原缺口** | `R8G8B8A8_UNORM_SRGB`、`B8G8R8A8_UNORM_SRGB`、`BC1`～`BC7`（及其 sRGB 变体）。移动端对应的 ETC2 / ASTC 在 `Tiny3D-Capability-Status-todo.md` GAP-10 里已登记，建议与本条一起设计 |
| **原影响** | 1) 没有 sRGB 纹理与 sRGB 后缓冲，光照只能在伽马空间里算，或者在 shader 里手写转换，PBR 结果不正确； 2) 没有 BC 压缩，纹理显存与带宽是压缩格式的 4～8 倍 |
| **原目标** | 1) 扩枚举； 2) 后端区分「资源格式」与「视图格式」：sRGB 纹理在创建 UAV 时必须用 typeless 或线性视图（`buildTextureUAView` 的注释里已写明「不能是 typeless / sRGB」）； 3) `buildSubresourceData` 和读回的行距计算改为按块计算（BC 是 4×4 块，不能用 `width * bpp`）； 4) 后缓冲 sRGB 与 G-09 的 Flip 交换链一起处理：Flip 模型下交换链格式不能是 `_SRGB`，要用 RTV 的 sRGB 视图 |
| **涉及** | RHI、全部后端、`ImageConverter`（离线压缩）、`.ttex` 资源格式 |

### G-03 渲染目标的维度、mip 与分层附件

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ D3D11 / GL4 支持数组、Cube 与多 mip；附件组合校验（G-21）与 resize 回滚（G-22）已落地，分层 CSM 待验。Vulkan 部分支持，GLES3 / Metal 拒绝扩展布局 |
| **实现** | 1) 引擎侧：`T3DRenderConstant.h` 新增 `TextureSubresource {mipLevel, mipCount, firstSlice, sliceCount}`（计数为 0 表示「到末尾」），提供 `mip()`、`slice()`、`resolve()`、`key()` 等辅助函数，和 `TextureSubresources` 数组。`TextureManager::createRenderTexture(name, dimension, w, h, arraySize, format, mipmaps, ...)` 接受 `TT_2D` / `TT_2D_ARRAY` / `TT_CUBE` / `TT_CUBE_ARRAY`，`mipmaps = 0` 表示完整 mip 链；`RenderTexture` 记录维度与层数（`getRenderTextureType`、`getArraySize`）；<br>2) `RenderTarget::create(color, colorSub, depth, depthSub)` 与 `setColorSubresource` / `setDepthStencilSubresource` 让附件选中某一级 mip 和层范围。选中多层就是分层渲染，要由 GS 输出 `SV_RenderTargetArrayIndex`，并且后端要有 `supportsLayeredRendering`。`getAttachmentSize` 返回所选 mip 的尺寸，后端的视口、清屏和 framebuffer 尺寸都按它计算；<br>3) `RHICapabilities::checkRenderTextureLayout` 在各后端 `createRenderTexture` 入口统一校验：Cube 宽高相等、层数是 6 的倍数，MSAA 只能配单层、单 mip 的 2D（Cube 与 MSAA 互斥），mip 数不超过完整链，带 `kGPUGenerateMips` 时不能是深度格式、格式要可作 RT 且可线性过滤；<br>4) 视图维度规则在各后端一致：资源只有一层时用 2D 视图；选中全部层时用资源本身的维度（Cube 仍是 Cube）；选中部分层时用 2D 数组；UAV 永远不用 Cube 维度；<br>5) D3D11：`D3D11PixelBuffer2D` 的 SRV / UAV / RTV / DSV 各有一张 `TMap<uint64_t, View*>`，按 `TextureSubresource::key()` 懒创建、随资源释放。Cube 带 `MISC_TEXTURECUBE`，默认 SRV 覆盖全部 mip（以前写死 `MipLevels = 1`）。`setRenderTarget` 按附件子资源取 RTV / DSV，`setViewport` 按所选 mip 计算像素尺寸；<br>6) GL4：数组 / Cube / 多 mip 的渲染纹理用 `glTexStorage2D/3D` 建不可变存储（`glTextureView` 只认不可变存储）。FBO 单层用 `glFramebufferTextureLayer` 挂，Cube 单面用面 target 挂（GL 4.5 之前 `glFramebufferTextureLayer` 不接受 Cube），全部层用 `glFramebufferTexture` 做分层挂载；GL 不能挂「部分多层」，这种选择退化为全部层并打 warning。每次 `setRenderTarget` 按附件子资源重新挂载；<br>7) Vulkan：image 按 mip 与层数创建，Cube 带 `CUBE_COMPATIBLE`；采样视图覆盖全部 mip，附件视图和子资源视图按 key 缓存（第 63 位区分附件视图），framebuffer 的哈希带上子资源，尺寸按 `getAttachmentSize` 计算；<br>8) GLES3、Metal：`createRenderTexture` 遇到 `arraySize > 1`、Cube 或 `mipmaps > 1` 时打 error 并失败。 |
| **历史验证** | 整个解决方案 Debug 编译通过；新建 `25-PointLightShadowApp`（见 7.3），六个 Cube 面各用一个 `RenderTarget` 选中对应层，颜色 Cube 和深度 Cube 同时按面挂载，D3D11 与 GL4 上阴影方向正确，日志无 error / warning。12-ShadowApp、20-ComputeApp（35 项全过）在 D3D11 与 GL4 上无回归。 |
| **待做** | Vulkan 按整张 image 追踪 layout，同一张 image 一级读、另一级写的情况没有处理，也不支持分层渲染；GLES3 与 Metal 的数组 / Cube / 多 mip 渲染纹理；`32-HiZOcclusionApp` 已覆盖 2DArray 拷贝；GS 分层渲染及深度数组 CSM 尚缺 `CascadedShadowApp` 验证 |
| **原状** | `RHIContext::createRenderTexture(PixelBuffer2D *)`（`T3DRHIContext.h:115`）只接受 2D。`buildRenderTextureResources`（`T3DD3D11Context.cpp:698`）只建一个 `TEXTURE2D` / `TEXTURE2DMS` 的 RTV / DSV，SRV 写死 `MipLevels = 1`（:843），RenderTarget 的附件也只能引用整张纹理 |
| **原缺口** | 1) 以 Cube 的单个面、Texture2DArray 的单层或某个 mip 级别作为 RTV / DSV； 2) 一次绑定整个数组，配合 GS / `SV_RenderTargetArrayIndex` 做单 Pass 分层渲染； 3) 带完整 mip 链的渲染纹理 |
| **原影响** | 点光源阴影（Cube 深度）、CSM（深度数组）、反射探针、IBL 辐照度 / 预过滤 Cubemap、Bloom 降采样链、Hi-Z、SSR 的 mip 链都做不了 |
| **原目标** | 1) 渲染纹理描述支持 `TT_2D_ARRAY` / `TT_CUBE` / `TT_CUBE_ARRAY` 与 `mipmaps > 1`； 2) RenderTarget 附件改为「纹理 + 子资源选择（mip、首层、层数）」，后端按需缓存多个 RTV / DSV； 3) 视口尺寸按所选 mip 级别计算（`setViewport` 现在按纹理顶层宽高算）； 4) MSAA 与 Cube 互斥（`D3D11_RESOURCE_MISC_TEXTURECUBE` 不能配 MSAA），创建时显式拒绝 |
| **涉及** | RHI、`RenderTexture` / `RenderTarget`、全部后端、`ForwardRenderPipeline` 的阴影与后处理 |

### G-04 运行时 mip 生成

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ 多级渲染纹理主路径及 resize 自动链（G-22）已实现；普通纹理尚未开放该接口。按格式探测自动生成能力已在 G-25 落地 |
| **实现** | `RenderTexture::generateMips()` 转发 `RHIContext::generateMips(PixelBuffer *)`。`checkGenerateMips` 要求有效 RHI 资源、渲染纹理、`kGPUGenerateMips`、`mipmaps > 1` 以及格式具备 `kFormatSupportGenerateMips`。`checkRenderTextureLayout` 要求非深度、可过滤且可作 RT，请求自动 mip 时还要求该格式能力位 |
| **后端** | D3D11 创建时设置 `D3D11_BIND_RENDER_TARGET`、`D3D11_BIND_SHADER_RESOURCE` 和 `D3D11_RESOURCE_MISC_GENERATE_MIPS`，对整链 SRV 调用 `GenerateMips`；GL4 用 `glGenerateTextureMipmap`；Vulkan 在 render pass 外逐级 `vkCmdBlitImage`；GLES3 / Metal 当前拒绝多级 RT 和生成请求 |
| **历史验证** | `25-PointLightShadowApp` 的六面 VSM 与 `31-ReflectionProbeApp` 的探针 mip 链覆盖 D3D11 / GL4 常用路径，不代表所有格式、普通纹理和 resize 均已验收 |
| **待做** | 开放普通非 RT `Texture` / `PixelBuffer` 的运行时 `generateMips()` 接口（放宽 `checkGenerateMips` 的 `isRenderTexture()` 限制并补齐 D3D11 / GL4 创建标志与格式能力校验）；补齐 `25-PointLightShadowApp` 的监控屏幕逐帧动态 mip 检查点 |
| **原状** | D3D11 后端没有调用 `GenerateMips`，也没有设置 `D3D11_RESOURCE_MISC_GENERATE_MIPS`。运行时纹理的 mip 只能靠离线工具预先生成 |
| **原影响** | 渲染纹理、运行时生成的纹理（程序化纹理、RmlUi 动态纹理、反射探针）没有 mip，远处采样出现闪烁和锯齿，IBL 预过滤也无从谈起 |
| **原目标** | 通过统一 RHI 接口为具备渲染目标、着色器读取和自动 mip 生成能力的纹理生成 mip 链 |
| **涉及** | RHI、全部后端 |

---

## 3. P1：决定渲染技术覆盖面与调试效率

### G-05 纹理 UAV / SRV 子资源视图

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11、GL4.3+；Vulkan 只有 PS 的 SRV 子资源） |
| **实现** | 1) `setCSUnorderedAccessBuffers`、`setVS/HS/DS/GS/PS/CSPixelBuffers` 末尾增加可选参数 `const TextureSubresources &subresources`，长度为 0 或与 buffers 等长；为空或某项为默认值时沿用整张纹理的视图，不影响已有调用。只有 `RHICapabilities::supportsTextureSubresourceViews` 为 true 的后端接受非默认值，其它后端遇到非默认值打 error 并返回 `T3D_ERR_INVALID_PARAM`。选中部分层的数组 / Cube 在 shader 里要声明为 `Texture2DArray`；<br>2) UAV 只能选一级 mip（`mipCount` 大于 1 时报错），层范围可选；SRV 可以选 mip 范围和层范围。视图维度规则同 G-03；<br>3) D3D11：SRV / UAV 视图按 `TextureSubresource::key()` 缓存在 `D3D11PixelBuffer2D` 上（与 G-03 的 RTV / DSV 共用一套）。Cube 选中全部层时 SRV 仍是 `TEXTURECUBE`，UAV 用 `TEXTURE2DARRAY`；<br>4) GL4：SRV 的子资源用 `glTextureView` 建视图纹理（需要 4.3，所以 `supportsTextureSubresourceViews = has43`），按 key 缓存在 `GL4PixelBuffer2D` / `GL4PixelBufferCubemap` 的 `GLViews` 上；UAV 用 `glBindImageTexture(unit, tex, level, layered, layer, ...)` 直接选 mip 和层。精确模式的 `uavBarrier` 匹配资源时把视图纹理也算作同一资源；<br>5) Vulkan：PS 阶段的 SRV 子资源走 `getVkSubresourceView`；Vulkan 后端本身没有 compute 和 UAV，其余阶段不涉及；<br>6) GLES3、Metal：`supportsTextureSubresourceViews = false`，只接受默认值。 |
| **历史验证** | 23-HDRApp 的 Bloom 改为 Compute（`HDRBloomTonemapBehaviour`，kernel 源码见 `assets/samples/shaders/HDRBloomDownsample.cshader` / `HDRBloomUpsample.cshader`）：降采样链和升采样链各是一张 6 级 mip 的 `R16G16B16A16_FLOAT` 渲染纹理，降采样每次 SRV 选 mip N-1、UAV 写 mip N，升采样 SRV 选两级、UAV 写一级。D3D11 与 GL4 上日志为「6 bloom mips ... run as compute」，光晕与原来像素着色器版本一致，无新增 error / warning。后端不支持 compute、UAV、子资源视图或该格式不能作 UAV 时，自动退回像素着色器链并打日志。 |
| **待做** | Vulkan 的 compute / UAV（属于 Vulkan 后端的整体缺口）；GLES3 3.1 的 `glBindImageTexture` 也能选 mip / 层，可以单独打开 UAV 子资源；GL 4.3 以下没有 SRV 子资源 |
| **原状** | `buildTextureUAView`（`T3DD3D11Context.cpp:2550`）只为 mip 0 建 UAV，`setCSUnorderedAccessBuffers` 的接口注释也写明了这一点。GL4 / GLES3 同样只绑 mip 0 |
| **原影响** | 用 Compute 逐级生成 mip、Hi-Z 金字塔、Bloom 降采样、体素化都做不了 |
| **原目标** | UAV / SRV 绑定接口增加子资源参数（mip、首层、层数），后端按 `(mip, slice)` 缓存视图。和 G-03 共用同一套「子资源视图」设计 |
| **涉及** | RHI、全部后端 |

### G-06 只读深度视图

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11、GL4 运行验证；Vulkan 只编译；GLES3 本机未编译；Metal 不支持） |
| **实现** | 1) `T3DRenderConstant.h` 新增 `DepthStencilReadOnlyFlags`（`kDepthStencilWritable` / `kReadOnlyDepth` / `kReadOnlyStencil` / `kReadOnlyDepthStencil`）。`RenderTarget::setDepthStencilReadOnly(flags)` 标记深度 / 模板的哪些部分只读，后端在 `setRenderTarget` 时读取。典型用法是对同一组颜色与深度纹理建两个 `RenderTarget`：不透明 pass 用可写的那个，软粒子 pass 用只读的那个，同时把深度纹理作为 SRV 采样；<br>2) 能力位 `RHICapabilities::supportsReadOnlyDepthStencil`。`checkReadOnlyDepthStencil` 在各后端 `setRenderTarget` 入口统一校验：没有只读位时直接通过；有只读位时要求后端支持、深度附件是外挂的深度纹理（窗口自带的深度不行）、格式是深度格式，否则打 error 并返回 `T3D_ERR_INVALID_PARAM`；<br>3) 只读部分不能清除：`filterDepthStencilClear` 从 `clearDepth` / `clearDepthStencil` / `clearStencil` 中去掉只读的部分并打 warning，剩下的部分照常清除。各后端共用这一个函数；<br>4) D3D11：DSV 按「子资源 + 只读位」懒创建并缓存（缓存键的 48 位以上放 `D3D11_DSV_READ_ONLY_DEPTH` / `READ_ONLY_STENCIL`），`READ_ONLY_STENCIL` 只对带模板的格式生效。clear 始终用可写的 DSV。需要 FL 11.0；<br>5) GL4 / GLES3：GL 没有只读视图，改为强制关掉写掩码：`glDepthMask` / `glStencilMask` 由「深度模板状态要求的写入」与「渲染目标的只读位」合并后统一下发，`setDepthStencilState` 与 `setRenderTarget` / `resetRenderTarget` 都会重新下发。按 GL 规范，采样一张仍挂在当前 FBO 上的纹理算反馈环路，即使关掉了写入也是如此，只是主流驱动上的实际行为是正确的；<br>6) Vulkan：render pass 的哈希带上只读位，只读部分用 `LOAD` / `STORE`，initial / subpass / final layout 都用 `DEPTH_STENCIL_READ_ONLY_OPTIMAL`（只读一半时用 `DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL` 或 `DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL`），`beginPass` 前插 barrier 转到这个布局。管线的 `depthWriteEnable` / 模板写掩码按只读位强制关掉，同一 pass 里采样这张深度时，描述符也用同一个布局。只支持纹理型渲染目标；<br>7) Metal：能力位为 false，带只读位的请求会被校验拒绝；<br>8) 顺带修复：D3D11 Debug 构建每帧把 `ID3D11InfoQueue` 里 warning 及以上的消息转到引擎日志（以前只进调试器输出，日志里看不到 hazard）；D3D11 shader 反射默认 cbuffer 都是交叉编译出来的 `type_Xxx` 命名，手写 HLSL 成员名比 cbuffer 名短时会越界抛异常（`27-SoftParticleApp` 首次运行时崩溃），改为只在名字带这些前缀时才去前缀；`RenderBuffer::writeData` 写入后把 CPU 镜像缩成这次写入的长度，下一次写满时会被判越界，改为按偏移写回镜像、不改变容量。 |
| **历史验证** | 整个解决方案 Debug 编译通过；新建 `27-SoftParticleApp`（见 7.3）。D3D11 与 GL4 上烟雾和火焰在贴近柴堆、地面、树干处柔和淡出，同一时刻关掉软粒子后交界处出现生硬的切边；烟雾被帐篷和树干正确挡住。D3D11 debug layer 无任何消息；作为对照，粒子 pass 改用可写 DSV 并照样绑定深度 SRV 时，debug layer 每帧报「Resource being set to PS shader resource slot 0 is still bound on output! Forcing to NULL」。25-PointLightShadowApp、24-SRGBApp 在 D3D11 与 GL4 上无回归。 |
| **待做** | Vulkan 只编译、未运行验证（`27-SoftParticleApp` 只带 HLSL / GLSL 源码）；GLES3 与 Metal 的改动本机未编译；Metal 的只读深度；窗口自带的深度不支持只读 |
| **原状** | 深度纹理已经用 typeless 格式（`R24G8_TYPELESS` / `R32_TYPELESS`，`T3DD3D11Context.cpp:892-900`）创建，可以被 shader 采样，但 DSV 没有 `D3D11_DSV_READ_ONLY_DEPTH` / `READ_ONLY_STENCIL` 版本 |
| **原影响** | 同一张深度不能同时用于深度测试和 shader 采样，软粒子、贴花、体积雾必须先拷贝一份深度 |
| **原目标** | 深度渲染纹理额外建一个只读 DSV，RenderTarget 绑定时可选「只读深度」，此时允许同一资源作为 SRV 绑定。GL / Vulkan 对应的是关闭深度写入 + `DEPTH_STENCIL_READ_ONLY_OPTIMAL` 布局 |
| **涉及** | RHI、全部后端 |

### G-07 GPU 查询与条件渲染

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11、GL4 运行验证；Vulkan、GLES3 部分类型；Metal 未实现） |
| **实现** | 1) 新资源 `RHIQuery`（`Core/Include/RHI/T3DRHIQuery.h`），类型 `kOcclusion` / `kBinaryOcclusion` / `kTimestamp` / `kPipelineStatistics`；接口 `createQuery` / `beginQuery` / `endQuery` / `resolveQuery` / `setPredication`。`kTimestamp` 只调 `endQuery`，结果统一换算成纳秒，disjoint 由后端内部处理（期间的结果返回 `kDisjoint`）；`kPipelineStatistics` 返回 `PipelineStatistics` 结构（IA 顶点 / 图元、各着色器调用次数、裁剪前后图元）；<br>2) 读结果非阻塞：主线程 `endQuery` 时记一个序号，后端在 GPU 结果就绪后 `publish(序号, 结果)`，`resolveQuery` 只看最近一次发起的序号，返回 `kPending` / `kReady` / `kDisjoint`，从不等待。同一个查询每帧重发会一直取不到结果，所以调用方要按帧轮换（`GPUProfiler` 用 5 组，旧版 `26-OcclusionCullingApp` 用 4 组）；<br>3) 能力进 `RHICapabilities`：`supportsOcclusionQuery` / `supportsBinaryOcclusionQuery` / `supportsTimestampQuery` / `supportsPipelineStatisticsQuery` / `supportsPredication`，`supportsQuery(type)` 汇总，`createQuery` 不支持时打 warning 返回空；<br>4) 引擎侧 `GPUProfiler`（`Render/T3DGPUProfiler.h`）：按作用域嵌套记录 timestamp，延迟几帧取回后给出每段耗时与整帧 GPU 时间，`RenderPipeline::enableGPUProfiling(true)` 打开，`ForwardRenderPipeline` 的各个分组（见 G-08）同时是 profiler 作用域；<br>5) D3D11：`ID3D11Query` / `ID3D11Predicate`，每帧第一个 timestamp 开启一个 `TIMESTAMP_DISJOINT`，帧末结束，当帧的 timestamp 共用它换算；`GetData` 带 `DONOTFLUSH` 每帧轮询；`SetPredication(pred, FALSE)`；<br>6) GL4：`glGenQueries`，`GL_SAMPLES_PASSED` / `GL_ANY_SAMPLES_PASSED`，timestamp 用 `glQueryCounter(GL_TIMESTAMP)`，pipeline statistics 需要 `ARB_pipeline_statistics_query`（每个统计项一个 GL 查询）；用 `GL_QUERY_RESULT_AVAILABLE` 轮询；条件渲染用 `glBeginConditionalRender(GL_QUERY_WAIT)`（GPU 上等，CPU 不阻塞。`NO_WAIT` 在结果未就绪时照常绘制，紧挨着的查询几乎总是未就绪，等于不剔除）；<br>7) Vulkan：每个查询一个 `VkQueryPool`，每帧在飞一个槽（`MAX_FRAMES_IN_FLIGHT`）；帧 fence 之后 `vkGetQueryPoolResults` 取结果，下一次复用前在命令缓冲开头 `vkCmdResetQueryPool`。begin / end 必须同在或同不在 render pass 内，同一查询每帧只能发一次。timestamp 依赖队列的 `timestampValidBits` 与 `timestampPeriod`，pipeline statistics 依赖设备特性。没有条件渲染（`supportsPredication = false`）；<br>8) GLES3：只有 `kBinaryOcclusion`（`GL_ANY_SAMPLES_PASSED`）；timestamp 依赖 `EXT_disjoint_timer_query`，每次轮询读 `GL_GPU_DISJOINT_EXT`，出现 disjoint 时把未完成的 timestamp 都标为 `kDisjoint`；<br>9) Metal：全部返回不支持。 |
| **历史验证** | `26-OcclusionCullingApp` 初版（见 §7.3）。D3D11 与 GL4 上 5 项能力全为 1；1180 个物件逐个「画包围盒代理 + 遮挡查询 → 条件渲染画本体」，每帧可见约 50～80 个，pending 0；pipeline statistics 的 IA 顶点约 4.6～4.8 万（1180 个代理 + 可见物件，全部绘制是 12.7 万），说明条件渲染确实跳过了绘制；`GPUProfiler` 各段耗时稳定，顶层分组之和与整帧 GPU 时间吻合（误差 < 0.01 ms），无丢帧，日志无 error / warning。 |
| **待做** | Metal 的查询（`MTLCounterSampleBuffer` / visibility result buffer）；Vulkan 条件渲染需要 `VK_EXT_conditional_rendering`；Vulkan 未运行，GLES3、Metal 本机未编译；旧版逐物件同帧查询的性能记录不代表当前管线，见 §7.3；性能面板未做 |
| **原状** | 后端没有任何 `ID3D11Query` |
| **原缺口** | Timestamp + Disjoint（GPU 计时）、Occlusion / Occlusion Predicate（遮挡查询）、Pipeline Statistics、`SetPredication`（条件渲染） |
| **原影响** | 无法按 Pass 统计 GPU 耗时，编辑器做不了 Profiler 面板；遮挡剔除（`Tiny3D-Capability-Status-todo.md` GAP-10）缺底层原语 |
| **原目标** | 增加 `RHIQuery` 资源与 `beginQuery` / `endQuery` / `resolveQuery`。结果读取必须是非阻塞的（延迟 N 帧取），接口语义参照现有 `map` / `unmap` 的票据模型，但不能同步等待 |
| **涉及** | RHI、全部后端（GLES3 的 timestamp 依赖 `EXT_disjoint_timer_query`，需进 `RHICapabilities`） |

### G-08 调试标注与资源命名

| 项目 | 内容 |
|---|---|
| **状态** | ✅ D3D11 / GL4 已实现并有运行记录；RenderDoc 事件树与资源名截图待补 |
| **实现** | 1) `RHIContext::beginDebugGroup(name)` / `endDebugGroup()` / `setDebugMarker(name)` / `setDebugName(RenderResource *)`，默认空实现返回 `T3D_OK`；能力位 `RHICapabilities::supportsDebugAnnotations`；<br>2) 上层用宏 `T3D_RHI_DEBUG_GROUP`（作用域，`RHIDebugGroupScope`）/ `T3D_RHI_DEBUG_GROUP_BEGIN` / `_END` / `T3D_RHI_DEBUG_MARKER`。`T3D_ENABLE_RHI_DEBUG_ANNOTATION`（`T3DConfig.h`，默认 1）定义为 0 时宏为空，`RenderResource::setDebugName` 只记录名字不转发，Release 可在编译选项里关掉；<br>3) `ForwardRenderPipeline` 分组：`Camera <名字>` 下依次是 `Shadow`、`PreRender Behaviours`、`Opaque`、`Skybox`、`Transparent`、`PostRender Behaviours`、`UI`、`PostProcess`、`Blit`、`UI Overlay`；连续的不透明 / 透明队列各合并成一个组。每个分组同时是 `GPUProfiler` 的计时作用域（见 G-07）；<br>4) 资源调试名：`RenderResource::setDebugName(name)` 转发给后端；`Texture` / `RenderTexture` 的像素缓冲用资源名，`Mesh` / `SubMesh` 的顶点 / 索引缓冲用「网格名 VB0 / IB」，`RenderResourceManager` 建的常量缓冲用 cbuffer 名，`ForwardRenderPipeline` 的动态合批缓冲与全屏三角形也有名字；<br>5) D3D11：`ID3DUserDefinedAnnotation` 的 `BeginEvent` / `EndEvent` / `SetMarker`，调试名用 `SetPrivateData(WKPDID_D3DDebugObjectName)`（同时设到 SRV / RTV / DSV / UAV 视图上）；<br>6) GL4 / GLES3：`KHR_debug` 的 `glPushDebugGroup` / `glPopDebugGroup` / `glDebugMessageInsert`，调试名用 `glObjectLabel`；GLES3 运行时用 `eglGetProcAddress` 先取核心名（ES 3.2）、再取 `KHR` 后缀，都取不到时 `supportsDebugAnnotations = false`；<br>7) Vulkan：`VK_EXT_debug_utils`（实例扩展可用时才开启），`vkCmdBeginDebugUtilsLabelEXT` / `End` / `Insert`，调试名用 `vkSetDebugUtilsObjectNameEXT`；不在帧命令缓冲录制期间的分组 / 标记直接忽略；<br>8) Metal：`pushDebugGroup` / `popDebugGroup` / `insertDebugSignpost`，调试名写 `label`。 |
| **历史验证** | D3D11 与 GL4 上 `supportsDebugAnnotations = 1`；`26-OcclusionCullingApp` 的 `GPUProfiler` 输出与分组一一对应（`Camera` → `Shadow` / `PostRender Behaviours` → `City Ground` / `City Objects` …），说明分组的开闭配对正确；运行无 error / warning。 |
| **待做** | 用 RenderDoc 抓帧截图作为验证记录；Vulkan、GLES3、Metal 未运行验证（GLES3、Metal 本机未编译）；着色器、采样器和渲染状态对象还没有调试名 |
| **原状** | 没有 `ID3DUserDefinedAnnotation`，也没有给资源设置调试名称（`SetPrivateData(WKPDID_D3DDebugObjectName)`） |
| **原影响** | RenderDoc / PIX 里看到的是一长串不分组的 draw call，资源也全是匿名的，排查渲染问题成本很高 |
| **原目标** | 1) `RHIContext::beginDebugGroup(name)` / `endDebugGroup()` / `setDebugMarker(name)`，`ForwardRenderPipeline` 在阴影、不透明、天空盒、透明、后处理各阶段打组； 2) 资源创建时把引擎侧名字传给后端设为调试名。GL 用 `KHR_debug`，Vulkan 用 `VK_EXT_debug_utils`。Release 构建可编译期关闭 |
| **涉及** | RHI、全部后端、`ForwardRenderPipeline` |

### G-09 D3D11 Flip 交换链与窗口 MSAA

| 项目 | 内容 |
|---|---|
| **状态** | ✅ D3D11 Flip 与窗口 MSAA 已实现并有运行记录；sRGB 后缓冲未做。窗口验证不覆盖离屏 RT 直接采样（G-24） |
| **实现** | 1) 交换链按 `FLIP_DISCARD`（Win10）→ `FLIP_SEQUENTIAL`（Win8）→ `DISCARD`（Blt，兜底）依次尝试，Flip 模型 2 个缓冲，日志打出实际用的模型、缓冲数、MSAA 与撕裂开关；交换链先以窗口模式创建，`IsFullscreen` 时再 `SetFullscreenState(TRUE)`，`D3D11RenderWindow` 析构前退出独占全屏；<br>2) 窗口 MSAA：后缓冲固定单采样，`D3D11RenderWindow` 在 MSAA 时自建一张同尺寸、同格式的 MSAA 颜色缓冲 `D3DMSAAColorBuffer`，`D3DRTView` 指向它，窗口自带深度的采样数跟它一致；`swapBackBuffer` 在 `Present` 前 `ResolveSubresource` 到后缓冲。`RenderWindowDesc::MSAA` 的含义与回填方式不变，上层（`ForwardRenderPipeline`、按窗口描述创建的外挂深度 / 中间 RT）不用改；<br>3) 撕裂：`IDXGIFactory5::CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING)` 支持且关闭垂直同步时，交换链带 `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING`，`Present(0, DXGI_PRESENT_ALLOW_TEARING)`；每次 Present 前查一次 `GetFullscreenState`，独占全屏（包括用户按 Alt+Enter 切过去）时不带这个标志。Blt 兜底模型不开撕裂；<br>4) 后缓冲带 `DXGI_USAGE_SHADER_INPUT` 并建 SRV（`D3DBackBufferSRView`），`blit` 以窗口为源时可以走缩放 / 跨格式的全屏四边形路径；窗口开 MSAA 时作为源先解析到后缓冲再用它的 SRV，作为目标时写 MSAA 颜色缓冲（写进后缓冲会被 Present 前的解析覆盖）；<br>5) `resizeRenderWindow`：先放掉 `setRenderTarget` 的状态备份、解绑 OM 与 PS 的 SRV、释放窗口全部缓冲并 `Flush`，再 `ResizeBuffers(0, 0, 0, UNKNOWN, SwapChainFlags)`（Flags 必须与创建时一致），按 `getMSAADesc()` 重建 MSAA 颜色缓冲和深度；`createRenderWindow` 中途失败时释放已建的缓冲，避免下一次 `ResizeBuffers` 因残留引用失败。 |
| **历史验证** | D3D11Renderer / D3D11RendererEditor Debug 编译通过。12-ShadowApp（4x）日志为「FLIP_DISCARD, 2 buffers, MSAA 4x (offscreen + resolve), vsync 0, tearing 1」，画面与边缘正常；19-PostProcessingApp 临时打开 `resizable`，最大化再还原，两次都按新尺寸正常渲染、没有拉伸或黑屏；23-HDRApp 打开 vsync 时为「vsync 1, tearing 0」，Bloom 与色调映射正常（中间 RT blit 到 MSAA 窗口）；临时把窗口 MSAA 改为 1x 跑 12-ShadowApp，「MSAA 1x (none)」，画面逐帧更新（Flip 模型 Present 后会解绑后缓冲，引擎每帧重新 `setRenderTarget`，没有问题）。以上运行 D3D11 debug layer 均无消息，日志无 error / warning，正常退出。 |
| **待做** | sRGB 后缓冲：D3D11 侧只需让 `D3DRTView` 用 `B8G8R8A8_UNORM_SRGB` 视图格式（MSAA 时离屏缓冲直接建成 sRGB），但 `RenderWindowDesc` 没有对应开关，需要各后端一起加（GL 要选 sRGB 像素格式并对默认帧缓冲打开 `GL_FRAMEBUFFER_SRGB`），随后续 sRGB 输出一起做；以窗口为源的 blit 缩放路径、独占全屏、`FLIP_SEQUENTIAL` / `DISCARD` 兜底分支本机没有跑到；HDR 输出（`R10G10B10A2` / `R16G16B16A16_FLOAT` 交换链 + `IDXGISwapChain3::SetColorSpace1`）不在本条范围 |
| **原状** | `createRenderWindow` 使用 `DXGI_SWAP_EFFECT_DISCARD` + `BufferCount = 1`（`T3DD3D11Context.cpp:540-543`），`BufferUsage` 只有 `RENDER_TARGET_OUTPUT`（:539） |
| **原影响** | 1) 比 Flip 模型多一次合成拷贝，延迟更高；Win10+ 推荐用 `FLIP_DISCARD`，HDR 输出与可变刷新率（`ALLOW_TEARING`）也只在 Flip 模型下可用； 2) 后缓冲不能作 SRV，`blit` 以窗口为源时只能直接拷贝（`T3DD3D11Context.cpp:5653` 的注释） |
| **原目标** | 改为 `DXGI_SWAP_EFFECT_FLIP_DISCARD` + `BufferCount >= 2`，Present 支持 `DXGI_PRESENT_ALLOW_TEARING`。**注意**：Flip 模型不允许 MSAA 后缓冲，也不允许 `_SRGB` 交换链格式。当前窗口自带 MSAA 的路径要改成「MSAA 离屏 RT → Resolve 到后缓冲」，sRGB 改用 RTV 视图格式（见 G-02）。`resizeRenderWindow` 的 `ResizeBuffers` 参数要同步调整 |
| **涉及** | D3D11 后端；窗口 MSAA 的语义变化会影响 `RenderWindowDesc` 的使用方 |

---

## 4. P2：零散补齐

> G-10～G-14 均已有主路径。双源混合单颜色输出约束已在 G-21 补齐，blit 状态隔离与提交时子资源快照已在 G-23 补齐，动态 CB 写入能力前置校验已在 G-13 补齐；blit 格式与多 mip 限制已在 G-25 补齐。

### G-10 混合常量因子与双源混合

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ D3D11 / GL4 双源混合、单颜色输出校验（G-21）与混合常量已有运行记录；SampleMask 未做 |
| **实现** | 1) `BlendFactor` 末尾追加 `kSrcAlphaSaturate`、`kBlendConstant` / `kOneMinusBlendConstant`、`kSrc1Color` / `kOneMinusSrc1Color` / `kSrc1Alpha` / `kOneMinusSrc1Alpha`。枚举按名字序列化，追加不影响已有资源。常量因子叫 `kBlendConstant` 而不是上面写的 `kBlendFactor`，和 `setBlendConstant` 对应；<br>2) 按推荐方案，混合常量走 `RHIContext::setBlendConstant(const ColorRGBA &)`，不放进 `BlendDesc`：同一个 `BlendState` 可以配不同的常量逐次绘制。常量是上下文状态，设置后一直有效，`setBlendState`、`setRenderTarget`、`reset` 都不改变它，初始值为 (0, 0, 0, 0)。基类默认是空操作，Console / Null 上下文不用实现；<br>3) 能力位 `RHICapabilities::supportsDualSourceBlend`，`checkBlendDesc` 按各后端的交集校验：用到 `kSrc1`* 时后端必须支持，且只能出现在 RT 0 上（D3D11 与 GL 的双源混合都只有一个输出槽；只检查启用了混合的 RT，`IndependentBlendEnable` 为 false 时只看 RT 0）。各后端在 `createBlendState` 入口校验，不通过时打 error 并返回 nullptr；之后对这个混合状态调用 `setBlendState` 返回 `T3D_ERR_INVALID_PARAM`（D3D11、GL4、GLES3 以前会对空的 RHI 对象解引用）。校验不放在 `BlendState::onLoad`：`scc` 和编辑器用的离线 Console 上下文不声明任何能力，但仍要能编译带双源混合的 shader；<br>4) D3D11：补齐映射；Alpha 槽位不接受 `*_COLOR` 因子，`createBlendState` 的 Alpha 槽位把它们换成对应的 `*_ALPHA`。混合常量存在上下文里，`setBlendState` 与 `reset` 恢复状态时都带上它；`setBlendConstant` 用 `OMGetBlendState` 取当前混合状态和 sample mask 后重新设置。双源混合要求 FL 10.0+；<br>5) GL4：`glBlendColor`，`GL_SRC1_COLOR` 等因子（GL 3.3 core 起都有），双源混合恒为支持；<br>6) GLES3：`glBlendColor`；双源因子要 `GL_EXT_blend_func_extended`，按扩展填能力位，头文件缺的 `GL_*_SRC1_*_EXT` 枚举值自行定义；<br>7) Vulkan：管线动态状态加 `VK_DYNAMIC_STATE_BLEND_CONSTANTS`，每次 draw 前 `vkCmdSetBlendConstants`；物理设备有 `dualSrcBlend` 时打开这个特性并据此填能力位。顺带修复：管线哈希以前不含 Alpha 的混合因子和运算，只有 Alpha 混合不同的两个状态会错用同一条管线；<br>8) Metal：映射到 `MTLBlendFactorBlendColor`、`MTLBlendFactorSource1Color` 等；混合常量在每个新建的 render encoder 上重新 `setBlendColorRed:green:blue:alpha:`，能力位为 true；<br>9) `ShaderCrossCompiler` 的 shaderlab `Blend` 指令新增 `BlendConstant`、`OneMinusBlendConstant`、`Src1Color`、`OneMinusSrc1Color`、`Src1Alpha`、`OneMinusSrc1Alpha` 六个关键字。`SLParserLex.cpp` 用 win_flex 2.6.4 重新生成（先用 HEAD 的 `.l` 生成，与仓库里的文件逐字节一致，确认版本相同）。顺带修复三个既有问题：`SrcAlphaSaturate` 被映射成 `kZero`；Alpha 的 `BlendOp` 没有传到 `BlendOpAlpha`；`BlendEnable` 从来没有置位，`Blend` 指令实际不生效（`Tiny3DStandard` ForwardAdd 的 `Blend One One` 靠渲染管线强制叠加才正确，`Test.shader` 的 `Blend DstColor One` 没有效果）。现在 RGB 与 Alpha 都是 `One, Zero` 且运算都是 Add 时不开混合，其余情况打开。只影响之后用 `scc` 编译的 shader（编辑器打开工程时现编译；Sample 入库的 `.tshader` 要重新烘焙才会变）。 |
| **历史验证** | T3DCore、D3D11Renderer、GL4Renderer、VKRenderer、ShaderCrossCompiler 与 28-OITApp、27-SoftParticleApp、12-ShadowApp Debug 编译通过，无新增警告。新建 `28-OITApp` 初版（见 7.3）：D3D11 与 GL4 上彩色玻璃窗按通道透光，红玻璃后的白墙变红、绿篱几乎变黑，绿玻璃后的绿篱保持明亮，透明玻璃后的天空和石柱保持原色，两个后端画面一致；展柜玻璃随相机距离淡出淡入，日志里的混合常量依次为 0.500（3.6 m）→ 0.478（2.84 m）→ 0.152（2.18 m）→ 0.000（≤ 1.64 m）→ 0.147 → 0.500，截图与之一致，没有跳变。日志无 error / warning，D3D11 debug layer 无消息。shaderlab：在 Console 上下文里校验还放在 `onLoad` 时，`Blend One Src1Color` 触发了「不支持双源混合」，说明关键字已解析并翻译成 `kSrc1Color`；完整的烘焙流程本机跑不通（见待做）。27-SoftParticleApp、12-ShadowApp 在 D3D11 与 GL4 上无回归。**注意**：`RHIContext` 新增了虚函数，所有 Sample 和插件都要重新编译，旧的 exe 会因虚表错位在启动时崩溃。 |
| **待做** | SampleMask 未做（D3D11 仍固定为 `0xFFFFFFFF`，跨后端要对应 `glSampleMaski` 和 Vulkan 管线的 `pSampleMask`）；Vulkan 只编译、未运行验证，GLES3 与 Metal 本机未编译；shaderlab 里 HLSL 的 `SV_Target1` 经 SPIR-V 交叉编译成 GLSL `layout(index = 1)` / MSL `[[color(0), index(1)]]` 这一段未验证：本机 `scc` 对内置的 `Skybox-Cubemap.shader` 也跑不通（HLSL 目标在 `D3DReflect` 处失败，GLSL 目标在片元变体编译完后访问冲突退出），撤掉本条对 `ShaderCrossCompiler` 的改动后现象相同，属于既有问题，另行排查（双源混合的单颜色输出限制已在 G-21 中于 `setBlendState` 与 `render*` 两处补齐校验） |
| **原状** | `BlendFactor`（`T3DRenderConstant.h:95`）只有 10 个基础因子，没有 `kBlendFactor` / `kOneMinusBlendFactor`、`kSrcAlphaSaturate`、`kSrc1Color` / `kSrc1Alpha`（双源混合）。D3D11 的 `setBlendState` 把 blend factor 写死为 `nullptr`、sample mask 写死为 `-1`（`T3DD3D11Context.cpp:1925`） |
| **原影响** | 无法用常量系数做淡入淡出与过渡混合；双源混合常用于次表面散射近似与某些 OIT 方案 |
| **原目标** | 扩 `BlendFactor`；`BlendDesc` 增加 `BlendConstant` 与 `SampleMask`，或者 `RHIContext` 增加 `setBlendConstant`。后者更接近 Vulkan 的动态状态，推荐后者 |
| **涉及** | 引擎枚举、全部后端、`ShaderCrossCompiler` 的 shaderlab `Blend` 指令解析 |

### G-11 PS 阶段 UAV 绑定

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11、GL4 运行验证；GLES3 本机未编译；Vulkan / Metal 不支持，能力位为 false） |
| **实现** | 1) `RHIContext::setPSUnorderedAccessBuffers(startSlot, buffers, initialCounts, subresources)`，参数与 `setCSUnorderedAccessBuffers` 一致。基类默认实现打「不支持」并返回错误，Console / Null 上下文不用实现。能力位 `RHICapabilities::supportsPixelShaderUnorderedAccess`；<br>2) 槽位规则按 D3D11 统一：PS 的 UAV 与颜色输出共用编号，起始槽不能小于当前渲染目标的颜色输出数（窗口算 1 个，渲染纹理按 `getNumOfRenderTextures()`）。新增 `RHICapabilities::getColorOutputCount` 与 `checkPSUnorderedAccessBuffers`，在入口统一校验数组长度、槽位范围、`kGPUUnorderedAccess` 标志和与颜色输出的冲突，不通过返回 `T3D_ERR_INVALID_PARAM`；<br>3) 绑定是上下文状态，跨 `setRenderTarget` 保留。之后切到颜色输出更多的渲染目标时，D3D11 与 GL4 把与新颜色输出冲突的 UAV 解绑并打 error。`reset` 解绑全部 PS UAV；<br>4) `uavBarrier` 的语义扩到 PS：传空列表时同时覆盖 CS 与 PS 的 UAV；传具体列表时只要其中有 PS 上绑着的资源，就对 PS 生效；<br>5) D3D11：上下文记录 PS UAV 表（持有引用）和当前 RTV 数。所有设置 OM 的地方（两种 `setRenderTarget`、`resetRenderTarget`、窗口改变大小、blit、状态备份 / 恢复）都改走 `bindOutputMerger`：有能力位时总是用 `OMSetRenderTargetsAndUnorderedAccessViews` 把 RTV 与 UAV 一起提交。原因是普通的 `OMSetRenderTargets` 不会动编号大于等于 RTV 数的 UAV，旧 UAV 会残留。末尾的空 RTV 会去掉，UAV 起始槽就是 RTV 数。`setPSUnorderedAccessBuffers` 用 `D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL` 只改 UAV。初始计数只对这次调用新绑的槽位生效，其余传 -1 保持计数器。`uavBarrier` 先把 PS UAV 全部解绑再重新绑定，由驱动在中间插入依赖。释放渲染纹理时，若它带 UAV 就清空 PS UAV 表，避免持有已释放的视图。需要 FL 11.0；<br>6) GL4：image unit 与 atomic counter 绑定点是全局的，CS 与 PS 各记一张表，原来 CS 的绑定逻辑抽成 `bindUnorderedAccessBuffers(isPS, ...)` 两边共用。解绑时如果 image unit 归另一阶段所有就跳过；一个阶段占用另一阶段的 image unit 时打 warning。图形程序里的 UAV 存储块（HLSLCross 生成的 SSBO）在 draw 时从 PS 表取缓冲，计算程序从 CS 表取。`uavBarrier` 仍然是全局的 `glMemoryBarrier`，PS 的 image 保持绑定。能力位要 GL 4.3；<br>7) GL4 顺带修两处：glslang 校验用的资源上限以前只按驱动值提高了计算阶段的 atomic counter / image 数量，片元阶段与 combined 上限仍是 glslang 的保守默认值，现在也按驱动的 `GL_MAX_FRAGMENT_ATOMIC_COUNTERS`、`GL_MAX_FRAGMENT_IMAGE_UNIFORMS`、`GL_MAX_COMBINED_`* 等值提高（只升不降）；std140 的 uniform block 即使没有任何阶段读取也是 active 的（stageMask 为 0），全屏三角形这类不读场景常量的程序以前每次 draw 都打「No pending UBO」warning，现在 stageMask 为 0 时不打；<br>8) GLES3：与 GL4 相同的共享绑定逻辑，PS 与 CS 各一张 image 表。能力位要求 ES 3.1 且 `GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS`、`GL_MAX_FRAGMENT_IMAGE_UNIFORMS` 都大于 0（很多移动 GPU 为 0）；<br>9) Vulkan / Metal：能力位为 false，调用返回「不支持」。 |
| **历史验证** | T3DCore、D3D11Renderer、GL4Renderer、VKRenderer 与 28-OITApp、20-ComputeApp、23-HDRApp、27-SoftParticleApp、24-SRGBApp Debug 编译通过。28-OITApp 加入旋转托盘上的逐像素链表 OIT（见 7.3）：D3D11 与 GL4 上托盘旋转时 7 只玻璃器皿前后关系始终正确，透过前面的杯子能看到后面杯子的颜色，吧台、酒瓶等不透明物体完整，两个后端画面一致。负面用例：在 u0（与唯一的颜色输出冲突）绑 PS UAV，两个后端都返回 `T3D_ERR_INVALID_PARAM` 并打出预期的 error，日志里没有其它 error / warning。回归：20-ComputeApp 两个后端 35 passed / 0 failed；24-SRGBApp 与之前结果一致（D3D11 8 passed，GL4 7 passed 1 skipped）；23-HDRApp、27-SoftParticleApp 两个后端画面正常、日志干净。20-ComputeApp 在 D3D11 上有 14 条 debug layer 的 SRV / RTV 冲突 warning，临时关掉能力位、走原来的 `OMSetRenderTargets` 对比，条数完全相同，只是函数名不同，属于用例本身的既有现象。**注意**：`RHIContext` 新增虚函数、`RHICapabilities` 新增字段，所有 Sample 和插件都要重新编译。 |
| **待做** | GLES3 本机未编译、未运行；Vulkan（fragment stage 的 storage buffer / storage image 描述符）与 Metal（fragment 函数的 device buffer / texture write）未实现；GL 的 image unit 是全局的，CS 与 PS 同时用同一个 unit 时后绑的生效，只打 warning；`uavBarrier` 在 D3D11 上靠解绑重绑实现，PS 上用到很多 UAV 时开销未评估；shaderlab / `scc` 路径下 PS 的 UAV 反射与绑定未验证（28-OITApp 直接用 HLSL / GLSL 源码） |
| **原状** | UAV 只能绑到 CS（`setCSUnorderedAccessBuffers`），没有 `OMSetRenderTargetsAndUnorderedAccessViews` |
| **原影响** | 逐像素链表 OIT、PS 中写 Append 缓冲收集可见性、GPU 拾取等技术做不了 |
| **原目标** | 增加 `setPSUnorderedAccessBuffers`。D3D11 的 PS UAV 与 RTV 共享槽位编号（UAV 起始槽不能小于 RTV 数量），需要在 `setRenderTarget` 时合并提交；`uavBarrier` 的语义也要覆盖 PS 槽 |
| **涉及** | RHI、全部后端 |

### G-12 UAV 清除

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11、GL4 上 28-OITApp 已跑；GLES 只清纹理；Vulkan 已实现清除，没有 UAV 绑定所以 OIT 用不上；Metal 不支持） |
| **实现** | 1) `RHIContext::clearUnorderedAccess(buffer, uint4)` 与 `clearUnorderedAccess(buffer, float4)`。基类在没有 UAV 时走 `T3D_RHI_UNSUPPORTED`。能力位 `supportsUnorderedAccessClear`。`checkClearUnorderedAccess` 统一校验：必须已创建 RHI 资源且带 `kGPUUnorderedAccess`；纹理不能是 MSAA、深度或压缩格式，并且能力表要有 UAV 位；整数格式只能用整数清除，浮点 / UNORM / SNORM 只能用浮点清除；原始和结构化缓冲只能用整数清除，字节数是 4 的倍数。纹理只清默认 UAV，也就是 mip 0 的全部层。隐藏计数器不在清除范围内，计数器仍靠绑定的 `initialCounts` 归零；<br>2) D3D11：`ClearUnorderedAccessViewUint` / `ClearUnorderedAccessViewFloat`，作用在默认 UAV 上。资源型 Cubemap 没有默认 UAV（Cube 渲染纹理走 `PixelBuffer2D`，可以清）。需要 FL 11.0；<br>3) GL4：纹理用 `glClearTexImage`（mip 0），缓冲用 `glClearNamedBufferData`，没有 DSA 时绑到 `GL_COPY_WRITE_BUFFER` 再 `glClearBufferData`。四个分量相同的原始缓冲按 `R32UI` 每 4 字节重复；分量不同时要求字节数是 16 的倍数，按 `RGBA32UI` 重复。两个入口都要有才把能力位置上（`glClearTexImage` 是 4.4）；<br>4) GLES3：运行时取 `glClearTexImageEXT`，取不到再试无后缀的 `glClearTexImage`。取到才报告能力位，并且只能清纹理。ES 没有 `glClearBufferData`，缓冲清除返回 `T3D_ERR_NOT_IMPLEMENT`；<br>5) Vulkan：图像先转到 `TRANSFER_DST`，`vkCmdClearColorImage` 只清 mip 0、全部层，再转回原来的布局（原来是 `UNDEFINED` 时落到 `SHADER_READ_ONLY`）。1D / 3D 没有布局跟踪，直接拒绝。缓冲用 `vkCmdFillBuffer`，只能重复一个 32 位值，所以四个分量必须相同；顶点 / 索引缓冲补了 `TRANSFER_DST`。render pass 内调用会报错。没有结构化缓冲；<br>6) Metal、Console、Null：不重写，走基类的「不支持」。 |
| **历史验证** | 28-OITApp Debug。D3D11 与 GL4 日志都是「Head pointers are cleared with clearUnorderedAccess」。D3D11 画面里托盘上的杯子边界清楚，转过后原位置没有拖影。GL4 是 4.5 Core，托盘连续转过一整圈（约 40 秒）没有 `GL Error`；唯一的 error 是故意在 u0 绑定 UAV，被拒绝。 |
| **待做** | GLES3、Vulkan、Metal 未运行；Vulkan 缓冲清除表达不了 16 字节模式；资源型 Cubemap 在 D3D11 上没有默认 UAV |
| **原状** | 没有 `ClearUnorderedAccessViewUint` / `ClearUnorderedAccessViewFloat` |
| **原影响** | 每帧清空计数器缓冲、直方图、体素网格要么写一个 CS，要么从 CPU 重新上传 |
| **原目标** | 增加 `clearUnorderedAccess(buffer, uint4 / float4)`。GL 用 `glClearBufferData` / `glClearTexImage`，Vulkan 用 `vkCmdFillBuffer` / `vkCmdClearColorImage` |
| **涉及** | RHI、全部后端 |

### G-13 常量缓冲范围绑定与动态写入

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已修复并验证（D3D11 / GL4 单线程与 RHI 线程双模式验证通过；blit 后 PS b0 范围恢复已在 G-23 修复；Vulkan 仅编译，GLES3 / Metal 已同步代码但本机未编译未运行） |
| **复查：已修复** | 1) `RHICapabilities::checkWriteBuffer()`（`T3DRHICapabilities.h/.cpp`）在入队前统一按资源类型、用途、CPU 写权限（`kCPUWrite`）、`discardWholeBuffer && dstOffset != 0`、无符号溢出安全越界（`dstOffset > total || DataSize > total - dstOffset`）及动态常量缓冲能力位判定：当 `resType == kConstantBuffer && Usage == kDynamic && !discardWholeBuffer && !supportsConstantBufferNoOverwrite` 时同步打 error 并明确返回 `T3D_ERR_NOT_IMPLEMENT`，不再把非法 `WRITE_NO_OVERWRITE` 放进命令流，也绝不把局部写改成全缓冲 `DISCARD`；<br>2) **全后端统一接入**：D3D11（`requireDynamicUsage = true`，且在主线程入队前按校验结果固化 `D3D11_MAP` 值并按值入队避免 RHI 线程重读可变能力位）、GL4、GLES3、Vulkan、Metal 的 `writeBuffer` 均接入 `mCapabilities.checkWriteBuffer(...)`；<br>3) **Core 防御补齐**：`RenderBuffer::writeData` 补齐 `buffer.Data == nullptr || DataSize == 0`、无符号溢出安全边界（按 `getGPUSizeInBytes()`）及 `ctx == nullptr` 判空保护，并在 `writeBuffer` 失败时直接返回 `0`、完整保留原 CPU 镜像；`OcclusionCuller::prepareRingConstantBuffer` 检查 `mRingCB->writeData` 返回值，写入不足时安全回退；`RHIContext` 新增仅允许向下禁用的测试接口 `setConstantBufferNoOverwriteDisabledForTesting(bool)`（首次调用快照硬件探测值，不强行开启硬件不支持的能力） |
| **验证（2026-12-25）** | - **编译通过（0 error）**：`T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererEditor`、`D3D11RendererConsole`、`GL4Renderer`、`GL4RendererEditor`、`GL4RendererConsole`、`VKRenderer`、`VKRendererEditor`、`VKRendererConsole`、`NullRenderer`、`NullRendererEditor`、`20-ComputeApp`、`26-OcclusionCullingApp`；<br>- **纯 RHI 契约验证（`20-ComputeApp` 新增 `K43_DynamicCBWriteCapabilityContract`）**：覆盖空指针 / `DataSize==0` / `kImmutable` / 缺少 `kCPUWrite` / D3D11 `kStatic` / `discard && dstOffset!=0` / 越界与 `size_t` 回绕溢出；禁用 `supportsConstantBufferNoOverwrite` 后验证整缓冲 DISCARD（含非零偏移范围绑定读回）、动态 CB 的非丢弃写入（offset 0、offset 16、offset 256、整缓冲大小及 `RenderBuffer::writeData` 默认 `false`）全部同步返回 `T3D_ERR_NOT_IMPLEMENT` / `0` 且 GPU 内容与 CPU 镜像均完整保留未被 DISCARD、DISCARD + 非零偏移返回 `T3D_ERR_INVALID_PARAM`、以及普通动态 VB / IB 在 offset 0 与非零偏移的 `NO_OVERWRITE` 写入零回归；恢复能力后验证 4 槽 256B 对齐环形写入与槽内 `+16` 字节局部写入及像素读回。**2×2 矩阵全绿**（K43 期间 D3D11 Debug Layer 与 GL4 Debug Context 均 0 新增 error / warning）：<br>  - **RHI 线程模式（`T3D_ENABLE_RHI_THREAD=1`）**：D3D11 `42 passed, 0 failed, 0 skipped`；OpenGL 4 `42 passed, 0 failed, 0 skipped`；<br>  - **单线程模式（`T3D_ENABLE_RHI_THREAD=0`）**：D3D11 `42 passed, 0 failed, 0 skipped`；OpenGL 4 `42 passed, 0 failed, 0 skipped`；<br>- **回归验证（RHI 线程模式）**：`26-OcclusionCullingApp --check-culling` 在 D3D11（`0 / 102` 坏帧）与 OpenGL 4（`0 / 107` 坏帧）均 0 error / 0 warning |
| **实现** | 1) **RHI 接口与能力位**：`T3DRenderConstant.h` 新增 `ConstantBufferRange { uint32_t offset; uint32_t size; }` 与 `ConstantBufferRanges`。`T3DRHIContext.h` 六个 `set*ConstantBuffers` 均增加默认参数 `const ConstantBufferRanges &ranges = ConstantBufferRanges()`（保持向后兼容），`writeBuffer` 增加默认参数 `size_t dstOffset = 0`，`RenderBuffer::writeData(offset, ...)` 透传 `offset` 到 `writeBuffer`（并修复 `RenderBuffer` 在 `MemoryType::kBoth` 且 `Data == nullptr` 时空指针 `memcpy` 的问题）。`T3DRHICapabilities.h` 新增 `supportsConstantBufferOffset`、`supportsConstantBufferNoOverwrite`、`constantBufferOffsetAlignment` 及统一校验函数 `checkConstantBufferRanges()`（检查 `ranges` 长度、能力位、偏移对齐、越界，D3D11.1 下要求偏移与大小为 256 字节对齐且单次视图不超过 65536 字节）与 `checkWriteBuffer()`（统一入队前校验线性缓冲类型、用途、`kCPUWrite`、范围溢出及动态 CB `NO_OVERWRITE` 能力）；<br>2) **D3D11**：`D3D11Context` 成员新增 `ID3D11DeviceContext1`*，初始化时 `QueryInterface` 获取，析构释放。`fillCapabilities` 通过 `D3D11_FEATURE_D3D11_OPTIONS` 查询 `ConstantBufferOffsetting` 与 `MapNoOverwriteOnDynamicConstantBuffer`，偏移绑定要求前者及 `ID3D11DeviceContext1`（对齐 256 字节），NO_OVERWRITE 单独取后者。`setConstantBuffers` 支持混合范围按连续区间拆分提交（默认 `{0,0}` 区间走 `*SSetConstantBuffers`，带偏移区间换算为 16 字节常量单位走 `*SSetConstantBuffers1`）；`backupRenderState` / `reset` 用 `*GetConstantBuffers1` / `*SetConstantBuffers1` 保存并恢复常量偏移。`writeBuffer` 接入 `checkWriteBuffer(..., true)` 并在主线程入队前固化 `D3D11_MAP` 类型后支持 `dstOffset` 写入；并修复 `createConstantBuffer` 对 `Data == nullptr` 无条件传 `&initData` 的问题；<br>3) **GL4 / GLES3**：`fillCapabilities` 查询 `GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT`，置位 `supportsConstantBufferOffset` 与 `supportsConstantBufferNoOverwrite`。`PendingUBO` 记录 `{offset, size, bufferSize}` 并参与脏检查；`bindPendingUniformBlocks` 对 `{0,0}` 走 `glBindBufferBase`，非默认范围走 `glBindBufferRange`。`writeBuffer` 接入 `checkWriteBuffer` 并支持 `dstOffset`；`discardWholeBuffer` 时以缓冲总容量 `totalBufferSize` 做 `glNamedBufferData(nullptr)`（避免缩小环形缓冲）；<br>4) **Vulkan / Metal / 其余后端**：Vulkan 查询 `minUniformBufferOffsetAlignment` 并在 `bindDescriptorSet` 设置 `VkDescriptorBufferInfo.offset/range`，`writeBuffer` 接入 `checkWriteBuffer` 后按 `dstOffset` 映射；Metal 设置 256 字节对齐并在 `bindConstantBuffers` 传 `ranges[i].offset`、`writeBuffer` 接入 `checkWriteBuffer` 后按 `dstOffset` 写入；Null 与三个 Console 上下文同步函数签名；`PassInstance` 传空范围。 |
| **历史验证** | `T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererConsole`、`GL4Renderer`、`GL4RendererConsole`、`VKRenderer`、`VKRendererConsole`、`NullRenderer`、`26-OcclusionCullingApp`、`20-ComputeApp` Debug 编译通过。迁移前的 `26-OcclusionCullingApp` 加入 `ObjectParams { gModel; gObjectColor; }` 环形动态 CB（4 帧轮换，`ringSlot == 0` 用 `DISCARD`，其余帧用 `NO_OVERWRITE`）按 256 字节对齐偏移同时绑定 VS/PS，并在同帧末尾做新旧路径 CPU 提交耗时对比（详见 §7.3 / §7.4）：D3D11（`CB offset 1 (align 256), CB no-overwrite 1`）与 GL4（`CB offset 1 (align 256), CB no-overwrite 1`）实机运行画面一致、颜色与位置无错乱或串色，穿帮检测 0 坏帧，内存泄漏 0，D3D11 Debug Layer 与 GL Debug Context 均无 error / warning。同帧 1521 物件对比：D3D11 `offset 22.680 ms` vs `legacy 47.685 ms`（**2.10x**，首次对比 `33.968 ms` vs `46.361 ms` 1.36x）；GL4 `offset 20.277 ms` vs `legacy 46.676 ms`（**2.30x**）。 |
| **待做** | Vulkan 仅编译通过未运行（`26-OcclusionCullingApp` 缺 SPIR-V）；GLES3 / Metal 本机未编译、未运行；材质系统（`PassInstance`）本身仍按全缓冲绑定，未启用子偏移分配器 |
| **原状** | 设备用 `D3D11CreateDevice`（`T3DD3D11Context.cpp:166`）创建，只用了 `ID3D11DeviceContext`，没有查询 `ID3D11DeviceContext1`，所以没有 `VSSetConstantBuffers1` 这类按偏移绑定的接口 |
| **原影响** | 每物体常量只能每个物体一个小 CB 或每次 `Map(WRITE_DISCARD)`，draw call 多时 CPU 开销偏高。不影响正确性 |
| **原目标** | 初始化时查询 `ID3D11DeviceContext1`（Win8+ / FL 11.1 可用），RHI 的 `set*ConstantBuffers` 增加可选的偏移 / 大小参数（16 个常量即 256 字节对齐），配合一个大的环形动态 CB 使用。GL 对应 `glBindBufferRange`，Vulkan 对应动态 UBO 偏移 |
| **涉及** | RHI（可选参数，保持向后兼容）、全部后端、材质系统的常量上传 |

### G-14 Cubemap 带缩放的 blit

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ D3D11 / GL4 Cube 缩放与跨格式主路径有读回记录，状态恢复与提交时子资源快照已在 G-23 修复；深度 / BC / 整数和多 mip 限制已在 G-25 落地 |
| **实现** | 1) **RHI 与 Core 子资源级 blit 接口（同时奠定 G-19 子资源拷贝底座）**：`T3DRHIContext.h` 4 个 `blit(...)` 重载与 `Texture::blitTo(...)`（`T3DTexture.h/.cpp`）末尾统一追加默认参数 `const TextureSubresource &srcSubresource = TextureSubresource(), const TextureSubresource &dstSubresource = TextureSubresource()`（完全向后兼容既有调用点，既支持整张 6 面 Cubemap 一次 blit，也支持指定任意 `mipLevel` 与单个 `arraySlice/face`）；<br>2) **主线程统一前置校验**：`RHICapabilities::checkBlitSubresources()`（`T3DRHICapabilities.h/.cpp`）在入队前同步校验空指针、`Usage::kImmutable` 目标、颜色/深度混拷、负偏移或尺寸、子资源越界（返回 `T3D_ERR_OUT_OF_BOUND`）、源/目标层数不匹配、同资源子资源重叠、以及缩放或跨格式要求目标可作 RT 且非同源，但默认附件仍在执行时重新读取，格式和状态限制见 G-23、G-25；<br>3) **D3D11 后端**：`setupBlitQuad()` 新增动态常量缓冲 `mBlitSubresourceCB`（`gFaceOrSlice`、`gCubeIndex`、`gSrcMip`）与 4 套采样像素着色器：`mBlitPS`（2D `SampleLevel`）、`mBlit2DArrayPS`（`Texture2DArray`）、`mBlitCubePS`（`TextureCube`，按 D3D11 标准面朝向将 2D UV 转 3D 采样方向并启用硬件无缝过滤）、`mBlitCubeArrayPS`（FL 10.1+ `ps_4_1`）；采样器改为 `CLAMP + LINEAR`，混合状态改为覆盖语义（`BlendEnable = FALSE`）；`resolveBlitEndpoint` 补齐 `TT_CUBE` / `TT_CUBE_ARRAY` SRV 与 `RenderTarget` 默认附件子资源回填；`doBlit` 扩展四级路径（整资源 `CopyResource` → 逐层 `CopySubresourceRegion(D3D11CalcSubresource)` → MSAA `ResolveSubresource` → 逐层全屏四边形缩放/跨格式绘制，通过 `getD3DRTView(buf, slice(dstSlice, dstMip))` 取单面/单级 mip RTV），并在 `blitRegion` 中保存/恢复 PS CB0 的缓冲对象（不含范围）与 SRV 0..7 且清理 RTV 冲突槽位避免 SRV/RTV hazard；<br>4) **GL4 后端**：`GL4RenderWindow::init` 开启 `GL_TEXTURE_CUBE_MAP_SEAMLESS`；`GL4Context::blit` 接入 `checkBlitSubresources`，`attachScratchFBO` 支持 `mipLevel`；`doBlit` 支持任意 mip 与单面/整张 6 面 Cube（同格式无缩放走 `glCopyImageSubData`，缩放或跨格式且涉及 Cube/Array/非0 mip 走 scratch FBO 逐面 `glBlitFramebuffer(..., GL_LINEAR)` 并校核 `glCheckFramebufferStatus`）；<br>5) **Vulkan / GLES3 / Metal / Console / Null**：Vulkan 补齐 `Texture/RT -> Texture` 的 `vkCmdBlitImage`（支持 mip、baseArrayLayer、layerCount、Cubemap，禁止在活跃 render pass 内调用）；GLES3 支持 `TT_CUBE` 与 `TextureSubresource` 的逐面 `glBlitFramebuffer`；Metal 支持子资源层/mip 拷贝并在缩放/跨格式时返回 `T3D_ERR_NOT_IMPLEMENT`；Null 与 3 个 Console 上下文同步签名；<br>6) **Core 引擎层顺带修复**：修复 `GameObject::frustumCulling` 未逐节点校验 `camera->getCullingMask() & go->getCameraMask()` 的历史遗漏，使反射探针相机按 `CullingMask` 剔除展品层真正生效，同时消除反射探针自拍造成的 SRV/RTV hazard。 |
| **历史验证** | `T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererConsole`、`GL4Renderer`、`GL4RendererConsole`、`VKRenderer`、`VKRendererConsole`、`NullRenderer`、`31-ReflectionProbeApp`、`29-TextureUpdateApp` Debug 编译零错误通过；新建独立可视化验证 Sample `31-ReflectionProbeApp`（见 §7.2 / §7.3，纯 Core 门面驱动、零直调 `RHIContext`）在 D3D11 与 GL4 实机运行并截图验收一致（汽车展厅四面主题墙、移动灯箱、旋转转台跑车、镀铬/拉丝铝/磨砂金/哑光白 4 座展品与实时探针倒影/漫反射环境光均正常无接缝），且第 3 帧补充读回与负向自检两后端均 `PASS=8, FAIL=0, SKIP=0`（6 面 64²→16² RGBA8 缩放、单面 face 4→face 2 64²→8² 不污染 face 0、6 面 RGBA8→RGBA16F 跨格式缩放、实时探针 16² 漫反射 6 面 RGB 两后端逐通道完全一致 `+X(101,119,138) -X(131,110,111) +Y(147,151,157) -Y(101,104,113) +Z(127,125,111) -Z(102,124,128)`），D3D11 Debug Layer 与 GL Debug Context 均 0 error / 0 warning；回归 `29-TextureUpdateApp`（D3D11 `18/18`、GL4 `17/17`）无回归。 |
| **待做** | Vulkan 仅编译通过未运行验证；GLES3 / Metal 本机未编译、未运行（Metal 缩放/跨格式 blit 尚需 render pass 路径） |
| **原状** | 已在 `D3D11-Renderer-Backend-todo.md`「待办」中登记：全屏四边形 `blit` 路径缺 Cube 采样 shader。`blit` 的三级降级（同尺寸拷贝 → Resolve → 全屏四边形）目前只覆盖 2D 源 |
| **原缺口** | Cube → Cube（可带缩放 / 跨格式）的拷贝路径；最好同时能选单个面或整张 Cube |
| **原影响** | IBL 预过滤后拷贝低分辨率漫反射环境图、反射探针降采样、Cube 面之间的缩放装配都做不了。`31-ReflectionProbeApp`（§7.3）的「环境光」检查点依赖本条 |
| **原目标** | 1) 全屏四边形路径增加 Cube 采样 shader（按面或按方向采样）； 2) 与 G-19 的子资源级拷贝一起设计：能指定源 / 目标的 mip 与层，避免只能整张拷贝； 3) GL / Vulkan / Metal 同步提供等价路径 |
| **涉及** | RHI `blit`、全部后端、`31-ReflectionProbeApp` |

---

## 4.1 2026-12-16 复查新增（G-15～G-20）

> 本组沿用初次登记编号；2026-12-24 新发现的跨条目问题在 §4.2 集中跟踪。

### G-15 CPU 纹理更新、区域与行距

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ D3D11 / GL4 常用格式及非紧凑行距已有验证；RGB24 上传 / 读回布局已在 G-25 转换。普通更新不代表任意流式 mip 均可安全采样 |
| **实现** | 1) **RHI 与上层接口**：`T3DRenderConstant.h` 新增 `TextureBox { x, y, z, width, height, depth; isFullSubresource(); }`（全 0 表示目标 mip / slice 的完整子资源）。`T3DRHIContext.h` 新增纯虚接口 `updateTexture(PixelBuffer *buffer, uint32_t mipLevel, uint32_t arraySlice, const TextureBox &box, const void *data, uint32_t rowPitch = 0, uint32_t depthPitch = 0)`，并明确 `writeBuffer` 仅支持线性缓冲，纹理必须走 `updateTexture()`；`PixelBuffer::update(...)` 与 `Texture::update(...)` 同步新增并转发到当前 `RHIContext::updateTexture`。 2) **Core 能力上收**（详见 [`Texture-Update-Core-And-Sample-Design-todo.md`](Texture-Update-Core-And-Sample-Design-todo.md)）：`Texture` / `TextureManager` 全部纹理类型（`Texture1D`/`Texture2D`/`Texture2DArray`/`Texture3D`/`Cubemap`/`CubemapArray`）统一透传 `Usage usage = Usage::kImmutable, uint32_t accMode = kCPUNone`，新增 `Texture::getUsage()` / `isUpdatable()` / `supportsPartialUpdate()` / `blitTo(...)` 与 `Agent::getRenderCapabilities()`，修复 `Texture3D` 像素缓冲创建与 1D/2D/3D 默认采样器补建；<br>3) **统一校验与数据打包**：`T3DRHICapabilities.h/.cpp` 新增 `TextureUpdateInfo`、`RHICapabilities::checkUpdateTexture()` 与 `packTextureUpdateData()`。统一拦截空指针、`Usage::kImmutable`、MSAA、深度/未知格式、`mipLevel`/`arraySlice` 越界、`TextureBox` 维度与边界越界、压缩纹理非 4×4 块对齐（起始坐标及非边界末尾必须为块大小整数倍）、以及 `rowPitch`/`depthPitch` 小于紧凑行/切片字节数的情况；并将调用方任意 `rowPitch`/`depthPitch` 源数据在入队前打包为紧凑拷贝缓冲，保证异步 RHI 线程安全；<br>4) **D3D11**：`writeBuffer` 显式拒绝 `kPixelBuffer1D/2D/3D/Cubemap`（返回 `T3D_ERR_D3D11_UNSUPPORTED_OPERATION`）。`updateTexture` 在 `Usage::kDynamic && (CPUAccess & kCPUWrite)` 且 `mipLevel != 0 \|\| arraySlice != 0 \|\| !isFullSubresource` 时直接拒绝（`Map(WRITE_DISCARD)` 语义限制）；在 RHI 线程分别处理：`D3D11_USAGE_DYNAMIC` / `STAGING` 走 `Map(WRITE_DISCARD / WRITE)` 并按 `mapped.RowPitch` 逐行、`mapped.DepthPitch` 逐片拷贝；`D3D11_USAGE_DEFAULT` 走 `UpdateSubresource`（整张传 `nullptr`，局部传块对齐 `D3D11_BOX`）；<br>5) **GL4**：`writeBuffer` 移除原纹理分支，改为拒绝纹理并返回 `T3D_ERR_GL4_UNSUPPORTED_OPERATION`；`updateTexture` 临时设置 `GL_UNPACK_ALIGNMENT = 1`，对非 immutable 且缺失对应 mip 存储的纹理先用 `glTexImage*` 分配，再按 target 上传：`GL_TEXTURE_1D/1D_ARRAY/2D/2D_ARRAY/3D/CUBE_MAP_ARRAY` 走 `glTextureSubImage*` / `glCompressedTextureSubImage*`，`GL_TEXTURE_CUBE_MAP` 走 `glTexSubImage2D` / `glCompressedTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + arraySlice, ...)`，必要时提升 `GL_TEXTURE_MAX_LEVEL`；<br>6) **Vulkan / GLES3 / Metal / Console / Null**：实际渲染后端与占位接口需分开统计。Vulkan 创建 host-visible staging buffer 并通过 `beginSingleTimeCommands()` + `TRANSFER_DST_OPTIMAL` barrier + `vkCmdCopyBufferToImage` 上传 2D/Array/Cubemap（render pass 内及 1D/3D 返回错误）；GLES3 用 `glTexSubImage2D/3D` 上传（带 BGRA R/B 交换，拒绝压缩纹理与非 Cube 数组）；Metal 调 `replaceRegion:mipmapLevel:slice:withBytes:bytesPerRow:bytesPerImage:`；D3D11 / GL4 Console 的 `updateTexture` 为成功空操作，Metal Console 返回不支持；不能计为 GPU 上传。 |
| **历史验证** | `T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererConsole`、`GL4Renderer`、`GL4RendererConsole`、`VKRenderer`、`VKRendererConsole`、`NullRenderer`、`06-TextureApp`、`24-SRGBApp`、`29-TextureUpdateApp`、`20-ComputeApp` Debug 编译通过。独立可视化验证 Sample `29-TextureUpdateApp`（见 §7.2 / §7.3，零直调 `RHIContext`）在 D3D11 与 GL4 实机运行并截图验收 6 个动态展台渲染一致，且启动第 2 帧引擎层自检全绿（D3D11 `PASS=18, FAIL=0, SKIP=0`；GL4 `PASS=17, FAIL=0, SKIP=0`）：覆盖 6 个展台（Booth 1 `kDynamic \| kCPUWrite` 61×37 `rowPitch=300` 经 `blitTo` 读回；Booth 2 `kStatic` 2D mip 0/1 局部 + 非紧凑 `rowPitch`；Booth 3 `kStatic` BC3 mip 0/1 块对齐局部；Booth 4 `Texture2DArray` 3 层多 mip；Booth 5 `Texture3D` 32×32×16 自定义 `rowPitch`/`depthPitch`；Booth 6 `Cubemap` face 4 mip 0 局部 + face 2 mip 1 整面）+ 读回冒烟（含 `kCPUNone` 拒绝与 consumed handle）+ 引擎层负向校验（`kImmutable`、`kDynamic` 局部盒、越界/过小 `rowPitch`、BC3 未对齐）均 `mismatched=0`。纯 RHI 负向契约（含 `writeBuffer` 拒绝 `PixelBuffer`）已归位 `20-ComputeApp` 的 `K37 texture update RHI contract`，D3D11 与 GL4 均 `36 passed, 0 failed, 0 skipped`；`06-TextureApp` 已还原为加载 `blocks.ttex` 显示立方体的最小示例并验证正常运行。 |
| **待做** | Vulkan 仅编译通过未运行验证（且暂未实现 1D/3D 纹理更新）；GLES3 与 Metal 本机未编译、未运行；上层系统（如 `T3DRmlRenderInterface` 动态纹理、字体图集、流式加载）尚未迁移至 `Texture::update()` |
| **原状** | `RHIContext::writeBuffer` 的 D3D11 实现对所有资源统一做 `Map(子资源 0)` + 一次 `memcpy`（`D3D11Context::writeBuffer`）。`T3DD3D11Mapping` 注释写明 `kStatic` 的 CPU 写应走 `UpdateSubresource`，但整个 D3D11 后端没有调用 `UpdateSubresource` |
| **缺少 / 问题** | 1) **不按 `RowPitch` 逐行拷贝**：宽度未按硬件行距对齐的动态纹理会错行； 2) 只能整张写 mip 0，不能更新子矩形、其它 mip 或数组层； 3) 要求目标是 `Usage::kDynamic`，`kStatic` 纹理写不进去； 4) 没有「纹理局部更新」专用接口 |
| **原影响** | 字体图集增量更新、纹理流式按 mip 上传、虚拟纹理页更新、RmlUi 动态纹理、程序化纹理局部刷新都不可靠或不可用 |
| **原目标** | 1) 新增 `updateTexture(PixelBuffer *, mip, slice, box, data, rowPitch[, depthPitch])`（或等价签名），明确语义为 CPU → GPU 局部写入； 2) D3D11：`kStatic` / `DEFAULT` 走 `UpdateSubresource`，`kDynamic` 走 `Map` 且**必须按 `RowPitch` 逐行拷贝**； 3) GL 用 `glTexSubImage`* / `glCompressedTexSubImage*`，Vulkan 走 staging + `vkCmdCopyBufferToImage`； 4) 现有 `writeBuffer` 对纹理路径：要么改为调用上述逻辑并处理行距，要么对纹理拒绝并引导走新接口，避免继续静默写错 |
| **涉及** | RHI、全部后端、动态 UI / 字体 / 流式加载上层 |

### G-16 按附件、Alpha 与矩形清屏

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11 / GL4 验证；空槽与非法附件组合校验已在 G-21 落地）。Core 验证在 `30-ClearColorMRTApp`，纯 RHI 契约在 `20-ComputeApp` K38 |
| **实现** | 1) **RHI 接口与类型**：`T3DRenderConstant.h` 新增 `ClearRect { int32_t x, y; uint32_t width, height; bool isEmpty() const; }`（像素坐标，左上角原点、Y 轴向下）。`T3DRHIContext.h/.cpp` 将 `clearColor(const ColorRGB &)` 升级为 `clearColor(const ColorRGBA &)`（利用 `ColorRGBA(const ColorRGB &)` 隐式构造，保留全部既有 `ColorRGB` 调用点零改动兼容且 alpha 默认 `1.0f`），并新增 `clearColor(uint32_t attachmentIndex, const ColorRGBA &color)`、`clearColor(const ColorArray &colors)`（基类默认逐槽转发）与 `clearColorRect(uint32_t attachmentIndex, const ColorRGBA &color, const ClearRect &rect)`（基类默认走 `T3D_RHI_UNSUPPORTED(supportsClearColorRect)`）；<br>2) **能力位与统一校验**：`T3DRHICapabilities.h/.cpp` 新增 `bool supportsClearColorRect` 及统一静态校验 `checkClearColorAttachment`（无当前 RT 返回 `T3D_OK`，已选附件缺失或无有效 RHI 资源返回 `T3D_ERR_INVALID_POINTER`、越界返回 `T3D_ERR_OUT_OF_BOUND`）、`checkClearColorArray`（超长返回 `T3D_ERR_OUT_OF_BOUND`）、`checkClearColorRect`（负起点返回 `T3D_ERR_INVALID_PARAM`，按附件所选 mip / 窗口尺寸裁剪，空矩形或完全出界时输出 0 尺寸且返回 `T3D_OK`）；<br>3) **D3D11**：`fillCapabilities()` 通过 `ID3D11DeviceContext1` + `D3D11_FEATURE_DATA_D3D11_OPTIONS::ClearView` 探测填充 `supportsClearColorRect`。`clearColor` 保留真实 `color.alpha()`，不再写死 `1.0f`，按附件 `TextureSubresource` 索引获取 RTV 并支持局部长度 `ColorArray`；按附件校验不允许空槽，绑定风险见 G-21；`clearColorRect` 通过 `ID3D11DeviceContext1::ClearView(rtv, clr, &d3dRect, 1)` 执行矩形清除；`setRenderTarget(nullptr)` 补齐判空防御转发 `resetRenderTarget()`。Console 后端同步签名；<br>4) **GL4 / GLES3**：`supportsClearColorRect = true`。升级 `ClearMaskGuard`：使用 `glGetBooleani_v(GL_COLOR_WRITEMASK, i, ...)` / `glColorMaski` 保存恢复全部 `T3D_MAX_RENDER_TARGET` 个颜色写掩码（兼容 `IndependentBlendEnable`），并支持临时开启/恢复 `GL_SCISSOR_TEST` 与 `glScissor`；按附件像素格式区分浮点/归一化（`glClearBufferfv`）与无符号整数（`glClearBufferuiv`），`clearColorRect` 按 `mRenderingToFBO` 自动处理 Y 轴翻转。GL4 Console 同步签名；<br>5) **Vulkan / Metal / Null**：Vulkan 将 `mClearColor` 扩为 `ColorRGBA mClearColors[T3D_MAX_RENDER_TARGET]`，保留真实 alpha 与整数/浮点 `VkClearColorValue` 区分，`clearColorAttachmentImpl` 修复原 `vkCmdClearColorImage` 写死 mip 0 / slice 0 的问题（改用 `TextureSubresource::resolve`），并在活跃 render pass 内走 `vkCmdClearAttachments`；Metal 将单附件清除状态扩展为 `T3D_MAX_RENDER_TARGET` 数组并保留真实 alpha；Vulkan / Metal 暂保持 `supportsClearColorRect = false`；Null 与 Vulkan Console 同步签名；<br>6) **Core 引擎层下沉（详见 [`ClearColor-Core-And-Sample-Design-todo.md`](ClearColor-Core-And-Sample-Design-todo.md)）**：`Camera` 的 `ClearColor` 升级为 `ColorRGBA`（既有 `ColorRGB` 调用零改动兼容，RTTR 与 `ImPropertyDrawer::drawColorRGBA` 原生支持）并新增 `AttachmentClearColors` 系列接口；`ForwardRenderPipeline::renderForward()` 接入按附件与带 Alpha 清屏（超长截断并打 warning）；`RenderTarget` 新增引擎级清屏门面 `clearColor` / `clearColorRect` / `clearDepthStencil`（Pass 外执行并 `ctx->reset()`）。 |
| **历史验证** | `T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererConsole`、`GL4Renderer`、`GL4RendererConsole`、`VKRenderer`、`VKRendererConsole`、`NullRenderer`、`28-OITApp`、`20-ComputeApp`、`TinyEditor`、`23-HDRApp`、`29-TextureUpdateApp` Debug 编译通过。双层验证闭环：① 纯 RHI 底层状态交互（`IndependentBlend ColorMask=0 + setScissorRect` 穿透）与负向契约归位 `20-ComputeApp` **`K38 clearColor RHI contract`**，D3D11 与 GL4 均 `37 passed, 0 failed, 0 skipped`；② 原 `28-OITApp` 的 23 项 Core 自检已拆至 [`30-ClearColorMRTApp`](samples/ClearColorMRTApp-Core-Migration-todo.md)，当前验证分工见 §7.2～§7.4。 |
| **待做** | Vulkan 与 Metal 的 `clearColorRect`；Vulkan 运行验证；GLES3 / Metal 本机编译与运行验证 |
| **原状** | `clearColor` 参数是 `ColorRGB`；D3D11 实现写死 `clr[3] = 1.0f`，并对所有颜色附件使用同一个颜色（`D3D11Context::clearColor`） |
| **原缺口** | 1) 带 Alpha 的清除色（`ColorRGBA`）； 2) 按颜色附件分别指定清除值； 3)（可选）按矩形清除（D3D11.1 `ClearView`） |
| **原影响** | G-Buffer 各附件要清成不同默认值、OIT 累积缓冲要清成 alpha 0、UI 合成要透明背景，都做不了 |
| **原目标** | 1) 增加按附件的 `clearColor(index, ColorRGBA)`，或一次传入颜色数组；保留现有整目标清除作为便捷重载； 2) 各后端跟进；D3D11 可顺带评估 `ClearView` 做矩形清除 |
| **涉及** | RHI、全部后端、延迟 / OIT / UI 合成路径 |

### G-17 设备丢失检测与上报

| 项目 | 内容 |
|---|---|
| **状态** | ⚠️ D3D11 / GL4 检测与 Core 首次上报、主线程分发均已实现，GL4 重置通知能力判断与共享上下文策略一致性已修复（2026-12-31 经 D3D11 / GL4 单线程与 RHI 线程双模式验证）；真实受控环境 TDR 重置待专项验证，在线重建另立专题 |
| **实现** | 1) **统一错误码、类型与能力位**：`T3DErrorDef.h` 新增 `T3D_ERR_RENDER_DEVICE_LOST`；`T3DRenderConstant.h` 新增 `DeviceLostReason`（`kNone` / `kUnknown` / `kDeviceHung` / `kDeviceRemoved` / `kDeviceReset` / `kDriverInternal` / `kInvalidCall` / `kOutOfMemory` / `kContextLost`）、`getDeviceLostReasonName()` 与 `DeviceLostInfo { reason, nativeCode, backend, operation, message }`；`T3DRHICapabilities.h` 新增 `bool supportsDeviceLostDetection`；<br>2) **RHI 线程安全上报与幂等消费**：`T3DRHIContext.h/.cpp` 新增原子状态 `mDeviceLost`、`mDeviceLostPending` 与互斥保护 `mDeviceLostInfo`，暴露 `isDeviceLost()`、`getDeviceLostInfo()`、`virtual TResult checkDeviceLost()`、`consumePendingDeviceLost()` 与受保护的 `reportDeviceLost()`（幂等保留首次第一现场根因，`kNone` 自动归一化为 `kUnknown`，统一输出含十六进制 `nativeCode` 与可读原因的 `T3D_LOG_ERROR`）；<br>3) **Core 引擎层主线程安全点分发**：`Agent`（`T3DAgent.h/.cpp`）新增 `isDeviceLost()`、`getDeviceLostInfo()`、`checkDeviceLost()`、`addDeviceLostCallback()`、`removeDeviceLostCallback()`（快照遍历，支持在回调内安全注销）、`setExitOnDeviceLost(bool)`（默认 `true`）与 `requestExit()`。在 `Agent::renderOneFrame()` 入口短路跳过后续渲染与 `swapBuffers()`，并在 `Agent::endFrame()` 的 `waitRHIBatch()` 完成后（RHI 线程空闲的主线程安全点）调用 `dispatchPendingDeviceLost()` 触发回调，若策略开启则干净置 `mIsRunning = false` 退出主循环；<br>4) **D3D11 后端**：`fillCapabilities()` 置 `supportsDeviceLostDetection = true`；覆写 `checkDeviceLost()` 主动轮询线程安全的 `ID3D11Device::GetDeviceRemovedReason()`；实现 `handleDeviceError(HRESULT, const char *)`，识别 `DXGI_ERROR_DEVICE_HUNG` / `DEVICE_REMOVED` / `DEVICE_RESET` / `DRIVER_INTERNAL_ERROR` / `INVALID_CALL` / `E_OUTOFMEMORY` 等映射为可读原因并上报。接入 `swapBackBuffer`（区分 `T3D_ERR_RENDER_DEVICE_LOST` 与普通 `T3D_ERR_D3D11_PRESENT`）、`resizeRenderWindow`、`createRenderWindow`、`buildRenderTextureResources`、各类 Buffer/Texture 创建、`Map`（`unmap` / `writeBuffer` / `updateTexture` / `blitRegion`）与 `pollQueries`（`GetData`），已丢失时短路避免刷屏；<br>5) **GL4 重置通知策略与能力判断修复（2026-12-31）**：`T3DGL4PrerequisitesBase.h` 补齐 `WGL_ARB_create_context_robustness` 常量（`WGL_CONTEXT_RESET_NOTIFICATION_STRATEGY_ARB` / `WGL_LOSE_CONTEXT_ON_RESET_ARB` / `WGL_NO_RESET_NOTIFICATION_ARB`）；`T3DGL4ContextBase.cpp` 精确按空格 token 核对 WGL 扩展 `WGL_ARB_create_context_robustness`，支持时以 `WGL_LOSE_CONTEXT_ON_RESET_ARB` 创建 Core Profile 4.5 dummy 上下文（失败时明确打 warning 回退基础 Core Profile / legacy 并降级）；`fillCapabilities()` 补齐 GL 4.5 核心 `glGetGraphicsResetStatus` 加载并真实查询 `GL_RESET_NOTIFICATION_STRATEGY`，仅在「存在查询入口 && 查询无 GL 错误 && 策略 == `GL_LOSE_CONTEXT_ON_RESET`」时置 `supportsDeviceLostDetection = true`，否则明确降级为 `false` 并输出诊断日志；`T3DGL4RenderWindow.cpp` 创建共享窗口上下文时严格沿用 dummy 的通知策略，并在窗口上下文 `MakeCurrent` 后调用 `syncWindowResetNotificationStrategy("window")` 复核实际策略与一致性（任何回退或不一致均单调降级为 `false`）；`T3DGL4Context.cpp` 的 `checkGraphicsResetStatus()` 增加 `!mCapabilities.supportsDeviceLostDetection` 门控并改用标准 `GL_*_CONTEXT_RESET` 枚举宏；`ImGuiImplTiny3D.cpp` 同步设置 `SDL_GL_CONTEXT_RESET_NOTIFICATION` 确保 Editor multi-viewport 共享子上下文策略一致；<br>6) **其它后端对齐**：Vulkan 置能力位并在 `vkWaitForFences` / `vkAcquireNextImageKHR` / `vkQueueSubmit` / `vkQueuePresentKHR` / `vkQueueWaitIdle` 监测 `VK_ERROR_DEVICE_LOST`；GLES3 置能力位并在 `eglSwapBuffers` 监测 `EGL_CONTEXT_LOST`；Metal 置能力位并在 `endRender` 通过析构安全 `CallbackGuard` 挂 `addCompletedHandler` 监测 `MTLCommandBufferStatusError` 致命错误；Null / Console 保持 `false`。 |
| **验证（2026-12-31）** | 编译通过（VS2019 x64 Debug，0 error）：`T3DCore`、`T3DCoreEditor`、`GL4Renderer`、`GL4RendererEditor`、`GL4RendererConsole`、`D3D11Renderer`、`D3D11RendererEditor`、`TinyEditor`、`ImGuiTiny3D`、`ComputeApp`。GL4 实机日志确认（RTX 5060 / 4.5.0 NVIDIA 596.49）：检测到 `WGL_ARB_create_context_robustness`，dummy 与 window 共享上下文均以 `WGL_LOSE_CONTEXT_ON_RESET_ARB` 创建且实测 `GL_RESET_NOTIFICATION_STRATEGY = GL_LOSE_CONTEXT_ON_RESET (0x8252)` 一致。`20-ComputeApp` 强化 **`K39 device lost detection RHI contract`**（新增普通 API 错误不误报校验、4 线程并发竞争无撕裂校验并明确声明测试边界）：**2×2 全矩阵全绿**——RHI 线程模式（`T3D_ENABLE_RHI_THREAD=1`）D3D11 / GL4 均 `42 passed, 0 failed, 0 skipped`；单线程模式（`T3D_ENABLE_RHI_THREAD=0`）D3D11 / GL4 均 `42 passed, 0 failed, 0 skipped`；GL4 回归 `29-TextureUpdateApp` `PASS=17, FAIL=0, SKIP=0`。 |
| **未验证 / 剩余限制** | 受控环境真实 TDR / 驱动重置触发未在本机日常会话中执行；真实设备丢失后的设备与全部 GPU 资源在线重建留待后续单独专题；Linux（GLX）传统 `glXCreateContext` 路径下会自动按 `GL_NO_RESET_NOTIFICATION` 降级，未在本机编译验证；Vulkan 仅编译通过未实机运行；GLES3 与 Metal 本机未编译未运行 |
| **原状** | `Present` 失败时只返回 `T3D_ERR_D3D11_PRESENT`；代码中没有 `GetDeviceRemovedReason`，也没有处理 `DXGI_ERROR_DEVICE_REMOVED` / `DEVICE_RESET` |
| **原影响** | 驱动更新、TDR、拔外接显卡之后，引擎只会持续报错或黑屏，无法区分「普通 Present 失败」与「设备已失效」 |
| **原目标** | 1) 在 `Present` / 关键 API 失败时调用 `GetDeviceRemovedReason`，把 HRESULT 与可读原因打到日志； 2) 通过引擎事件或回调通知上层（至少能干净退出或提示重启）； 3) 完整的设备与资源重建可后续单独做，本条先做到「可检测、可上报」 |
| **涉及** | D3D11 后端为主；其它后端按各自的 device lost / context loss 语义对齐能力位或事件 |

### G-18 Reversed-Z 与裁剪深度约定

| 项目 | 内容 |
|---|---|
| **状态** | ✅ 已实现（D3D11、GL4 编译并实机可视化 + 读回验证通过，阴影 / 软粒子 / 天空盒 / 20-ComputeApp 回归全过；Vulkan / Null 与各 Console 后端已编译；GLES3 / Metal 已实现但本机未编译） |
| **实现** | 1) **Math 层直接 `[0, 1]` 与 Reversed-Z 投影矩阵**：`T3DMatrix4.h/.inl` 在保留既有 `[-1, 1]` 投影函数不变的前提下，新增 `perspectiveZeroToOne_LH/RH`、`perspectiveReversedZ_LH/RH`（`near→1, far→0`，支持 `zFar >= +INF` 无限远平面）、`orthographicZeroToOne_LH/RH`、`orthographicReversedZ_LH/RH`，直接构造 `[0, 1]` 深度投影，彻底规避先算 `[-1, 1]` 再乘 remap 矩阵造成的远平面浮点精度相消；<br>2) **Core / RHI / Camera / Frustum / Pipeline / OcclusionCuller 统一约定**：`T3DRenderConstant.h` 新增 `reverseCompareFunction(CompareFunction)`（`kLess↔kGreater`、`kLessEqual↔kGreaterEqual`）；`RHICapabilities` 新增 `supportsReversedZ`；`RHIContext` 扩展 `setViewProjectionTransform(viewMat, projMat, bool projDepthZeroToOne = false)`（默认 `false` 向后兼容），并新增 `usesZeroToOneDepth()`、`isReversedZActive()`、`setReversedZActive(bool)`；`RenderSettings` 新增 `useReversedZ`（默认 `false`），`Camera` 新增反射属性 `UseReversedZ`、`isReversedZActive()`（后端不支持时首次打 warning 并安全退化为 Standard-Z）、`isProjectionDepthZeroToOne()`、`getEffectiveClearDepth()`（Standard-Z 返回 `mClearDepth`，Reversed-Z 返回 `1.0 - mClearDepth`），以及 `chooseDepthFormat()`（Reversed-Z 窗口相机中间 RT 优先选用浮点深度 `D32_FLOAT_S8X24_UINT` / `D32_FLOAT`，切换时自动重建中间 RT）；`FrustumBound::update()` 按 `isProjectionDepthZeroToOne()` / `isReversedZActive()` 正确提取 Near/Far 裁剪平面；`ForwardRenderPipeline` 在 `renderShadowMap` 强制 Standard-Z 保持方向光阴影零回归，在 `renderForward` 按相机 Reversed-Z 状态设置清屏深度、在 `setupRenderState`/`setupForwardAddRenderState` 自动反转深度比较函数与非零 DepthBias/SlopeScaledDepthBias/DepthBiasClamp、适配 PPLL OIT Build/Resolve（新增升序排序 `mOITResolveReversedZPS`）与 WireframeOverlay，并在 `tiny3d_ProjectionParams.zw` 写入 `(reversedZ ? 1 : 0, farNdcZ)`；`OcclusionCuller` 补齐 `kGreaterEqual`/`kGreater` 状态分支；`Skybox-Cubemap.shader`（与 `Tiny3DShaderVariables.cginc`）、`27-SoftParticleApp`（线性化深度公式 `n*f / (n + raw*(f-n))`）与 `20-ComputeApp`（`ndcZ` 按 `usesZeroToOneDepth()` 判定）同步适配；<br>3) **全后端统一 `[0, 1]` 深度与 `glClipControl`**：**D3D11** / **Vulkan** / **Metal** 原生 `[0, 1]`，置 `mClipDepthZeroToOne = true`、`supportsReversedZ = true`，并在 `setViewProjectionTransform` 中当 `projDepthZeroToOne == true` 时直传 `projMat` 不再乘深度重映射矩阵；**GL4**（`T3DGL4ContextBase` + `T3DGL4RenderWindow`）检测 GL 4.5 核心或 `GL_ARB_clip_control` 后调用 `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)`（保持 `GL_LOWER_LEFT` 完整兼容现有 FBO Y 翻转、CullFace、Viewport/Scissor、ShadowMap 与 UI），置 `mClipDepthZeroToOne = true`、`supportsReversedZ = true`，`getDepthRemapMatrix()` 返回 `IDENTITY`，`T3DGL4Context::setViewProjectionTransform` 完整覆盖 `mClipDepthZeroToOne × projDepthZeroToOne` 四种组合；**GLES3** 探测 `GL_EXT_clip_control` / `glClipControlEXT`，可用时调用 `glClipControlEXT(GL_LOWER_LEFT_EXT, GL_ZERO_TO_ONE_EXT)` 并置 `supportsReversedZ = true`；**Null** 与各 **Console** 后端同步签名；<br>4) **独立可视化验证 Sample & 回归**：新建 `source/Samples/33-ReversedZApp`（高空海峡大桥与远山航空观测站，全 Core 门面驱动，主相机 `near=0.05m / far=50000m` 1,000,000:1 超大近远比，观测站高架双联实时望远巨幕同帧对比左屏 Standard-Z D24 vs 右屏 Reversed-Z D32F 瞄准 3.5km 空港跑道与摩天大楼幕墙）。D3D11 与 GL4 实机运行截图验收画面一致，9 项数学/视锥/GPU 读回自检均 `PASS=9, FAIL=0, SKIP=0`（3500m 处相距 0.20m 双板读回：Reversed-Z `green=576/576, redBleed=0` vs Standard-Z D24 `green=0, redBleed=576`）。`12-ShadowApp`、`25-PointLightShadowApp`、`27-SoftParticleApp`、`16-SkyboxApp` 在 D3D11 与 GL4 上截图对比零回归；`20-ComputeApp` D3D11 / GL4 均 `38 passed, 0 failed, 0 skipped`。详见 §7.3 `33-ReversedZApp` 与 §7.4 |
| **原状** | `ForwardRenderPipeline` 固定 `clearDepth(1.0f)`，材质默认 `DepthFunc` 为 `kLess` / `kLessEqual`。D3D11 / Vulkan 使用 [0, 1] 深度；GL4 / GLES3 保持 [-1, 1]，且未接 `glClipControl` 把裁剪空间改成 [0, 1] |
| **原影响** | 大场景远平面深度精度不足；无法在各后端用同一套「清 0 + Greater」的 Reversed-Z 约定 |
| **原目标** | 1) RHI / 相机约定「是否使用 Reversed-Z」； 2) GL4 / GLES3 在支持时调用 `glClipControl(GL_UPPER_LEFT 或 GL_LOWER_LEFT, GL_ZERO_TO_ONE)`（注意与现有 FBO Y 翻转的交互）； 3) 管线按开关选择 clear 值与默认深度比较函数；投影矩阵近远平面对调 |
| **涉及** | RHI、全部后端、`ForwardRenderPipeline` / Camera、深度相关后处理 |

### G-19 子资源级纹理拷贝与 Min / Max 归约采样器

| 项目 | 内容 |
|---|---|
| **状态** | ✅ D3D11 / GL4 的 `copyTexture` 与硬件 Min/Max 有实机及读回记录；Vulkan / GLES3 / Metal 各有限制，按后端单列。Null / Console 仅接口对齐，不计 GPU 验收 |
| **实现** | 1) **Core & RHI 契约**：`T3DRenderConstant.h` 新增 `TENUM() enum class SamplerReductionMode : uint32_t { kStandard = 0, kMin, kMax }`；`SamplerDesc` 在 `MaxLOD` 与 `IsComparison` 之间新增反射属性 `ReductionMode`（规避结构体 padding 污染 CRC32），`SamplerState::inferDescFromName` 支持 `minreduction`/`maxreduction` 等命名推导，`SamplerState::onLoad()` 修正为按 `mRHIResource != nullptr` 返回状态，`ShaderVariantInstance` 在创建失败时保留默认采样器；`RHICapabilities` 新增 `supportsSamplerMinMax`、`checkSamplerDesc(...)`（拦截不支持硬件 Min/Max 以及 `IsComparison + kMin/kMax` 互斥）与 `struct TextureCopyInfo` + `static TResult checkCopyTexture(...)`（统一校验空指针、`Usage::kImmutable`、格式/维度/采样数一致、子资源范围、同资源同子资源重叠、`TextureBox` 与 `dstX/Y/Z` 边界、BC 4×4 块对齐、MSAA/深度整子资源约束）；`RHIContext` 新增纯虚 `copyTexture(src, dst, srcSubresource, dstSubresource, srcBox, dstX, dstY, dstZ)`；Core 门面新增 `Texture::applySamplerDesc(const SamplerDesc &)`（失败保留原采样器）、`Texture::copyTo(...)` 与 `PixelBuffer::copyTo(...)`；<br>2) **各后端路径**：**D3D11**（Window/Editor）通过 `FL >= 11.1` + `D3D11_FEATURE_D3D11_OPTIONS1::MinMaxFiltering` 探测 `supportsSamplerMinMax`，映射 `D3D11_FILTER_MINIMUM_*` / `D3D11_FILTER_MAXIMUM_*`，并在 `setSamplers` 补空指针保护，`copyTexture` 走 `CopyResource` / `CopySubresourceRegion`（含压缩块对齐）；**GL4**（Window/Editor）通过 `GLAD_GL_ARB_texture_filter_minmax \|\| GLAD_GL_EXT_texture_filter_minmax` 设置 `supportsSamplerMinMax`，设置 `GL_TEXTURE_REDUCTION_MODE_ARB`（`GL_MIN`/`GL_MAX`），`copyTexture` 走 `glCopyImageSubData`；**Vulkan**（Window/Editor）按需启用 `VK_EXT_SAMPLER_FILTER_MINMAX_EXTENSION_NAME` 并挂 `VkSamplerReductionModeCreateInfoEXT`，`copyTexture` 走 `vkCmdCopyImage` + 布局转换屏障；**GLES3** 探测 `GL_EXT_texture_filter_minmax` 并支持 `GL_TEXTURE_REDUCTION_MODE_EXT (0x9366)`，`copyTexture` 支持非压缩单采样 2D/Cube（scratch FBO `glBlitFramebuffer(..., GL_NEAREST)`），其余明确返回 `T3D_ERR_GLES3_UNSUPPORTED_OPERATION`；**Metal** 置 `supportsSamplerMinMax = false` 并在 `createSamplerState` 统一拒绝，`copyTexture` 走 `MTLBlitCommandEncoder::copyFromTexture`；**Null / Console** 只计接口对齐。D3D11、GL4、Vulkan 的 `*ConsoleContext::copyTexture` 直接返回 `T3D_OK`，Metal Console 返回不支持，不代表真实拷贝；<br>3) **独立可视化验证 Sample**：新建 `source/Samples/32-HiZOcclusionApp`（黄昏海港与集装箱货场，全 Core 门面驱动、含不支持硬件 Min/Max 时 4-tap SW 降级路径），D3D11 与 GL4 实机运行截图验收画面像素级一致，第 3 帧触发/第 5 帧读回 23 项正向与负向契约自检均 `PASS=23, FAIL=0, SKIP=0`（硬件 `kMin`/`kMax` 4×4→2×2 精确浮点值误差 `0.00000`，场景 Hi-Z `mip 2` 不变式 `minZ <= maxZ` 零违例且双后端 `edgeTexels=428, peakSpread=0.752` 一致，2D 局部盒 / 3 级 mip 链 / 2D↔2DArray 同资源跨 slice / Cubemap 单面→2D / BC3 4×4 块对齐局部盒全部 `mismatched=0`，6 项负向拒绝全命中）。详见 §7.3 `32-HiZOcclusionApp` 与 §7.4 |
| **原状** | 1) `blit` 只有 `Vector3` 偏移，选不了 mip / 层；D3D11 的 `CopySubresourceRegion` 路径固定子资源 0； 2) `SamplerDesc` 只有普通过滤与 comparison，没有 Min / Max 归约模式 |
| **原缺口** | 1) 指定源 / 目标 `TextureSubresource`（及可选 box）的 GPU 拷贝； 2) `FilterOptions` 或独立字段表达 Min / Max reduction（D3D11：`D3D11_FILTER_MINIMUM_`* / `MAXIMUM_*`，需 FL 11.1+ 且驱动支持） |
| **原影响** | IBL / Cube 单面或单级 mip 装配、纹理数组装配不方便；Hi-Z 金字塔单次采样取最小深度做不了（只能用 Compute 读 UAV 凑） |
| **原目标** | 1) `blit` / `copyTexture` 增加子资源参数，与 G-03 / G-14 共用 `TextureSubresource`； 2) `SamplerDesc` 增加归约模式 + `RHICapabilities` 能力位；不支持时创建采样器失败并打 error； 3) D3D11 查 `D3D11_FEATURE_D3D11_OPTIONS` / 格式支持后再填能力位 |
| **涉及** | RHI、全部后端、Hi-Z / IBL / CSM 图集类上层 |

### G-20 保守光栅化、多视口及其它零散能力

| 项目 | 内容 |
|---|---|
| **状态** | ❌ 缺失（多项打包；可拆开实现） |
| **保守光栅化** | `RasterizerDesc::Conservative` 未接入。核对 `ID3D11Device3`、`D3D11_RASTERIZER_DESC2` 及 `CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2)` 返回的 `ConservativeRasterizationTier`。不支持时应拒绝，不静默忽略 |
| **多视口 / 裁剪矩形** | 只有单个 `setViewport` / `setScissorRect`，缺少多视口与 `SV_ViewportArrayIndex` 路径 |
| **流式纹理** | 缺少 `SetResourceMinLOD` 等驻留范围控制；还需定义跳级上传时如何避免读取未初始化的中间 mip |
| **typed UAV load** | `TYPED_UNORDERED_ACCESS_VIEW` 不等于支持类型化读取；需按格式查询 `D3D11_FORMAT_SUPPORT2_UAV_TYPED_LOAD` |
| **其它** | 深度格式读回、独立于 `DepthStencilDesc` 的动态 `StencilRef`、`IDXGIAdapter3::QueryVideoMemoryInfo` 显存预算 |
| **影响** | 体素化 / GPU 光栅剔除、阴影图集、纹理流式、精确的 UAV 能力判断、编辑器深度工具、模板复用、显存管理 |
| **要做** | 按需拆成独立提交；每项都要有能力位或明确的失败路径，禁止静默忽略（尤其是 Conservative） |
| **涉及** | RHI、D3D11 为主，其它后端按能力对齐或报告不支持 |

---

## 4.2 2026-12-24 复查：组合使用与资源生命周期（G-21～G-27）

以下为候选工作，未开始实施。每条列出可以从代码确认的行为和仍需验证的结果。G-13、G-17 的独立问题及验收条件直接写在原条目，避免重复跟踪。

### G-21 MRT 附件布局与绑定校验（P0）

**✅ 已实现（D3D11 / GL4 在 RHI 线程模式下实机验证；Vulkan 编译通过未运行；GLES3 / Metal 本机未编译未运行）。关联 G-03 / G-06 / G-10 / G-16。**

- **策略决策（空槽与边界）**：明确**拒绝空槽（不支持稀疏 MRT）**。颜色附件 `[0, numColors)` 必须连续非空；允许 `0` 个颜色附件配有效深度附件作为合法 depth-only RT；`0` 色 + `0` 深的空 RT 在 `setRenderTarget` 提交前明确拒绝。
- **实现**：
  1. `T3DRenderConstant.h`：修复 `TextureSubresource::resolve` 中 `mipLevel + mipCount` / `firstSlice + sliceCount` 的 `uint32_t` 回绕溢出；
  2. `T3DRenderTarget.h/.cpp`：`RenderTarget::create(const RenderTextures &, RenderTexture *)` 写入固定数组前校验 `size() > T3D_MAX_RENDER_TARGET` 与空槽（`nullptr`），非法时打 error 并返回 `nullptr`；protected 列表构造防御性钳制上界；`setColorSubresource` 改为返回 `TResult` 并校验 `index < mNumOfTextures && index < T3D_MAX_RENDER_TARGET`，越界不写数组并返回 `T3D_ERR_OUT_OF_BOUND`；`getRenderTexture` / `getColorSubresource` / `hasSubresources` 统一做越界保护；
  3. `T3DRHICapabilities.h/.cpp`：新增能力字段 `uint32_t maxColorAttachments` 与统一校验 `checkRenderTarget`、`usesDualSourceBlend`、`checkDualSourceBlendRenderTarget`。`checkRenderTarget` 在写入/提交前校验：窗口外挂深度资源有效性/2D RT/深度格式与格式能力位/子资源范围（`mipCount <= 1`、`sliceCount == 1`）/所选 mip 尺寸及 MSAA 采样数与质量匹配；纹理 RT 颜色数上限（`T3D_MAX_RENDER_TARGET` 与 `maxColorAttachments`）、拒绝 0 色 0 深空 RT、放行 depth-only、逐附件非空与 RHI 资源有效、颜色/深度格式用途与格式能力位、子资源 `mipCount <= 1` 及 mip/slice 范围、分层渲染能力，以及多附件间所选 mip 尺寸、MSAA 采样数与质量、层数一致；
  4. **后端接入**：D3D11（`FL 10.0+ -> 8 / FL 9.3 -> 4 / 更低 -> 1`）、GL4（`min(GL_MAX_COLOR_ATTACHMENTS, GL_MAX_DRAW_BUFFERS, T3D_MAX_RENDER_TARGET)`）、GLES3、Vulkan 在 `fillCapabilities` 填充 `maxColorAttachments`，在 `setRenderTarget` 入口同步调用 `checkRenderTarget`（失败时直接返回、不修改 `mCurrentRenderTarget` 且不入队命令，保护已有绑定），并在 `setBlendState` 与各 `render*` 绘制入口双层校验双源混合单颜色输出限制（`mCurrentBlendUsesDualSource` / `mCurrentBlendDesc`，`reset()` 归零）；Metal 同步填充 `maxColorAttachments`（保留既有 macOS `CaseDepthMsaa` 附件拒绝计数测试契约）。
- **验证（2026-12-24，工作区未提交改动，VS2019 x64 Debug，`T3D_ENABLE_RHI_THREAD=1` RHI 线程模式）**：
  - 编译通过（0 error）：`T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererEditor`、`GL4Renderer`、`GL4RendererEditor`、`VKRenderer`、`VKRendererEditor`、`20-ComputeApp`、`30-ClearColorMRTApp`、`28-OITApp`、`25-PointLightShadowApp`；
  - 纯 RHI 契约验证（`20-ComputeApp` 新增 **`K40 MRT attachment validation RHI contract`**，并同步修正 `K19` 窗口外挂深度 MSAA Quality）：覆盖 `0/1/8/9` 颜色附件、空槽、越界下标、空 RT、颜色/深度用途错配、非法 mip/slice（含 `mipCount > 1` 与 `uint32_t` 回绕）、尺寸/层数/MSAA 采样数与质量不匹配、非法 `setRenderTarget` 不破坏已有绑定（哨兵绿屏读回）、合法 depth-only / Cube 单面 / `mip1(16×16)+depth(16×16)` / 8-MRT 批量清屏读回 / 4× MSAA 同质、双源混合单颜色输出限制（先绑 MRT 再 `setBlendState` 拒绝；先设双源再切 MRT 直接 `render` 拒绝，换回普通 BlendState 后绘制成功）。**D3D11 与 GL4 均 `39 passed, 0 failed, 0 skipped`**，K40 期间 D3D11 Debug Layer 与 GL4 Debug Context 无新增错误/警告；
  - 回归验证（D3D11 与 GL4）：`30-ClearColorMRTApp` 均 `PASS=23, FAIL=0, SKIP=0`；`28-OITApp` 均 `0 error / 0 warning`；`25-PointLightShadowApp` distance cube face `+X` mip 0 / mip 2 读回均 `[PASS]` 且 `0 error / 0 warning`；
  - **未验证 / 剩余限制**：单线程模式（`T3D_ENABLE_RHI_THREAD=0`）未单独构建实测；Vulkan 仅编译通过未实机运行；GLES3 与 Metal 本机未编译未运行；Metal 的 `setRenderTarget` 暂未切换至 `checkRenderTarget` 以免改变 macOS `CaseDepthMsaa` 计数语义。

### G-22 纹理创建失败传播与 resize 回滚（P0）

**✅ 已实现（D3D11 / GL4 单线程与 RHI 线程双模式实机验证；Vulkan 仅编译；GLES3 / Metal 本机未编译）。关联 G-01 / G-03 / G-04。**

- **实现（Core 层失败传播、异步状态机与缓存失效）**：
  - `RHIResource` 新增原子创建状态机 `CreationState { kReady, kPending, kFailed }` 与 `mCreationError`，以及 `ResourceCreationFailure` 诊断结构；`RHIContext` 新增线程安全异步失败上报/消费接口 `reportResourceCreationFailure` / `consumeResourceCreationFailures` / `getResourceCreationFailureCount`；`RenderResource` 提供 `hasValidRHIResource()`、`isRHIResourceFailed()` 等便捷查询；
  - `PixelBuffer1D/2D/3D/Cubemap::onLoad()` 检查活动 `RHIContext` 非空并返回 `mRHIResource != nullptr && !mRHIResource->isFailed()`；`Texture1D/2D/3D::onCreate/onLoad`、`Cubemap::createCubePixelBuffer`、`RenderTexture::onCreate/onLoad` 在底层 `loadPixelBuffer*` / `loadRenderTexture` 失败时传播 `T3D_ERR_RES_LOAD_FAILED`，不再静默返回 `T3D_OK`；
  - `Texture` 覆写 `Resource::isInvalidated()`（已加载但底层 RHI 资源缺失或处于 `kFailed`）；修复 `ResourceManager::removeCache` 未擦除 `mResToUUIDMap` 的悬垂指针映射，新增 `purgeInvalidatedResources()`，`createResource` / `load` 命中 `isInvalidated()` 时自动卸载并驱逐缓存支持同名重试，`getResource` 不返回已失效资源；`RenderBufferManager::loadBuffer` 命中 `!hasValidRHIResource()` 时自动驱逐重建；
  - `RHICapabilities` 新增通用 `checkTextureLayout()`（尺寸 > 0、Cube 正方形与 6 的倍数且禁 MSAA、非 2D/多 mip 禁 MSAA、1D/2D/3D/Cube mip 级数不超过完整链），并将 `checkGenerateMips` / `checkRenderTarget` / `checkClearUnorderedAccess` / `checkUpdateTexture` / `checkClearColorAttachment` / `checkBlitSubresources` / `checkCopyTexture` 全部升级为 `!hasValidRHIResource()` 拦截异步失败资源；
  - `RenderTexture` 增加 `mAutoMipmaps` 标记（三个构造重载在入参 `mipmaps == 0` 时保留自动完整链意图并随 `clone()` 拷贝）；`resize(width, height)` 在 `mAutoMipmaps == true` 时按新尺寸重算完整 mip 链，显式 mip 数超限时采用明确拒绝策略返回 `T3D_ERR_INVALID_PARAM` 并保持原描述与 GPU 资源不变；底层 `resizeRenderTexture` 失败时精确回滚 `mDesc`（含 `width / height / mipmaps`）；
  - `NullRenderer` 补齐 `NullPixelBuffer3D` / `NullPixelBufferCubemap` 及 `createRenderTexture` / `createPixelBuffer*` 占位返回，保障离线工具不受失败传播影响。
- **实现（后端校验、异步隔离与事务性 resize 回滚）**：
  - **D3D11**：`createRenderTexture` / `createPixelBuffer1D/2D/3D/Cubemap` 补齐 `checkTextureLayout`、检查 `ENQUEUE_UNIQUE_COMMAND` 返回值与 `isFailed()`、维护 `kPending → kReady / kFailed` 并在失败路径完整清理半成品 COM 对象（含 UAV 失败路径）与上报失败通知；`buildRenderTextureResources` 改按 `PixelBuffer2DDesc` 值快照构建；`resizeRenderTexture` 复用创建阶段完整校验、改为临时对象事务性 build-then-swap（并在 RHI 线程运行时 `syncRHIThread()` 回传真实结果），`setPixelBuffers` / `allocReadbackRequest` 拦截已失败资源；
  - **GL4**：新增 Debug/Release 均生效的 `drainGLErrors()` / `collectGLError()`；`createRenderTexture` / `createPixelBuffer1D/2D/3D/Cubemap` 补齐 `checkTextureLayout`、按值快照 `desc` 消除 RHI 线程读取已卸载 `Texture::mDesc` 悬垂指针的 UAF 缺陷、检查 GL 错误与 FBO 完整性并清理半成品上报失败；`resizeRenderTexture` 复用创建校验并改为事务性 build-then-swap + `syncRHIThread()`；`bindPixelBuffers` / `allocReadbackRequest` 拦截已失败资源；
  - **Vulkan / GLES3 / Metal 对齐**：Vulkan `resizeRenderTexture` 改为返回 `T3D_ERR_NOT_IMPLEMENT`（不再假成功脏改 `mDesc`）并补齐 `checkTextureLayout`；GLES3 对齐 `drainGLES3Errors` / `collectGLES3Error`、`desc` 值快照、`CreationState` 与事务性 `resizeRenderTexture`；Metal 已有完整创建校验且 `resizeRenderTexture` 沿用基类返回 `T3D_ERR_NOT_IMPLEMENT`。
- **验证（2026-12-25）**：
  - 编译通过（0 error）：`T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererEditor`、`D3D11RendererConsole`、`GL4Renderer`、`GL4RendererEditor`、`GL4RendererConsole`、`NullRenderer`、`NullRendererEditor`、`VKRenderer`、`20-ComputeApp`、`29-TextureUpdateApp`、`25-PointLightShadowApp`；
  - 纯 RHI 契约验证（`20-ComputeApp` 新增 **`K41_TextureCreationAndResizeContract`**，并同步修正 `K37` 遗漏 `Usage::kImmutable` 初始数据的问题）：覆盖非正方形 Cube、非 6 倍数 CubeArray、1D/2D/3D/RT 超长 mip 链的同步拒绝与同名重试；`65536×65536` 超大尺寸触发真实后端失败（单线程直接返回 `nullptr` + 无缓存 + 失败通知 + 同名重试；RHI 线程入队 `kPending → sync → kFailed / isInvalidated()` + 失败通知 + `getResource` 屏蔽 + `setRenderTarget / generateMips / updateTexture / map / setPSPixelBuffers / resize` 全链路拒绝 + 同名自动驱逐缓存重试并渲染读回）；自动完整 mip 链 `1024² → 256² → 1024²`（维度重载与 2D 重载均验证 `11 → 9 → 11` 级并实测底级 mip 8 / mip 10 生成与读回）；显式 `mipmaps = 5` 的 `32²` RT 缩小至 `8²` 拒绝且同尺寸重复调用不提前返回、`16²` 成功；Cube RT 非正方形 `resize(32,16)` 与真实后端失败 `resize(65536,65536)` 事务性回滚（原尺寸、原 GPU 像素内容、原 SRV 缩放 blit、原 RTV 继续绘制全部像素级读回验证通过，同尺寸重试仍拒绝，随后 `resize(32,32)` 成功渲染读回）。**2×2 矩阵全绿**：
    - **RHI 线程模式（`T3D_ENABLE_RHI_THREAD=1`）**：D3D11 `40 passed, 0 failed, 0 skipped`；OpenGL 4 `40 passed, 0 failed, 0 skipped`；
    - **单线程模式（`T3D_ENABLE_RHI_THREAD=0`）**：D3D11 `40 passed, 0 failed, 0 skipped`；OpenGL 4 `40 passed, 0 failed, 0 skipped`；
  - 回归验证（RHI 线程模式，D3D11 与 GL4）：`29-TextureUpdateApp` D3D11 `PASS=18, FAIL=0, SKIP=0` / GL4 `PASS=17, FAIL=0, SKIP=0`；`25-PointLightShadowApp` D3D11 与 GL4 Cube mip 0 / mip 2 读回均 `[PASS]`；
  - **未验证 / 剩余限制**：Vulkan 仅编译通过未实机运行；GLES3 与 Metal 本机未编译未运行；非纹理类资源（如 VB/IB/CB/StructuredBuffer）的异步失败传播未在本条范围扩展。

### G-23 blit 状态隔离与提交时子资源快照（P0）

**✅ 已修复并验证（D3D11 / GL4 单线程与 RHI 线程双模式均通过；GLES3 已同步代码但本机未编译未运行；Vulkan / Metal 均未涉及可变 RT 附件默认态重读）。关联 G-03 / G-07 / G-11 / G-13 / G-14。**

- **原问题**：`D3D11Context::blitRegion` 仅保存 1 个 RTV 并用 `bindOutputMerger(1, …)` 恢复（丢失 MRT），PS b0 仅用 `PSGet/SetConstantBuffers` 恢复（丢失非零首常量与范围长度），未隔离 GS / HS / DS、条件渲染谓词、全阶段冲突 SRV 与冲突 CS/PS UAV；D3D11 / GL4 / GLES3 在入队 `blit` 时未固化 `checkBlitSubresources` 解析出的默认附件子资源，执行线程 `resolveBlitEndpoint(RenderTarget*, …)` 重读可变附件选择，导致连续换面/换 mip 时校验与执行错位。
- **实现（Core 提交时子资源快照）**：
  - `RHICapabilities::checkBlitSubresources`（`T3DRHICapabilities.h/.cpp`）末尾追加可选输出参数 `TextureSubresource *outEffectiveSrcSub = nullptr, TextureSubresource *outEffectiveDstSub = nullptr`，校验通过时输出主线程解析后的有效子资源快照（保留解析后仍为全零 `{0,0,0,0}` 的整资源默认语义，不破坏 `CopyResource` 快速路径）；
  - **D3D11 / GL4 / GLES3**：4 个 `blit(...)` 重载在入队前捕获 `effSrcSub` / `effDstSub` 并按值入队，`resolveBlitEndpoint(RenderTarget*, …)` 移除 `TextureSubresource &` 写回参数，执行线程严格以入队快照为准，绝不再读取可变的 `RenderTarget::getColorSubresource(0)` / `getDepthStencilSubresource()`；D3D11 同步补齐无颜色附件 RT 时回退深度附件，与 `checkBlitSubresources` / GL4 对齐。
- **实现（D3D11 blit 状态隔离与恢复约定）**：
  - **谓词隔离**：新增 RAII 守卫 `ScopedD3D11BlitPredicationGuard`（`GetPredication` 保存 → 非空时临时 `SetPredication(nullptr, FALSE)` → 析构原样恢复），覆盖 4 个 `blit` 路径（`CopyResource` / `CopySubresourceRegion` / `ResolveSubresource` / `blitRegion`）且不修改引擎状态缓存 `mCurrentPredicate`，约定内部 `blit` 始终无条件执行并在结束后保持原条件渲染谓词继续生效；
  - **OM（全部 8 个 RTV + DSV + PS UAV）**：`blitRegion` 用 `OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, pCurRTVs, &pCurDSV)` 保存全部 8 槽 RTV；blit 期间直接调用 `OMSetRenderTargets(1, &pD3DRTView, pD3DDSView)` 仅在设备侧临时挂起 PS UAV，不改动上下文缓存 `mBoundPSUAVs` / `mBoundPSUAVCount`；退出时先摘除 PS `t0`，再调用 `bindOutputMerger(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, pCurRTVs, pCurDSV)` 完整恢复全部 RTV、DSV、`mBoundRTVCount` 及 `mBoundPSUAVs`（配合 `keepUAVCounts()` 保持隐藏计数器）；
  - **PS CB b0 范围**：当 `mD3DDeviceContext1 != nullptr && mCapabilities.supportsConstantBufferOffset` 时用 `PSGetConstantBuffers1` / `PSSetConstantBuffers1` 精确保存并恢复 `FirstConstant` 与 `NumConstants`（缓冲为空或 `NumConstants == 0` 时退回 `PSSetConstantBuffers`）；
  - **全图形着色器阶段与多视口**：保存并恢复 VS / PS / GS / HS / DS 及其 `ClassInstances`，blit 期间仅对非空 GS / HS / DS 置空；视口按 `D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE` 保存并按实际返回数量恢复；
  - **全阶段冲突 SRV 与冲突 CS UAV**：扫描 VS / PS / GS / HS / DS / CS 全部 128 个 SRV 槽位（始终保存并暂清 PS `t0`，对所有阶段中指向目标 `pDstRes` 的冲突 SRV 记录后暂清），并扫描 `0 .. min(maxUnorderedAccessSlots, D3D11_1_UAV_SLOT_COUNT)` 的 CS UAV 槽位（凡指向 `pDstRes` 或 `pSrcRes` 的槽位暂清，退出时在摘除 PS `t0` 且恢复 OM 后以 `kKeepUAVCounter` 还原），与上下文缓存 `mBoundCSUAVs` 保持一致，全程消除 D3D11 Debug Layer SRV/RTV/UAV hazard 警告。
- **实现（GL4 blit 状态隔离加固）**：
  - `GL4Context::doBlit` 新增临时挂起并恢复活动条件渲染谓词（`mCurrentPredicate` 非空时 `glEndConditionalRender()` → 退出时 `glBeginConditionalRender(..., GL_QUERY_WAIT)`）、临时关闭并恢复 `GL_SCISSOR_TEST`，且当目标 FBO 复用当前绑定离屏 FBO（`dst.fbo == prevFBO`）时强制经 scratch FBO 执行，防止 `glDrawBuffer(GL_COLOR_ATTACHMENT0)` 破坏原 MRT FBO 的 `glDrawBuffers` 状态。
- **验证（2026-12-25）**：
  - 编译通过（0 error）：`T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererEditor`、`GL4Renderer`、`GL4RendererEditor`、`VKRenderer`、`20-ComputeApp`、`31-ReflectionProbeApp`；
  - 纯 RHI 契约验证（`20-ComputeApp` 新增 **`K42_BlitStateIsolationAndSubresourceSnapshot`**）：
    1. 3-MRT + 非零偏移（256B 对齐）PS b0 + 缩放/跨格式 blit（`RGBA16F 32×32 → RGBA8 16×16`，含独立目标 1a 与直接 blit 到当前绑定 MRT attachment 0 的 1b）后不重绑直接绘制，逐附件读回并核对 3 组常量；
    2. GS 隔离（1 顶点扩全屏三角形）+ 跨阶段/高槽位冲突 SRV（VS `t0`、PS `t0`、PS `t9`）在 blit 期间暂清且 blit 后不重绑直接绘制核对颜色；
    3. PS UAV `u1` 保留 + 指向 blit 目标的冲突 CS UAV `u0` 暂清，blit 后不重绑直接绘制并 `dispatch` 验证两路 UAV 均完整恢复；
    4. 假谓词（0 样本通过 `kBinaryOcclusion`）下缩放 blit 与直接拷贝 blit 均不被跳过，且 blit 后原谓词继续正确跳过被遮挡绘制；
    5. 提交时子资源快照：目标 RT 连续提交 Cube face 0 / face 1 后立刻改 face 2 / face 5 mip 1、源 RT 连续换面、以及解析后仍为全零 `{0,0,0,0}` 的 6 面 Cube 快照后立刻改单面 `slice(3)`，核对各面像素且未选面与未选 mip 严格不被污染；
    - **2×2 矩阵全绿**：
      - **RHI 线程模式（`T3D_ENABLE_RHI_THREAD=1`）**：D3D11 `41 passed, 0 failed, 0 skipped`；OpenGL 4 `41 passed, 0 failed, 0 skipped`；
      - **单线程模式（`T3D_ENABLE_RHI_THREAD=0`）**：D3D11 `41 passed, 0 failed, 0 skipped`；OpenGL 4 `41 passed, 0 failed, 0 skipped`；
    - **Debug Layer / GL Debug 审计**：K42 期间 D3D11 Debug Layer 与 GL4 Debug Context 均 **0 新增 error / 0 新增 warning**；
  - 回归验证（RHI 线程模式）：`31-ReflectionProbeApp` 在 D3D11 与 GL4 均 `PASS=8, FAIL=0, SKIP=0`，6 面均值逐通道一致且 0 新增警告；
  - **未验证 / 剩余限制**：GLES3 代码已同步但本机未编译未运行；HS / DS 在 `blitRegion` 中已按与 GS 同等模式保存/置空/恢复，未在 K42 中额外构造曲面细分着色器组合用例。

### G-24 离屏 MSAA Resolve 与跨 Pass 采样（P1）

**✅ 已修复并验证（D3D11 / GL4 RHI 线程模式均通过；GLES3 已同步代码但本机未编译未运行；Vulkan / Metal 本次未改动未运行）。关联 G-09 / G-14 / G-19。**

- **修改前实机基线（2027-01-01，`20-ComputeApp` 新增 `K45_OffscreenMSAAResolveContract`）**：
  - 在未修改后端前，先跑纯 RHI 契约用例 `K45`（无 blit 跨 Pass 直接材质采样、同帧「写 1→读 1→再写 2→再读 2」、1× vs 4× 斜边抗锯齿、2-MRT 4× MSAA、假谓词、Resize 等）：
    - **D3D11 修改前**：`43 passed, 1 failed`（K45 17 项子检查失败）；因普通 SRV 建在 `D3DResolveTex` 上而仅在 `resolveBlitEndpoint` / `map` 中解析，未先 `blit` 直接采样导致 **Round1 读出全黑 `(0,0,0)`、Round2 读出 1 帧滞后旧值**，同帧二次写入读回仍停留在上一轮数据；
    - **GL4 修改前**：`43 passed, 1 failed`（K45 17 项子检查失败）；因普通着色器采样绑定在 `GLResolveTex` 上而没有任何自动 Resolve 路径，不先 `blit` 直接采样时 **恒全黑 `(0,0,0)`**。
- **架构决策（首次读取按需解析 / Dirty-Tracked On-Demand Resolve）**：
  - 不新增冗余 RHI 虚函数；保持 `RHIContext` 对上层透明语义（与 Metal 既有自动解析目标对齐），显式解析到独立目标继续沿用 `T3D_GRAPHICS.blit` / `RHIContext::blit`。
  - **脏标记语义**：每个具备内部单采样 Resolve 副本的 MSAA 颜色 RT（非深度、非整数、`sampleCount > 1`）维护 `ResolveDirty` 布尔位（仅 RHI 线程访问）。
    - **置脏（写入点）**：`clearColor*`、`render*`（对当前绑定的全部可写颜色附件统一置脏）、`blit` 作目标、`copyTexture` 作目标；`resizeRenderTexture` 成功重建后重置为 `false`，失败回滚保留原状态。
    - **清脏（按需读取点）**：在 `render*` / `dispatch*` 执行前检查当前着色器阶段绑定的可 Resolve MSAA 颜色 RT；若该 RT 正挂在当前可写颜色附件上则临时解绑该 SRV / 纹理单元以防止读写自采样 Hazard（切走 RT 后自动恢复，无需调用方重绑 SRV），否则当 `ResolveDirty == true` 时挂起条件渲染谓词并在完整状态隔离下执行一次硬件 Resolve 并清脏；`blit` 作源与 `map` 读回复用同一 `ensureResolveUpToDate`，连续多次读取零重复 Resolve。
  - **格式、采样数与深度边界**：整数格式不支持 MSAA 颜色 Resolve（沿用 G-01 在 `checkRenderTextureFormat` 拒绝）；浮点（如 `RGBA16F`）与 `sRGB`（如 `RGBA8_SRGB`）按对应线性 / sRGB 视图格式硬件解析；深度 MSAA 不走颜色 Resolve 路径（保持深度测试与显式深度读取语义独立，待深度采样专题另定）。
- **后端实现**：
  - **D3D11**（`T3DD3D11RenderBuffer.h`、`T3DD3D11Context.h/.cpp`）：`D3D11PixelBuffer2D` 新增 `D3DResolveFormat` / `ResolveDirty`；`D3D11Context` 追踪 `mBoundColorBuffers` 与全着色器阶段（VS / HS / DS / GS / PS / CS）`mBoundMSAASRVs`（含 `temporarilyUnbound` 以在切走 RTV 后自动恢复），覆盖 `clearColor*`、6 个 `render*`、`dispatch*`、`doBlit`、`copyTexture`、`resolveBlitEndpoint` 与 `map`，解析过程用 `ScopedD3D11BlitPredicationGuard` 挂起谓词。
  - **GL4**（`T3DGL4RenderBuffer.h`、`T3DGL4Context.h/.cpp`）：`GL4PixelBuffer2D` 新增 `GLWidth` / `GLHeight` / `ResolveDirty`；`ensureResolveUpToDate` 使用 `mScratchReadFBO` 挂 `GLTexture` 通过 `glBlitFramebuffer` 解析到 `GLResolveFBO`，挂起 `mCurrentPredicate` 并通过 `ClearMaskGuard(GL_COLOR_BUFFER_BIT)` 与 `syncFramebufferSRGB()` 完整隔离和恢复 FBO / scissor / colorMask / sRGB / 谓词；在 `bindPendingTextures(program)` 早退之前按 `mProgramSamplerUnits[program]` 触发按需解析或拦截自采样 Hazard，覆盖 `clearColor*`、6 个 `glDraw*`、`copyTexture`、`map` 与 `doBlit`。
  - **GLES3**（`T3DGLES3RenderBuffer.h`、`T3DGLES3Context.h/.cpp`）：按与 GL4 相同模式补齐 `GLWidth` / `GLHeight` / `ResolveDirty`、`mBoundColorBuffers`、`mBoundMSAATexUnits`、`ensureResolveUpToDate` 及全部写/读触发点，并修正 `setRenderTarget` 多附件 MSAA 挂载。
- **验证（2027-01-01）**：
  - 编译通过（0 error）：`T3DCore`、`T3DCoreEditor`、`D3D11Renderer`、`D3D11RendererEditor`、`GL4Renderer`、`GL4RendererEditor`、`VKRenderer`、`20-ComputeApp`、`37-MSAAResolveApp`。
  - **纯 RHI 契约验证（`20-ComputeApp` 新增 `K45_OffscreenMSAAResolveContract`，RHI 线程模式）**：
    - 覆盖 10 项子验证：帧间交替写无 blit 直采 vs 显式 blit 对照、同帧「写 1→读 1→再写 2→再读 2」（不重绑 PS SRV）、1× vs 4× 中心斜边亚像素灰阶、连续多次读一致、RGBA16F / RGBA8_SRGB / UINT 拒绝、2-MRT 4× MSAA、动态 resize 与非法 resize 回滚、假谓词不吞 Resolve、活跃 RTV+SRV Hazard 隔离与切走后自动恢复、4× 深度+颜色 RT。
    - **D3D11**：`44 passed, 0 failed, 0 skipped`（`Round1 direct=(217,51,25,255) explicit=(217,51,25,255)`、`Round2 direct=(25,204,178,255)`、`SameFrame pass1=(255,0,0) pass2=(0,255,0)`、`Diagonal center 1x=(0,0,0) 4x=(127,127,127)`、`RGBA16F=(2.500,0.500,0.250)`、`RGBA8_SRGB=(128,64,192)`、`2-MRT att0=(229,25,204) att1=(242,191,25)`，D3D11 Debug Layer 零新增错误）；
    - **OpenGL 4**：`44 passed, 0 failed, 0 skipped`（全部读回像素与 D3D11 逐通道完全一致，零 GL Error）。
  - **独立可视化 Sample 验收（新建 `37-MSAAResolveApp`，纯 Core 门面 + 离线跨编译 Shader）**：
    - **Direct3D11**：`6 passed, 0 failed, 0 skipped`（`C02 meanAbsDiff=0.000 brightPixels=27023`、`C03 frame3=(224,61,36) frame4=(31,209,143)`、`C04 pass1Corner=(15,51,112) pass2Corner=(97,36,13)`、`C05 edgeDiffPixels=3742`、`C06 resized=48x32 center=(61,143,240)`），0 error；
    - **OpenGL 4**：`6 passed, 0 failed, 0 skipped`（`C02 meanAbsDiff=0.000 brightPixels=26960`、`C03 frame3=(224,61,36) frame4=(31,209,143)`、`C04 pass1Corner=(15,51,112) pass2Corner=(97,36,13)`、`C05 edgeDiffPixels=3733`、`C06 resized=48x32 center=(61,143,240)`），0 error；
    - 双后端人眼截图验收：上排高架三联大屏（翡翠绿 4× 直采 = 天蓝 4× 显式 Blit，相对橙红 1× 单采样斜杆与斜条纹锯齿明显平滑）与下排导播台双联小屏（左冷蓝广角写 1→读 1、右暖橙特写再写 2→再读 2）画面完整居中、方向正向、双后端一致。
  - **回归验证**：`19-PostProcessingApp`、`23-HDRApp` 在 D3D11 与 OpenGL 4 下均正常启动渲染与退出（`ExitCode=0, Errors=0`）。
  - **未验证 / 剩余限制**：单线程模式（`T3D_ENABLE_RHI_THREAD=0`）未重跑；GLES3 代码已同步但本机无 Android 工具链未编译未运行；Vulkan / Metal 本次未改动未实机运行；深度 MSAA 采样与自定义归约不在本条范围。

### G-25 纹理数据布局、自动 mip 与 blit 格式契约（P1）

**✅ 已修复并验证（D3D11 / GL4 RHI 线程模式均通过；Vulkan 仅编译；GLES3 / Metal 已同步代码但本机未编译未运行）。关联 G-01 / G-02 / G-04 / G-14 / G-15 / G-19。**

- **原问题**：
  1. **RGB24**：`T3DPixelFormat.cpp` 对 RGB / BGR 计 3 字节；`D3D11Mapping::get` 映射到 RGBA8 / BGRX8。`checkUpdateTexture`、`packTextureUpdateData` 按 3 字节打包，`D3D11Context::updateTexture` 未扩展为 4 字节。Vulkan 同类映射到 RGBA8 / BGRA8。
  2. **自动 mip**：`checkRenderTextureLayout` 只查可过滤和可作 RT；D3D11 尚未检查 `D3D11_FORMAT_SUPPORT_MIP_AUTOGEN`。`GenerateMips` 无返回值，不能仅凭调用完成判成功。
  3. **blit 与精确拷贝**：深度拷贝要求完整子资源，D3D11 对应路径须用空源盒和零目标偏移；BC 局部拷贝要校验块边界与边缘 mip；整数格式不能直接套用浮点线性采样 shader。显式 `mipCount > 1` 不得静默少拷，且不得破坏默认整资源语义。
- **实现（RGB24 布局转换）**：
  - `PixelFormatUtil` 新增 `isPacked24Bit`、`expandPacked24Bit`、`packPacked24Bit`、`expandPacked24BitMipChain`。CPU 侧仍按 3 字节计；GPU 侧无 24 位格式的后端在创建 / 更新时扩成 4 字节（第 4 通道填 255），读回再收成 3 字节。
  - **D3D11**：1D / 2D / 3D / Cubemap 创建走 `ownInitialTextureData` 扩 mip 链；`updateTexture` 打包后再扩并改用紧凑 4 字节行距；`map` / `finishReadback` 记录引擎格式并把 4 字节 staging 收回 3 字节。
  - **Vulkan**：2D / Cubemap 创建与 `updateTexture` 走 `preparePacked24Upload`。
  - **GL4 / GLES3**：原生 `GL_RGB8`，保持 3 字节路径。
- **实现（按格式自动 mip）**：
  - 新增能力位 `kFormatSupportGenerateMips = (1 << 8)`。`checkRenderTextureLayout` 在请求 `kGPUGenerateMips` 时要求该位；`checkGenerateMips` 再次按格式拒绝。能力表增加 `G` 列。
  - D3D11 用 `D3D11_FORMAT_SUPPORT_MIP_AUTOGEN` 填表；GL4 对可过滤颜色 RT 置位；Vulkan 要求 RT + 线性过滤 + blit src/dst；Metal 对可过滤颜色 RT 置位；GLES3 不置位（当前拒绝多级 RT / generateMips）。
- **实现（blit / 精确拷贝契约）**：
  - `checkBlitSubresources` 要求源/目标 `mipCount` 一致；`mipCount > 1` 必须是整子资源、无缩放的逐级拷贝；深度只允许完整子资源；压缩格式只允许同格式无缩放，局部盒须块对齐或落到 mip 边缘；整数格式禁止缩放与跨格式。
  - 默认 `TextureSubresource`（`mipCount = 0`）仍展开为剩余 mip，整资源 `CopyResource` / 等价快速路径保持不变。
  - **D3D11 `doBlit`**：非快速路径按 mip 循环；完整拷贝传空源盒和零目标偏移；BC 局部盒按 4 对齐。
  - **GL4**：`glCopyImageSubData` 按 mip 循环；整数缩放 blit 强制 `GL_NEAREST`。
  - **Vulkan / GLES3**：blit 按 mip 循环；Vulkan 整数格式用 nearest。
- **验证（2026-12-31）**：
  - 编译通过（0 error）：`T3DCore`、`D3D11Renderer`、`GL4Renderer`、`VKRenderer`、`20-ComputeApp`、`29-TextureUpdateApp`、`25-PointLightShadowApp`、`32-HiZOcclusionApp`。
  - 纯 RHI 契约验证（`20-ComputeApp` 新增 **`K44_TextureLayoutMipBlitContract`**）：
    1. RGB24 / BGR24 奇数宽创建、带 padding 行距更新、局部上传逐字节往返；
    2. RGBA8 + `kGPUGenerateMips` 可创建并 `generateMips`；无该标志调用失败；`R8G8B8A8_UINT` 创建失败；
    3. 深度整面 `copyTexture` / `blit` 成功，局部失败；
    4. BC1 对齐局部拷贝 / blit 成功，非对齐失败，边缘 mip 整面成功；
    5. 整数格式同尺寸 blit 成功并读回，缩放失败；
    6. 默认整资源 blit / `copyTexture` 拷完全部 mip；显式 `mipCount = 2` 只拷指定级；局部多 mip blit 拒绝。
    - **RHI 线程模式（`T3D_ENABLE_RHI_THREAD=1`）**：D3D11 `43 passed, 0 failed, 0 skipped`；OpenGL 4 `43 passed, 0 failed, 0 skipped`。K44 `failures=0`。
  - 回归验证（RHI 线程模式）：`29-TextureUpdateApp` D3D11 `PASS=18, FAIL=0, SKIP=0` / GL4 `PASS=17, FAIL=0, SKIP=0`；`25-PointLightShadowApp` D3D11 与 GL4 Cube mip 0 / mip 2 读回均 `[PASS]`；`32-HiZOcclusionApp` D3D11 与 GL4 均为 `PASS=11, FAIL=0, SKIP=11`（负向与 copy 提交通过；11 项 GPU 读回因 Behaviour `onUpdate` 中 `map()` 不在 `beginRender` / `endRender` 之间被跳过，与本次拷贝契约无关）。
  - **未验证 / 剩余限制**：单线程模式未重跑；Vulkan 仅编译通过未实机运行；GLES3 与 Metal 本机未编译未运行。

### G-26 Render Pass 附件 Load / Store / Discard（P1 调研候选）

**🔍 待调研，未决定扩接口。** 盘点 `RHIContext::beginPass()`、相机清屏、现有后端 render pass 和临时 RT 的保留语义。明确哪些场景需要保留旧值、清空、丢弃或解析，尤其是多相机共享深度和移动端带宽。与 G-24 共用解析语义。

**决策依据**：列出各后端当前行为、无法表达的真实场景、兼容默认值及可测收益。若现有机制足够，记录约束即可；若立项，再定义颜色 / 深度 / 模板独立的验收场景。

### G-27 GPU 完成通知与资源生命周期（P1 调研候选）

**🔍 待调研，未确认存在提前回收。** 区分 CPU 提交、RHI 命令执行结束和 GPU 访问完毕。对照 `waitRHIBatch`、`ReadbackHandle`、查询轮询、staging 池与各后端同步机制，梳理上传内存、临时资源及重建旧对象何时可复用。

**决策依据**：用跨帧读回、连续 resize、延迟消费和设备丢失路径核对所有权与释放时机。先确认现有机制覆盖范围，再决定是否需要统一 fence / 延迟回收接口；G-22 的失败传播不以引入新接口为前提。

---

## 5. 明确不做

| 项目 | 原因 |
|---|---|
| D3D11 deferred context | 引擎已经有 RHI 线程，D3D11 的 deferred context 在大多数驱动上没有真正的并行收益，引入后的状态管理成本更高 |
| Stream Output | 用 Compute + UAV 可以完全替代，且其它后端（Metal、GLES）没有对应能力 |
| Tiled Resources / 稀疏纹理 | 虚拟纹理专题按需评估；D3D11 用 `CheckFeatureSupport` 查询 `D3D11_OPTIONS1.TiledResourcesTier`，不能从 API 版本直接推导 |
| ROV（Rasterizer Ordered Views） | 精确 OIT 可选加速；查询 `D3D11_OPTIONS2.ROVsSupported`。跨后端对等能力弱，现有 PS UAV 链表 OIT（G-11）已够用 |
| HDR 输出交换链（`R10G10B10A2` / `R16G16B16A16_FLOAT` + `SetColorSpace1`） | G-09 已声明不在该条范围；依赖显示器色域与合成器，单独开需求时再做 |
| Bindless、异步计算多队列、Mesh Shader、VRS、光线追踪、资源别名 | D3D11 做不到或只能凑合；统一放到 D3D12 / Vulkan 后端能力规划，避免在本文重复讨论 |

---

## 6. 待决策清单与建议顺序

以下是复查后的建议，不代表已经排期。每行可独立决定是否实施；具体约束见对应条目。G-01～G-19 原有主路径的验证记录保留在 §2～§4.1 和 §7。

| 建议顺序 | 条目 | 当前状态与下一步 | 主要回归范围 |
|---|---|---|---|
| P0-1 | G-21 | ✅ 已完成（D3D11 / GL4 RHI 线程模式验证；单线程与 Vulkan / GLES3 / Metal 未实机跑） | `20-ComputeApp` K40（39/39）、`30-ClearColorMRTApp`（23/23）、`28-OITApp`、`25-PointLightShadowApp` |
| P0-2 | G-22 | ✅ 已完成（D3D11 / GL4 单线程与 RHI 线程双模式验证；Vulkan 仅编译，GLES3 / Metal 未编未跑） | `20-ComputeApp` K41（40/40 × 单/多线程 × D3D11/GL4）、`29-TextureUpdateApp`、`25-PointLightShadowApp` |
| P0-3 | G-23 | ✅ 已完成（D3D11 / GL4 单线程与 RHI 线程双模式验证；GLES3 代码已同步但未编未跑） | `20-ComputeApp` K42（41/41 × 单/多线程 × D3D11/GL4）、`31-ReflectionProbeApp`（8/8） |
| P1-1a | G-13 | ✅ 已完成（D3D11 / GL4 单线程与 RHI 线程双模式验证；Vulkan 仅编译，GLES3 / Metal 已同步代码但未编未跑） | `20-ComputeApp` K43（42/42 × 单/多线程 × D3D11/GL4）、`26-OcclusionCullingApp --check-culling`（D3D11 0/102、GL4 0/107） |
| P1-1b | G-17 | ✅ GL4 重置通知策略与能力判断已修复（D3D11 / GL4 单线程与 RHI 线程双模式验证；真实受控 TDR 与在线重建另立专题） | `20-ComputeApp` K39（42/42 × 单/多线程 × D3D11/GL4）、GL4 dummy/window 实测 `GL_LOSE_CONTEXT_ON_RESET` 一致性、`29-TextureUpdateApp`（GL4 17/17） |
| P1-2 | G-25 | ✅ 已完成（D3D11 / GL4 RHI 线程模式验证；单线程与 Vulkan / GLES3 / Metal 未实机跑） | `20-ComputeApp` K44（43/43 × D3D11/GL4）、`29-TextureUpdateApp`（D3D11 18/18、GL4 17/17）、`25-PointLightShadowApp`、`32-HiZOcclusionApp`（提交/负向 11 PASS，读回因 map 时序 SKIP） |
| P1-3 | G-24 | ✅ 已完成（D3D11 / GL4 RHI 线程模式验证；GLES3 代码已同步但未编未跑，单线程与 Vulkan / Metal 未实机跑） | `20-ComputeApp` K45（44/44 × D3D11/GL4）、`37-MSAAResolveApp`（6/6 + 双后端截图验收）、`19-PostProcessingApp`、`23-HDRApp` |
| 按需 | G-20、既有未完项 | 保守光栅化等七项分别决策；另保留 sRGB 输出、HDRI / BC6H、SampleMask、普通纹理 mip、GL4 剩余缺口与工具链/Sample 残余项（**逐项实现优先级排期见 §8**） | `CascadedShadowApp`、RenderDoc 记录、单线程模式回归与 Sample 修复仍待补验 |
| 调研 | G-26、G-27 | 先整理现有语义、收益与未覆盖场景，再决定是否立项（见 §8 P3） | 不以调研候选阻塞已确认的问题 |

**关闭条件**：记录实际提交、后端、线程模式、通过 / 跳过 / 未验证范围及剩余限制。已有 Sample 仅作回归基线；新增可视化能力仍按 §7.1 独立建样例，纯底层负向契约单独验证。

---

## 7. 验证方案

### 7.1 原则

1. **能可视化验证的一律新建可视化 Sample，禁止塞进 `20-ComputeApp` 或挂靠已有 Sample 只做打日志验证。** `20-ComputeApp` 已经接近 1 万行，且只是「跑完看 PASS / FAIL」的日志数据比对，看不到画面；把新功能硬塞进无关的现有 Sample 里跑一轮读回自检然后打日志，同样背离可视化验证目标。**凡是具备可见渲染效果或视觉差异的能力，必须新建独立的可视化 Sample（或落入 §7.2 已规划的对应新建 Sample，如 `31-ReflectionProbeApp` / `CascadedShadowApp`）通过真实画面验收**；只有完全没有画面的纯运行时状态机 / 底层错误契约（例如 G-17 设备丢失上报），才允许采用纯日志 / 状态校验。
2. **用真实场景里的真实效果验证。** 每个 Sample 都是一个具体场景（地下仓库、夜晚街道、汽车展厅……），被验证的功能在场景里是真正在用的，就像 `16-SkyboxApp` 里真的有一个天空盒。看这个效果对不对，就是验证。**不做**调试可视化：不把 Cube 六个面展开显示，不把 mip 链排成一条，不放测试图网格，也不用按级联编号着色这类调试着色模式。
3. **按真实用法组合条目。** 一个场景里本来就会一起出现的功能放在同一个 Sample，例如 HDR、Bloom 和 sRGB 纹理都放在夜景里，不为了验证某一项单独搭场景。
4. **场景要动。** 光源、物体或相机持续运动。「只渲染了第一帧」「读到上一帧的旧数据」这类错误，在静止画面里看不出来。
5. **相机按预设路径自动移动。** 路线要经过需要观察的位置（贴近物体、远眺、穿过明暗交界等）；快捷键可用于切换对照模式，但不能代替可重复的自动路径。
6. **检查点用场景里的效果来描述。** 写清楚「正确时这个场景看起来是什么样」和「出错时通常会看到什么」，让人看画面就能判断，不用读日志。
7. **数据校验只作补充，不得取代新建可视化 Sample。** 画面上看不出精确值的内容（例如 timestamp 的数值是否合理、特定边界的像素读回），可以在**该功能对应的可视化 Sample** 的 `onPostRender` 里补充校验并打日志，但绝不能用「挂到已有 Sample / `20-ComputeApp` 打日志」代替画面验证。
8. **跨后端。** 每个 Sample 至少在 D3D11 和 GL4 上跑通。后端不支持某项能力时，场景退回到不带该效果的版本，并在日志里说明原因，不能黑屏。
9. **场景资产。** 优先用内置几何体和现有 Samples 的资源搭建；需要新模型或贴图时放在对应 Sample 自己的资源目录下。
10. **按主要验证的功能命名。** 与现有 `12-ShadowApp`、`11-LightApp`、`16-SkyboxApp` 一致，用功能名加 `App`，不用场景名。同一功能已有 Sample 时加限定词区分，例如方向光阴影已是 `12-ShadowApp`，点光源阴影叫 `25-PointLightShadowApp`。场景内容写在各 Sample 的说明里。
11. **强制走引擎 Core 接口，禁止在可视化 Sample 中绕开引擎直接裸调 RHI。** 可视化 Sample 的定位是验证「引擎提供的上层能力在真实使用路径下是否成立」，而非验证 RHI 底层原语本身：
    - **必须使用引擎层门面与标准管线**：场景与几何走 `Scene` / `GameObject` / `Transform3D` / `Mesh` / `Geometry` / `Bound` / `Light` / `Skybox`；渲染驱动走 `Camera` + `RenderPipeline` 抽象与 `T3D_GRAPHICS` 单例门面（`blit` / `copyTexture` / `dispatchCompute`）+ `Material` / `Shader` / `Pass`；纹理与目标操作走 `Texture` / `RenderTexture` / `RenderTarget` 门面（`update` / `copyTo` / `blitTo` / `generateMips` / `applySamplerDesc` / `clearColor*` / `map` / `unmap`）；能力查询统一走 `T3D_AGENT.getRenderCapabilities()`（只读 `RHICapabilities` 结构体允许引用）。
    - **禁止直接调用底层 RHI 或向下强转具体管线子类**：可视化 Sample 代码中**不得** `#include "RHI/T3DRHIContext.h"`，**不得** `#include "Render/T3DForwardRenderPipeline.h"` 或 `static_cast<ForwardRenderPipeline &>(T3D_RENDER_PIPELINE)` 强转具体管线子类，**不得**调用 `T3D_AGENT.getActiveRHIContext()` 或任何 `ctx->setRenderTarget / beginPass / render / dispatch / clearColor / blit / set*Buffers / map` 原语，也**不得**直接调用 `T3D_RENDER_STATE_MGR` / `T3D_RENDER_BUFFER_MGR` 绕开 `Material` 与 `Mesh` 体系手工拼装管线；补充自检也必须真实调用对应引擎组件（如 `FrustumBound`），不得在 Sample 里手写公式绕过引擎实现。
    - **先补引擎门面，再写 Sample**：若新实现的 RHI 能力在 Core 尚无对应接口，必须先补齐引擎抽象与门面，再通过该接口编写可视化 Sample。
    - **唯一允许的边界例外**：
      1. `CameraBehaviour::onPreRender/onPostRender` 因历史虚函数签名暂携带 `RHIContext *ctx`，回调体内只允许忽略该参数，禁止主动调用 `ctx->...`（`CameraEffectBehaviour::onRenderImage` 已随 [`Graphics-Blit-And-CameraEffect-Facade-Design-todo.md`](Graphics-Blit-And-CameraEffect-Facade-Design-todo.md) 移除 `RHIContext *` 参数，统一使用 `T3D_GRAPHICS.blit`）；
      2. 纯 RHI 底层契约与负向边界测试（无画面意义、依赖裸 RHI 状态隔离的用例，如 `writeBuffer` 拒绝纹理、`ColorMask=0` 清屏穿透、设备丢失底层状态机）归位至 `20-ComputeApp`，不混入可视化 Sample；
      3. 内嵌 HLSL / GLSL 源码的 `*Shaders.cpp` 在未切离线 `.shader` 资产前，允许通过 `T3D_AGENT.getActiveRHIRenderer()` 只读查询后端名称与着色器语言。

**第 11 条迁移复核（2026-12-24）**：原清单六项均已完成。以下日期及双后端验收结论来自专项文档，本次复核了当前调用路径。

- 12-22：[33-ReversedZApp](samples/ReversedZApp-Core-Migration-todo.md)、[24-SRGBApp](samples/SRGBApp-Core-Migration-todo.md)、[25-PointLightShadowApp](samples/PointLightShadowApp-Core-Migration-todo.md)。
- 12-23：[30-ClearColorMRTApp](samples/ClearColorMRTApp-Core-Migration-todo.md)、[27-SoftParticleApp](samples/SoftParticleApp-Core-Migration-todo.md)。
- 12-24：[23-HDRApp](samples/HDRApp-Core-Migration-todo.md)，含 Core Compute Stage、SRV / UAV 子资源及 `T3D_GRAPHICS.dispatchCompute`。

**第 8 条仍需独立验收**：能力不足时关闭效果，与后端缺少可编译 shader 时仍能显示基础场景，是两个不同条件。点光阴影已有无阴影回退，软粒子已有硬粒子回退；无着色器源码时有日志不等于画面通过。`OITApp::applicationDidFinishLaunching` 在必需 shader 为空时仍返回 `T3D_ERR_RES_LOAD_FAILED`。Vulkan / GLES3 / Metal 按实际运行结果逐项记录，不从 Core 迁移完成推导。

### 7.2 Sample 与条目对应

| Sample | 场景 | 覆盖条目 | 进度（2026-12-24；运行结果沿用历史记录） |
|---|---|---|---|
| `23-HDRApp` | 夜晚街道、路灯、霓虹招牌 | G-01、G-05；G-02 待接入 | ✅ Core Compute Bloom 已迁移；sRGB + BC 贴图与 sRGB 后缓冲未切 |
| `24-SRGBApp` | 静态测试图（灰阶、色条、暗部渐变、棋盘格），附读回自检 | G-02（sRGB） | ✅ 已有（D3D11 / GL4） |
| `25-PointLightShadowApp` | 仓库点光源与 VSM 软阴影 | G-03、G-04 | ✅ 六面相机与 mip 生成已迁移；监控屏幕未做 |
| `CascadedShadowApp` | 阳光下的大片山地森林，相机低空飞越 | G-03（`TT_2D_ARRAY` / 分层渲染） | ❌ 未建 |
| `31-ReflectionProbeApp` | 汽车展厅，转台上的汽车和金属展品 | G-02、G-03、G-04、G-14 子资源 blit | ✅ 已有（D3D11 / GL4 实机画面与读回自检 8/8 通过） |
| `27-SoftParticleApp` | 夜间营地，篝火、烟雾、帐篷 | G-06、G-18 回归 | ✅ 三相机路径、标准 / 反向深度、硬粒子回退 |
| `26-OcclusionCullingApp` | 高楼林立的城市街区，相机沿街行驶 | G-07、G-08、G-09、G-13 | ✅ Core 遮挡剔除；穿帮检查需 `--check-culling`，性能面板与抓帧记录待补 |
| `28-OITApp` | 酒吧玻璃器皿、彩窗与展柜 | G-10、G-11、G-12 | ✅ 引擎原生 PPLL OIT，可与排序透明对照 |
| `30-ClearColorMRTApp` | 酒吧双附件 WBOIT 与矩形清除对照 | G-16 | ✅ Core 画面及 23 项自检；底层契约另见 K38 |
| `29-TextureUpdateApp` | 6 展台动态纹理数字展厅（2D 动态看板、多 Mip 局部画布、BC3 块更新、2DArray 切页、3D 体积切片、Cubemap 双反射球） | G-15（+ GPU 读回冒烟） | ✅ 已有（D3D11 / GL4 实机与读回自检通过） |
| `32-HiZOcclusionApp` | 黄昏海港码头与集装箱货场（龙门吊、红白灯塔、穿梭巡检无人机、指挥中心高架双路实时监控巨幕） | G-19（`copyTexture` 子资源/子区域拷贝 + 硬件 Min/Max 归约采样器 Hi-Z 金字塔） | ✅ 已有（D3D11 / GL4 实机画面一致与读回自检 23/23 通过） |
| `33-ReversedZApp` | 高空海峡大桥与远山航空观测站（0.05m～50km 百万级近远比、双塔斜拉大桥、3.5km 空港跑道与摩天大楼幕墙、11km 雪山、高架双联实时望远对比巨幕） | G-18（Reversed-Z 跨后端统一、`glClipControl(GL_ZERO_TO_ONE)`、浮点深度与大场景远距精度） | ✅ 已有（D3D11 / GL4 实机画面一致与读回自检 9/9 通过） |
| `37-MSAAResolveApp` | 广播导播室与虚拟演播厅（上排高架三联大屏 4× 直采 / 4× 显式 Blit / 1× 单采样实时对比 + 下排双联小屏共享同一张 4× MSAA RT 同帧「写 1→读 1→再写 2→再读 2」） | G-24（离屏 MSAA 首次读取按需解析、零 blit 跨 Pass 材质直接采样、同帧反复读写与 Resize） | ✅ 已有（D3D11 / GL4 实机画面一致与读回自检 6/6 通过） |

### 7.3 各 Sample 的场景与检查点

「场景 / 功能怎么用上 / 检查点」描述验收目标；「当前进度」说明已覆盖范围。历史记录不得视为 §4.2 新增用例已经通过。

#### `23-HDRApp`：雨后夜晚的街道（G-01、G-02、G-05）

**场景**：一条两侧是砖墙建筑的街道，有一排路灯和几块彩色霓虹招牌，沥青路面在路灯下有高光。相机沿街道缓慢前进，偶尔贴近墙面。路面不做倒影：引擎目前没有屏幕空间反射或平面反射，这一项不在本文范围内。

**功能怎么用上**：场景渲染到 `R16G16B16A16_FLOAT` 的 HDR 缓冲（路灯和霓虹的亮度远大于 1），经过 Bloom 和色调映射输出。Bloom 的降采样链用 Compute 逐级写 mip（G-05）。砖墙、路面、招牌贴图使用 sRGB 的 BC7 / BC1 格式（G-02），输出到 sRGB 后缓冲。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| HDR 缓冲（G-01） | 路灯和霓虹中心明亮但仍保留颜色，四周有自然的光晕；暗处的墙面仍看得到砖缝 | 灯芯是一块纯白，霓虹失去颜色，说明实际仍是 8 位缓冲，亮度被截断 |
| Bloom 降采样链（G-05） | 光晕柔和、圆润，相机移动时稳定 | 光晕呈方块状、只有一圈很小的光晕，或者闪烁跳动，说明某几级 mip 没写进去 |
| sRGB 纹理与后缓冲（G-02） | 砖墙和路面颜色自然，明暗过渡平顺 | 整个画面发灰发白（多做了一次转换），或暗部糊成一片黑（少做了一次转换） |
| BC 压缩纹理（G-02） | 贴近墙面时砖块纹理清晰，只有压缩带来的轻微块感 | 贴图花屏、出现斜条纹，或只有一角正常，说明按像素而不是按 4×4 块计算了行距 |

**当前进度（G-01、G-05）**：已完成 [Core 迁移](samples/HDRApp-Core-Migration-todo.md)。D3D11 / GL4 已有 HDR 缓冲、Compute Bloom 和色调映射验收记录，G-02 的场景贴图与窗口输出仍待接入。

- **场景**：街道、砖墙、路灯、霓虹招牌全部由代码生成，贴图是程序生成的 8 位纹理（带 CPU 生成的 mip 链）。四块霓虹招牌的灯管贴图是 `R16G16B16A16_FLOAT`，峰值约 6；格式不可过滤时退回 8 位，并把峰值乘回自发光强度。相机沿 10 个路点做 Catmull-Rom 循环，青色招牌会周期性闪烁（招牌亮度和点光源同步变化）。
- **HDR 缓冲**：`Camera` 新增 `AllowHDR` 属性。开启后，窗口相机的中间 RT 依次尝试 `R16G16B16A16_FLOAT`、`R11G11B10_FLOAT`（按 `supportsFormat` 检查 Texture | RenderTarget，MSAA 时再加 Multisample），都不支持时退回 8 位并打 warning。
- **后处理**：`HDRBloomTonemapBehaviour` 依次做半分辨率亮部提取（soft knee）、像素着色器盒式降采样 6 级、tent 升采样，最后与场景合成并做 ACES 色调映射。源格式不能作为可线性过滤的 RT 时，退回 blit 拷贝并打 warning。
- **Compute 优先路径（G-05）**：支持 Compute、纹理 UAV、子资源视图与对应 HDR 格式时，`HDRBloomTonemapBehaviour` 通过材质指定 SRV / UAV 的 mip，调用 `T3D_GRAPHICS.dispatchCompute` 做降采样与升采样；能力不足时退回像素着色器链。后处理 shader 不可用时按代码走原图拷贝。
- **待验**：场景贴图仍需切至 sRGB + BC，并验证 sRGB 后缓冲。旧版 Vulkan 后处理曾记录驱动崩溃，迁移后未在本轮复测，不能据旧记录判断当前结果。

#### `24-SRGBApp`：sRGB 测试图（G-02）

独立的功能验证 Sample，只依赖 `Samples/Common` 的全屏顶点着色器，不引用其它 Sample 的代码和资源。它是静态测试图，不遵守 7.1 的「场景要动」：sRGB 的编码、解码都是逐像素的确定变换，静态画面配合读回比运动场景更容易判断。场景为空，相机上挂 `SRGBTestBehaviour`（相机特效），每帧把测试图画满整个窗口。

**画面检查点**（后缓冲是 UNORM，所以测试图在 shader 里手动做最后一次线性 → sRGB 编码）：

| 行 | 内容 | 正确时 | 出错时 |
|---|---|---|---|
| 1 | 灰阶：UNORM 参考 \| sRGB 纹理采样后编码 \| sRGB 纹理不编码 | 前两段完全接上、看不出分界；第三段明显更暗 | 前两段有明显接缝，说明采样没有解码或解码了两次 |
| 2 | 八色条：UNORM 参考 \| `R8G8B8A8_SRGB` \| `B8G8R8A8_SRGB` | 三段颜色一致 | BGRA 段红蓝互换，或某段整体发灰 / 偏暗 |
| 3 | 暗部线性渐变分别写进 UNORM RT（上半）和 sRGB RT（下半） | 上半有明显色带，下半平滑 | 两半一样，说明 sRGB RT 没有编码 |
| 4 | 1 像素黑白棋盘 \| sRGB 棋盘双线性取平均后编码 \| UNORM 棋盘双线性平均 | 中段与棋盘的视觉亮度一致；右段明显偏暗 | 中段和右段一样暗，说明过滤发生在解码之前 |

**读回自检**：第 3 帧对 8 项检查发起读回，结果以 `24-SRGBApp : PASS / FAIL / SKIP` 打到日志，最后一行汇总。检查项有：sRGB 纹理按原字节存储（两种格式）、采样解码到 UNORM RT（两种格式）、sRGB RT 编码（两种格式）、带 UAV 位的 `R8G8B8A8_SRGB` RT 编码（D3D11 走 typeless 资源）、sRGB 双线性过滤在线性空间平均（期望 128）。能力表不支持的格式记为 SKIP，不会黑屏。

**当前结果**：已迁至 `T3D_GRAPHICS.blit`；专项记录 D3D11 8 项全部 PASS，GL4 7 项 PASS、1 项 SKIP（GL 不报告 sRGB UAV）。旧版 Vulkan 后处理崩溃记录待复测。

#### `25-PointLightShadowApp`：地下仓库（G-03、G-04）

**场景**：一个低矮的地下仓库，四周堆着货架和木箱，天花板中央吊着一盏点光灯，灯来回摆动。墙上挂着一块监控屏幕，实时显示另一台摄像机拍到的仓库角落画面。相机在仓库里绕行，会从斜侧和远处经过监控屏幕。

**功能怎么用上**：点光源阴影渲染到 Cube 深度图的六个面（G-03）。监控画面渲染到一张带 mip 链的渲染纹理，每帧渲染完调用 `generateMips` 后贴到屏幕上（G-04）。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 点光源阴影（G-03） | 地面、四面墙和天花板上都有货架和木箱的影子，影子随灯的摆动同步移动、拉长和缩短 | 只有一个方向有影子（只渲染了 Cube 的一个面），影子落在错误的墙上，或方向颠倒 |
| 阴影在墙角的连续性 | 影子跨过墙角、从地面延伸到墙面时是连续的 | 在墙角处断开、错位，或出现一条亮缝 |
| 监控屏幕（G-04） | 从远处或斜着看屏幕时，画面稳定、略微模糊 | 屏幕画面闪烁，出现细碎的噪点和摩尔纹，说明 mip 没生成或没用上 |
| mip 每帧更新 | 角落里有人或物体移动时，远看屏幕也能看到同步的画面变化 | 远看时屏幕画面停住不动，近看才更新，说明 mip 只生成了一次 |

**当前进度（G-03、G-04）**：已完成 [Core 场景树与多相机迁移](samples/PointLightShadowApp-Core-Migration-todo.md)，D3D11 / GL4 有验收记录。

- `PointLightShadowApp::buildCameras` 建六台阴影相机，各自的 `RenderTarget` 同时选择距离与深度 Cube 的同一面。场景通过 `GameObject`、材质和相机掩码组织。
- 主相机采样前，`PointLightShadowSyncBehaviour::onPreRender` 调用距离 Cube 的 `generateMips()`，主场景采样距离矩做 VSM。缺少所需 Cube 能力时有无阴影光照回退。
- 监控屏幕及其逐帧 mip 检查仍未实现；墙角连续性、缺少内嵌 shader 时的实际画面需单独验证。

#### `CascadedShadowApp`：阳光下的山地森林（G-03）

**当前进度**：❌ 未创建（2026-12-24）。`TT_2D_ARRAY` 纹理和子资源选择已有实现，`32-HiZOcclusionApp` 的数组拷贝不能替代 GS 分层渲染（`SV_RenderTargetArrayIndex`）及深度数组 CSM 验收。

**场景**：起伏的山地上分布着大片树木、岩石和木栅栏，阳光斜射。相机从贴近地面的位置起飞，低空飞越整片森林，再爬升远眺。太阳角度随时间缓慢变化。

**功能怎么用上**：方向光使用 4 级级联阴影（CSM），各级阴影图渲染到同一个深度纹理数组的不同层（G-03）。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 近处阴影 | 相机贴近地面时，树叶和栅栏的影子轮廓清晰 | 近处影子很模糊，和远处一样粗糙，说明只有一级在起作用 |
| 远处阴影 | 远处山坡上的树林同样有影子，整片森林有立体感 | 一定距离之外完全没有影子，说明后几层没有渲染 |
| 级联过渡 | 相机前进时，影子从清晰到柔和平滑过渡 | 在某个固定距离上影子突然变化、跳动或整片消失 |
| 太阳移动 | 影子方向随太阳角度连续变化 | 某一段距离上的影子方向和其它地方不一致 |

#### `31-ReflectionProbeApp`：汽车展厅（G-02、G-03、G-04、G-14）

**验证边界**：已覆盖 Cube 缩放与指定面读回；G-23 的多附件恢复、非零 CB 偏移、GS / 谓词 / UAV / 跨阶段冲突 SRV 与异步复用同一 RT 连续换面快照已由 `20-ComputeApp` K42 补充覆盖。

**场景**：明亮的展厅中央，一辆汽车停在缓慢旋转的转台上，旁边陈列着镀铬、拉丝铝、磨砂金属几种展品，展厅里有几块会移动的灯箱广告。相机绕展台缓慢环绕。

**功能怎么用上**：展台中心放一个实时反射探针，每帧把展厅渲染到 Cube 颜色渲染目标（G-03），再 `generateMips` 生成不同粗糙度用的模糊级别（G-04），并用 Cube 缩放 blit 拷贝出低分辨率版本作为漫反射环境光（G-14）。引擎内置的 `Tiny3DStandard` 仍是 Blinn-Phong，没有 PBR（`Tiny3D-Capability-Status-todo.md` GAP-05），所以车漆和展品使用本 Sample 自带的反射 shader：按材质粗糙度选择环境 Cube 的 mip 级别采样。基础色贴图是 sRGB（G-02）。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 实时反射（G-03） | 车身和镀铬展品上能看到展厅和灯箱的倒影，灯箱移动、转台旋转时倒影同步变化 | 倒影是黑的、静止不动，或者只有一个方向有内容 |
| 反射方向 | 灯箱在车的左边时，倒影也出现在车身左侧 | 倒影上下或左右颠倒，说明 Cube 面序或朝向错了 |
| 粗糙度（G-04） | 镀铬是清晰的镜面，拉丝铝的倒影略模糊，磨砂金属只剩柔和的明暗 | 所有材质的倒影都一样清晰，或粗糙表面上出现闪烁的亮点 |
| 环境光（G-14） | 车身暗部带有展厅墙面颜色的环境光，整体协调 | 车身某些朝向有明显的色块或接缝，说明 Cube 缩放 blit 有面丢失或错位 |
| sRGB 基础色（G-02） | 车漆颜色饱满，和参考色一致 | 车漆发灰或颜色过深 |

**当前进度（覆盖 G-02、G-03、G-04、G-14）**：`source/Samples/31-ReflectionProbeApp` 已实现并接入 `source/Samples/CMakeLists.txt`，全程由 Core 门面驱动（`Camera` + `RenderTexture` + `Texture::generateMips()` + `Texture::blitTo(..., srcSub, dstSub)` + `ForwardRenderPipeline`，零直调 `RHIContext`），并支持无 HLSL/GLSL 后端安全降级（满足 §7.1 第 8 条）。D3D11 与 GL4 实机运行截图验收上述 5 项检查点全部成立且两后端画面一致（~230 FPS）：

- **场景与实时探针**：四面高区分度主题色墙（+X 钴蓝、-X 暖红橙、+Z 琥珀金、-Z 翡翠青）、大理石棋盘地板、天花灯带、4 块周期往复滑动的彩色发光灯箱、中央旋转转台与流线曲面跑车（sRGB 车漆贴图 + 赛车双白条纹）、四周 4 座金属展台（镀铬镜面球、拉丝铝圆环、磨砂金球、纯哑光白环境光球），相机沿 Catmull-Rom 路径自动环绕展台。6 台探针面相机（`order = -10..-5`，`cullingMask = kShowroomLayerMask`）每帧渲染至 `256²` `TT_CUBE` 颜色 RT（`mipmaps = 9`，G-03）→ `ReflectionProbeSyncBehaviour::onPreRender` 调 `generateMips()`（G-04）→ `blitTo(mProbeIrradCube, ..., mip(2), mip(0))` 整张 6 面带缩放 blit 至 `16²` 漫反射环境 Cube（G-14）。
- **补充读回与负向自检**：第 3 帧在 `onRender` / `onPostRender` 完成 8 项校验（越界 mip/slice、层数不匹配、`kImmutable` 目标、同资源重叠、负偏移负向校验；64²→16² 6 面 RGBA8 缩放读回；64²→8² 单面 `face 4 → face 2` 缩放且 `face 0` 零污染读回；64²→16² 6 面 `RGBA8 → RGBA16F` 跨格式缩放读回；实时探针 `16²` 漫反射 Cube 6 面 RGB 朝向校验）。D3D11 与 GL4 均 `PASS=8, FAIL=0, SKIP=0`，实时探针 6 面均值逐通道一致（`+X(101,119,138) -X(131,110,111) +Y(147,151,157) -Y(101,104,113) +Z(127,125,111) -Z(102,124,128)`），D3D11 Debug Layer 与 GL Debug Context 均 0 error / 0 warning。

#### `27-SoftParticleApp`：夜间营地（G-06）

**场景**：林间空地上有一堆篝火，烟雾从火堆升起，穿过旁边的帐篷边缘和树干，飘向夜空。风向会缓慢变化，带着烟雾左右飘动。相机绕营地慢慢移动，有时从帐篷后方看过去。

**功能怎么用上**：烟雾和火焰粒子做软粒子：渲染时绑定只读深度视图，粒子 shader 同时采样场景深度，在接近地面和物体的地方淡出（G-06）。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 软粒子 | 烟雾贴近地面、穿过帐篷边缘和树干的地方是柔和的过渡 | 烟雾与地面、树干相交处有一条生硬的直线，说明深度没读到 |
| 遮挡关系 | 从帐篷后面看，烟雾被帐篷正确挡住 | 烟雾画在了帐篷前面，说明为了读深度把深度测试关掉了 |
| 没有资源冲突 | D3D11 debug layer 没有深度同时作为 SRV 和 DSV 的警告 | 日志里出现 hazard 警告，或烟雾整片消失 |

**当前进度（G-06、G-18 回归）**：已完成 [Core 动态顶点与三相机迁移](samples/SoftParticleApp-Core-Migration-todo.md)。专项记录覆盖 D3D11 / GL4 的 Standard-Z、Reversed-Z 与硬粒子回退。

- **场景**：通过 `Scene` / `GameObject` / `Mesh` 组织营地和粒子。三台相机分别负责不透明场景、粒子和最终显示。
- **粒子**：150 个烟雾粒子与 80 个火焰粒子在 CPU 上模拟（烟雾受浮力和风、带扰动，火焰上升加速并向火心收拢），每帧展开成面向相机的公告板写进动态顶点缓冲。烟雾由远到近排序后做 alpha 混合，火焰做加法混合。启动时先预跑 10 秒，第一帧就有完整的烟柱。
- **G-06**：不透明相机写深度，粒子目标通过 `setDepthStencilReadOnly(kReadOnlyDepthStencil)` 共享只读深度。粒子在深度测试开启、写入关闭时采样场景深度，按视空间距离差淡出。缺少只读深度能力时使用硬粒子；缺少对应 shader 的后端仍需图像验收。

#### `26-OcclusionCullingApp`：城市街区（G-07、G-08、G-09、G-13）

**场景**：一片高楼林立的城市街区，街道两侧有大量独立的路灯、车辆、指示牌、长椅和空中的电线。相机像车一样沿街道行驶并转过街角。计划在画面角落显示 GPU 性能面板：通过 Core 的 `UISystem::createCanvas` 创建 Overlay 画布，用 `UICanvas::setValue` 发布统计，布局放在资源里。无 UI 后端时仍采集数据并输出日志。

**功能怎么用上**：

- 被近处高楼挡住的远处建筑和街道物件，用遮挡查询加条件渲染跳过绘制（G-07）；
- 性能面板显示各 Pass 的 GPU 耗时，数据来自 timestamp 查询（G-07）；
- 上千个街道物件逐个绘制，各自的变换和颜色常量放在一个大环形常量缓冲里按偏移绑定（G-13）；
- 窗口使用 Flip 交换链和 4×MSAA（G-09）；
- 渲染管线各阶段打了调试分组，资源都有名字（G-08）。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 遮挡剔除（G-07） | 转过街角时，原本被挡住的建筑立即正常出现，画面上不会有物体凭空闪现或消失；性能面板显示的绘制数量随视野变化 | 刚转过街角时建筑延迟几帧才出现（「穿帮」），或绘制数量始终不变 |
| GPU 耗时面板（G-07） | 各 Pass 的耗时稳定，视野里建筑多时不透明 Pass 的耗时明显增加 | 数值全为 0、为负数或剧烈跳动 |
| 大量物件（G-13） | 每个路灯、车辆、指示牌的位置和颜色都正确，帧率明显高于每物体单独一个常量缓冲的旧路径 | 物件颜色串到别的物件上、位置错乱或闪烁，说明偏移没按 256 字节对齐，或环形缓冲覆盖了 GPU 还在读的数据 |
| 窗口 MSAA（G-09） | 空中的电线和指示牌边缘平滑 | 电线断断续续、边缘有锯齿，说明改成「离屏 MSAA + Resolve」后 Resolve 没接上 |
| 交换链（G-09） | 配置里打开 VSync 时转弯平稳无撕裂；关闭 VSync 并允许撕裂时帧率不受刷新率限制；拖动窗口改变大小后画面正常 | 改变窗口大小后画面拉伸或黑屏，日志出现 DXGI 警告 |
| 调试分组（G-08） | 用 RenderDoc 抓一帧，事件树按阴影、不透明、天空盒、透明、后处理、UI 分组，资源都显示名字 | 事件树是平铺的长列表，资源都是匿名的 |

调试分组本身不产生画面，这一项以 RenderDoc 截图作为验证记录。

**当前进度（G-07、G-08、G-09 窗口 MSAA、G-13）**：`26-OcclusionCullingApp` 建立标准场景并调用 `Camera::setOcclusionCullingEnabled(true)`。`OcclusionCuller` 在 Core 内利用历史可见性分类、代理查询和条件渲染，并管理环形常量缓冲；使用 `supportsConstantBufferNoOverwrite` 决定写入策略。默认开启 GPU profiling，`--no-gpu-profiling` 可禁用；穿帮验证默认关闭，需 `--check-culling`。**2027-01-01 复查待补**：① 画面角落的运行时 GPU 性能面板（`UISystem::createCanvas` + `UICanvas::setValue`）尚未实现，目前仅日志输出；② RenderDoc 抓帧截图记录待补；③ `OcclusionCullingBehaviour.cpp` 仍直接 `#include "Render/T3DForwardRenderPipeline.h"` 并 `dynamic_cast<ForwardRenderPipeline *>` 强转具体管线子类（且零散包含 Core 内部子头），违背 §7.1 第 11 条与统一包含规则，需通过 `RenderPipeline` 抽象门面清理。

当前实现及性能基线见 [管线遮挡剔除设计](Pipeline-OcclusionCulling-Design-todo.md) 与 [性能优化记录](OcclusionCullingApp-Performance-Optimization-Plan-todo.md)。旧版同帧对比不覆盖 G-13 的低能力设备或 G-23 的 blit 状态恢复。

<details>
<summary>迁移前的场景、逐物件查询与性能记录（历史数据，非当前执行路径）</summary>

- **场景**：8 × 8 个街区（街区 40 m、街道 14 m），226 栋高楼、768 盏路灯、186 辆车、240 段电线、101 块指示牌，共 1521 个物件，全部由代码生成，局部空间顶点放在一个大顶点缓冲里（每个物件后面跟着它的局部包围盒代理），地面单独一个缓冲；世界偏移 `origin` 与主体着色 `color` 放进 per-object 常量缓冲 `ObjectParams`；带雾和天空色的简单光照 shader（`OcclusionCullingShaders.cpp`）。相机以 9 m/s 沿 1080 m 的环形路线行驶，经过 6 个街角，视线看向前方 10 m；离街角 22 m 内平滑减速到 2.5 m/s，一次转弯约 6～8 秒，方便人眼看楼群从墙后露出。
- **G-07 遮挡剔除**：`OcclusionCullingBehaviour`（相机上的 `CameraBehaviour`，在 `onPostRender` 里用 RHI 直接绘制）每帧按距离从近到远排序，每个物件先取消条件渲染、关深度写入和颜色写入画包围盒代理并包一个 `kBinaryOcclusion` 查询，再以这个查询为谓词画本体。查询按 4 帧轮换，非阻塞地取回上几帧的结果统计可见数量。整个物件 Pass 包一个 `kPipelineStatistics` 查询。代理必须在取消谓词后画，否则会被上一个物件的谓词跳过，查询读到 0。
- **穿帮自动检测**：穿帮通常只有一两帧，人眼不可靠，所以每帧画完后再加一遍 `Culling Check`：每个物件的本体用最终深度做严格小于测试（不写深度、不写颜色、不带谓词），并包一个 `kOcclusion` 查询。画出来的物件在自己赢下的像素上深度正好相等，其余像素在别人后面，所以一个样本都不会通过；有样本通过就说明「本该看见的物件被剔除了」。结果和其它查询一样 4 帧轮换、非阻塞取回，每 2 秒打一行「frames checked / with visible objects culled / since start」。≤ 16 个样本单独记为深度精度误差（楼的墙面和包围盒面重合、与邻楼墙面共面时，代理和本体三角化不同，深度可能差 1 ULP），不算穿帮；后端只有 `kBinaryOcclusion` 时没有样本数，任何命中都算穿帮。  
检测本身的有效性：临时去掉画代理前的 `setPredication(nullptr)`（之前修过的真实 bug），D3D11 上每帧都报 400～590 个物件被误剔，`since start` 全部为坏帧；恢复后为 0。
- **G-07 GPU 计时**：`pipeline->enableGPUProfiling(true)` 打开 `GPUProfiler`，Sample 在管线分组下再加 `City Ground`、`City Objects` 两个作用域，每 2 秒把各段耗时、整帧 GPU 时间、可见数量和 pipeline statistics 打到日志。
- **电线与指示牌（G-09 验证用）**：每条街一侧的路缘上立电线杆（高约 9 m，带横担），每档 3 根细线（半径 2 cm，抛物线下垂），过路口再拉一档横跨街道的线；每个街区角上一根路名牌（两块交叉的绿牌 + 一块红色停车牌），部分街段架一个门架，挂两块带白色条纹的蓝色指示牌。一档电线（含两根杆）或一个牌子算一个物件，同样走代理查询 + 谓词。这些物件追加在车辆之后生成，原有楼群、路灯、车辆的随机布局不变。
- **G-08**：管线自带分组，Sample 再加 `City` / `City Ground` / `City Objects` 分组，顶点缓冲与环形常量缓冲设置了调试名（`City Params` / `City Object Ring CB`）。
- **G-13 环形动态常量缓冲**：所有物件（含地面共 1522 项）的 `ObjectParams`（`gModel` + `gObjectColor`）按 `max(256, constantBufferOffsetAlignment)` 步长连续打包进一个 4 帧轮换的大环形动态常量缓冲 `mRingCB`（`ringSlot == 0` 或不支持 `supportsConstantBufferNoOverwrite` 时用 `discard = true`，其余帧用 `NO_OVERWRITE` 按帧基址写入）。每次绘制先对 VS/PS 槽 1 传入 `ConstantBufferRange{ringFrameBaseOffset + entryIndex * stride, stride}`。能力位不可用时回退每物件独立 `mLegacyObjectCBs[entryIndex]`；并在第 10 帧及每次统计周期结束后的帧末尾（不写颜色、不写深度、关闭谓词）重跑一遍旧路径的逐物件写 CB + 绑定 + 绘制，与新路径做同帧 CPU 提交耗时对比。
- **结果**：D3D11 与 GL4 每帧可见约 50～80 / 1180，IA 顶点约 4.6～4.8 万（全部绘制是 12.7 万），`City Objects` 在 D3D11 上约 6～8 ms、GL4 上约 11 ms（GPU 上逐物件串行等待查询结果的代价，见 G-07 待做），顶层分组耗时之和与整帧 GPU 时间吻合，无丢帧，日志无 error / warning。跑满两个以上街角：GL4 974 帧、D3D11 376 帧（另一次 983 帧）穿帮检测全部为 0，深度精度误差偶尔出现 1 次、2～4 个样本。`Culling Check` 在 D3D11 上约 2～3.5 ms、GL4 上约 7 ms，属于验证开销，不计入剔除收益。  
加入电线与指示牌后（1521 个物件）：每帧可见约 50～90 个，`City Objects` 在 D3D11 与 GL4 上都约 16～17 ms（物件多了约 30%，逐物件串行查询的开销跟着涨，见 G-07 待做）；穿帮检测 D3D11 856 帧、GL4 685 帧全部为 0；日志无 error / warning。**窗口 MSAA（G-09）检查点通过**：D3D11（`FLIP_DISCARD, 2 buffers, MSAA 4x (offscreen + resolve)`）与 GL4 上，远处细到一两个像素的电线连续不断，门架、牌面和白色条纹边缘平滑，条纹与牌面之间没有深度冲突。  
**G-13 检查点与同帧对比通过**：D3D11 与 GL4 均报告 `CB offset 1 (align 256), CB no-overwrite 1`，所有楼群、车辆、路灯、电线、指示牌位置与色彩和改动前完全一致，穿帮检测 D3D11 20 帧（0/20 坏帧）、GL4 7 帧（0/7 坏帧），D3D11 Debug Layer 与 GL Debug Context 均无 error / warning，退出 0 内存泄漏。同帧 1521 物件 CPU 提交耗时对比：D3D11 `offset 22.680 ms (ring write 0.213 ms + bind/draw 22.467 ms)` vs `legacy 47.685 ms`（**2.10x**）；GL4 `offset 20.277 ms (ring write 0.246 ms + bind/draw 20.032 ms)` vs `legacy 46.676 ms`（**2.30x**）。

</details>

#### `28-OITApp`：酒吧吧台（G-10、G-11、G-12）

**场景**：吧台上摆着一排装着不同颜色酒水的玻璃杯和酒瓶，有几只杯子放在缓慢旋转的展示托盘上，彼此前后交错。吧台后方是彩色玻璃装饰窗，一侧是玻璃展柜。相机沿吧台缓慢移动，经过展柜时会靠近。

**功能怎么用上**：

- 玻璃杯、酒瓶和酒水使用逐像素链表的顺序无关透明（OIT）：PS 中写 UAV 构建每个像素的片段链表（G-11），链表头指针缓冲每帧用 `clearUnorderedAccess` 清空（G-12）；
- 彩色玻璃窗使用双源混合，按颜色通道分别控制透过率（G-10）；
- 相机靠近展柜时，用常量混合因子把展柜玻璃整体淡出，避免挡住视线（G-10）。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 顺序无关透明（G-11） | 托盘旋转时，交错的杯子和酒水前后关系始终正确，透过前一只杯子能看到后一只的颜色 | 旋转过程中杯子的前后关系突然跳变，或某只杯子整只消失 |
| 每帧清空（G-12） | 画面干净，杯子移动后原位置不留痕迹 | 出现拖影，并且越来越亮、越来越花，说明上一帧的链表没清掉 |
| 与不透明物体共存 | 吧台、酒瓶标签等不透明部分正常显示 | 不透明部分消失，说明 PS 的 UAV 与 RTV 槽位冲突 |
| 彩色玻璃窗（G-10） | 透过红色玻璃看到的后方物体偏红，透过蓝色玻璃偏蓝 | 所有玻璃只是整体变暗，没有颜色倾向，说明双源混合没生效 |
| 展柜淡出（G-10） | 相机靠近时展柜玻璃平滑淡出，离开时淡入 | 展柜玻璃突然出现或消失，或者始终不变 |

**当前进度（G-10、G-11、G-12）**：已按 [Pipeline OIT 设计](Pipeline-OIT-Design-todo.md) 迁至标准场景与原生 PPLL。`Camera::setTransparentMode` 选择链表或排序透明，管线负责清头指针、构建和合成；酒瓶与托盘玻璃共用 PPLL 材质。彩窗按能力选择双源或乘法回退，展柜由 `Material::setBlendConstant` 控制。可按 `O` 切换透明模式、`P` 暂停、`B` 切换动态合批。G-16 已独立拆出。**2027-01-01 复查待补**：`OITApp::applicationDidFinishLaunching` 在必需 shader 为空时仍直接返回 `T3D_ERR_RES_LOAD_FAILED` 退出，尚未按 §7.1 第 8 条补齐缺 shader 时退回基础场景的安全降级路径。

<details>
<summary>迁移前的 OIT 裸绘实现与历史验收（不作为当前 Sample 的调用示例）</summary>

旧版 D3D11 与 GL4 的彩窗、淡出、透明和遮挡画面通过；D3D11 无拖影，GL4 连续转一圈无 `GL Error`。早期绑定与清除路径如下。

- **场景**：酒吧房间（木地板、墙裙、深色天花板）、吧台与黄铜脚踏杆、5 张高脚凳、吧台后的酒柜和一排酒瓶、3 盏吊灯（灯罩 + 发光灯泡）、带黄铜框的玻璃展柜（里面是奖杯、醒酒瓶和一瓶酒），全部由代码生成，酒瓶、凳子、灯罩、奖杯用旋转体生成，顶点直接是世界坐标，不进引擎场景。3 盏吊灯加展柜顶灯共 4 个点光源。后墙窗洞外是不受光照的明亮庭院：蓝天、白色院墙、绿篱和一排灰色石柱。相机沿 9 个路点做 Catmull-Rom 循环（每段 4.5 秒）：全景 → 旋转托盘 → 走向窗户 → 窗户占满画面 → 远看展柜 → 走近展柜 → 贴近玻璃（约 0.4 m）→ 离开。
- **彩色玻璃窗**：4 × 2 块玻璃嵌在铅条里，红、琥珀、透明、蓝、绿、紫各色，透明那块作对照。`OITBehaviour`（相机上的 `CameraBehaviour`，在 `onPostRender` 里用 RHI 直接绘制）对玻璃用 `(One, Src1Color)` 混合：像素着色器的 `SV_Target0`（GLSL `layout(location = 0, index = 0)`）输出玻璃自身散射的光，`SV_Target1`（`index = 1`）输出按通道的透过率，结果是 `散射 + 背景 × 透过率`。透过率带一点按位置变化的起伏，模拟手工玻璃的厚薄不均。后端没有 `supportsDualSourceBlend` 时打 warning，改用 `(Zero, SrcColor)` 只把透过率乘进背景，没有散射光。
- **展柜淡出**：展柜玻璃用 `(BlendConstant, OneMinusBlendConstant)` 混合，`BlendState` 始终不变。每帧按相机到展柜中心的距离算不透明度 `0.5 × smoothstep(1.7, 3.0, d)`，先 `setBlendConstant` 再 `setBlendState`（顺带验证切换混合状态不会重置常量）；玻璃着色带掠射角反光，远看能看出玻璃的存在。每 2 秒把距离和混合常量打到日志。
- **旋转托盘与 OIT（G-11）**：吧台中段吊灯下放一只用旋转体生成的金属托盘，以 0.5 rad/s 旋转，上面在半径 0.25 m 的圆周上每隔 60° 交错摆着 2 只高脚酒杯（红、白葡萄酒）、2 只矮杯、2 只高杯（各装不同颜色的酒水），中间是一只比杯子高的蓝色玻璃醒酒瓶。杯壁是很薄的透明壳，每个像素会看到前后两层。托盘本体不透明，用普通绘制；玻璃器皿走逐像素链表 OIT：头指针是一张 `R32_UINT` 渲染纹理（u1），节点是带隐藏计数器的结构化缓冲（u2，每个节点 16 字节：颜色、深度、next 指针，容量为屏幕像素数 × 3）。每帧 `setPSUnorderedAccessBuffers(1, {头指针, 节点}, {保持, 0})` 让计数器归零。`supportsUnorderedAccessClear` 为真时，在 `beginPass` 之前用 `clearUnorderedAccess` 把头指针写成 `0xFFFFFFFF`；否则仍用全屏三角形写结束标记，再 `uavBarrier`。然后玻璃 PS 带 `[earlydepthstencil]` / `layout(early_fragment_tests)`，深度测试通过的片段原子加计数器取节点、原子交换头指针插入链表，不写颜色 → `uavBarrier` → 全屏 resolve 对每个像素最多 16 层按深度插入排序，从远到近合成，输出 `(颜色, 透过率)`，用 `(One, SrcAlpha)` 混合到场景上。后端没有 `supportsPixelShaderUnorderedAccess` 时打 warning，改用普通 Alpha 混合（会有排序错误）。第一次绘制时故意在 u0 绑一次，确认与颜色输出冲突的绑定被拒绝。相机路径在全景之后加了一个看托盘的路点（约第 7 秒最近），共 9 个路点。

</details>

#### `30-ClearColorMRTApp`：双附件透明累积与清屏对照（G-16）

**当前进度**：已从旧 `28-OITApp` 拆出并完成 [Core 迁移](samples/ClearColorMRTApp-Core-Migration-todo.md)。双附件 WBOIT 用不同的初值累积酒瓶颜色和透过率；`ClearColorMRTBehaviour` 提供以下对照：

- `1` 正常：RT0 全零（含 Alpha），RT1 全一。玻璃颜色和透过率应稳定。
- `2` / `3` 错误对照：分别模拟 Alpha 写死为 1、所有附件统一清零，用于识别错误清屏的画面差异。
- `4` 矩形清除：观察投影矩形内外的颜色和边界，矩形外不应被清除。

第 2 帧通过 Core 门面执行 23 项自检，历史结果见 §7.4。`20-ComputeApp` K38 负责清屏底层状态与负向契约，K40 负责 G-21 的超限、空槽、附件兼容与双源混合单颜色输出契约，二者均不代替本画面。

#### `29-TextureUpdateApp`：动态纹理更新数字展厅（G-15）

**场景**：深色网格地板的半圆弧室内展厅，共 6 座带彩色标识台面的独立展台。全部渲染由 `ForwardRenderPipeline` + `Material` + `Mesh` / `Geometry` 驱动，Sample 代码不主动调用任何 `RHIContext` API；相机沿预设 Catmull-Rom 路径从全景起手，依次巡航到 6 座展台正前方特写并循环。详细设计与分工见 [`Texture-Update-Core-And-Sample-Design-todo.md`](Texture-Update-Core-And-Sample-Design-todo.md)。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 展台 1：非对齐 `kDynamic` 2D（`61×37`，`rowPitch=300`） | 橙色 1px 边框竖直整齐、红色十字准星成严格直角、青色扫描条垂直平移 | 画面斜切、错行、边框锯齿错位（说明未按 `RowPitch` 逐行拷贝） |
| 展台 2：`kStatic` 2D 多 Mip 局部更新 + 非紧凑 `rowPitch` | 左右两块画布分别为 Mip 0 / Mip 1，棋盘背景完好，带白边的亮块平稳移动 | 亮块拖影、背景花屏，或 Mip 1 画布未随更新变化 |
| 展台 3：BC3 压缩纹理块对齐局部 + Mip 1 更新 | 左右两块画布棋盘背景清晰，局部方块与 Mip 1 块按周期变色 | 压缩块错乱、彩噪花块，或 Mip 1 区域位置错位 |
| 展台 4：`Texture2DArray` 多层多 Mip 独立更新 | 左屏（slice 0）静态蓝底红十字、中屏（slice 1）绿框内同心圆涟漪流动、右屏（slice 2 mip 1）色彩渐变平滑流动 | 串层污染、静态十字被覆盖，或三屏显示同一张图 |
| 展台 5：`Texture3D` 体积核心局部更新 + 自定义 `rowPitch`/`depthPitch` | 左侧 3 层悬浮固定高度切片中仅中层中心有脉动方块，右侧上下扫动的水平切片进入中间段才显露核心脉动方块 | Z 轴错层、切片花屏，或外围区域被污染 |
| 展台 6：`Cubemap` 面/Mip 局部更新 | 双金属球（左 Mip 0 锐利、右 Mip 1 柔和）清晰反射 6 色展厅环境、`+Z` 面移动高光点与 `+Y` 面 Mip 1 顶光周期变色 | 球面黑块、面索引错乱，或高光静止不动 |

**当前进度（覆盖 G-15）**：`source/Samples/29-TextureUpdateApp` 已落地，D3D11 与 GL4 实机运行并截图验收上述 6 项检查点一致；第 2 帧在 `onRender`/`onPostRender` 中完成一次引擎层读回与负向自检（D3D11 `PASS=18, FAIL=0, SKIP=0`；GL4 `PASS=17, FAIL=0, SKIP=0`），staging 池正常回收无泄漏。

#### `32-HiZOcclusionApp`：黄昏海港码头与集装箱货场（G-19）

**场景**：黄昏夜色下的海港集装箱码头，包含动态波纹海面、混凝土栈桥、多组色彩分明的工业集装箱叠堆、高耸跨港的黄色龙门吊、东侧红白灯塔与旋转光束、两座旋转雷达、4 架沿不同三维轨迹往复穿梭遮挡的高亮巡检无人机，以及北侧指挥中心屋顶高架的双路实时安防监控巨幕。主相机沿 6 路点闭环高空全景路线平滑巡航。全程由 Core 门面驱动（`Camera` + `RenderTarget` + `Texture::applySamplerDesc` + `Texture::copyTo` + `ForwardRenderPipeline`，零直调 `RHIContext`），在不支持 `supportsSamplerMinMax` 的后端自动降级为 4-tap 软件归约并打一次 warning，无 HLSL/GLSL 时安全降级为基础光照场景（满足 §7.1 第 8 条）。

**功能怎么用上**：

- 前置线性深度相机（`order=20`）每帧输出 256×256 `R32_FLOAT` 线性深度，随后 5 级 Hi-Z 金字塔降采样 Pass（`256→128→64→32→16→8`）通过 `Texture::copyTo` 在相邻 mip 间同步只读源纹理，并分别绑定 `SamplerReductionMode::kMax` 与 `SamplerReductionMode::kMin` 采样器实现**单次 `SampleLevel` 硬件归约**；
- 主场景着色器利用硬件归约得到的 `HiZMax - HiZMin` 深度跨度在龙门吊、灯塔、集装箱前景剪影边缘叠加夕阳轮廓散射光（若归约退化为平均则 `maxZ == minZ`、轮廓光消失）；
- 西、东两台港口安防相机（`order=10, 11`）各自渲染到 256×256 RT，主相机 `onPreRender` 通过 `Texture::copyTo(..., TextureBox{16,16,0,224,224,1}, dstX, dstY)` 将两路实时画面的核心子区域纯 GPU 拼装进 512×256 指挥中心监控巨幕的左右半幅，巨幕底栏同步显示实时 `Min-Z` / `Max-Z` / `Max-Min` 三联深度态势条。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 硬件 Min/Max 归约轮廓光（G-19） | 龙门吊横梁/立柱、集装箱叠堆与红白灯塔的前景剪影外缘有清晰稳定的夕阳轮廓光，巨幕底栏三联条中黄色 `Max-Min` 精确勾勒出全港剪影，青色 `Min-Z` 紧贴前景、橙色 `Max-Z` 覆盖背景 | 轮廓光消失或 `Max-Min` 态势条全黑（归约未生效或退化为普通平均），或 `Min-Z` 与 `Max-Z` 画面完全相同 |
| 子区域 GPU 拷贝拼装巨幕（G-19） | 指挥中心屋顶监控巨幕左右半幅分别正立显示西/东两路实时港口画面，无人机穿行与灯塔光束旋转同步更新，两路画面间分界利落无错位串色 | 大屏半边黑屏、左右互相覆盖、画面上下颠倒，或画面停在第一帧不动 |
| 穿梭无人机遮挡与动态连续性 | 4 架发光无人机在集装箱与龙门吊间连续穿梭，被挡住时正确消失、擦过边缘时 Hi-Z 轮廓响应同步变化 | 无人机静止、穿透遮挡，或深度同步滞后产生错位重影 |
| 跨后端一致性与降级路径 | D3D11 与 GL4 主画面、轮廓光、双路巨幕及底栏三联态势条方向与观感完全一致；不支持硬件 Min/Max 时自动回退 4-tap SW 归约且不黑屏 | GL4 大屏画面倒置、矩阵炸裂，或无能力后端黑屏崩溃 |

**当前进度（覆盖 G-19）**：`source/Samples/32-HiZOcclusionApp` 已实现并接入 `source/Samples/CMakeLists.txt`，D3D11 与 GL4 实机运行（~90 FPS）并人眼截图验收上述 4 项检查点全部成立且双后端画面像素级一致；第 3 帧触发、第 5 帧完成 23 项读回与负向契约自检，D3D11 与 GL4 均 `PASS=23, FAIL=0, SKIP=0`（全部 `mode=HW_MINMAX`，4×4→2×2 精确浮点值误差 `0.00000`，场景 Hi-Z `mip 2` `violations=0, edgeTexels=428, peakSpread=0.752`，全部子资源/多 mip/2DArray/同资源跨 slice/Cubemap 单面/BC3 块对齐拷贝 `mismatched=0`）。**2027-01-01 复查待修**：`HiZOcclusionApp::onFrameTick` 当前由 `HiZHarborBehaviour::onUpdate()` 触发，导致 `scheduleReadbacks()` 里的 `map()` 落在 `beginRender` / `endRender` 之外（G-25 回归已观察到 11 项 GPU 读回因此 `SKIP`），需改为在渲染帧内安全点（如主相机 `onPostRender`）发起读回。

#### `33-ReversedZApp`：高空海峡大桥与远山航空观测站（G-18）

**场景**：横跨 24 km 辽阔海峡的航空观测站、双塔斜拉跨海大桥（双向发光车流与紧贴桥面 0.08 m 的黄白车道标线）、海峡巡逻船、3.5 km 外对岸国际空港（贴面仅 0.25～0.35 m 的黑白红黄跑道斑马线、5 座摩天大楼正面金白垂直幕墙肋条与红色警示带、航空管制塔与旋转雷达、高空盘旋巡航飞行器）以及 6～11 km 远岸雪顶群山，配合兼容 Standard-Z / Reversed-Z 的渐变大气天穹天空盒与太阳方向光阴影。主相机以 `near = 0.05 m, far = 50000 m`（1,000,000:1 近远比）沿 6 路点闭环 Catmull-Rom 路径从观测台高架双联望远对比巨幕起手，掠过跨海大桥并高空远眺对岸空港后回转。全程由 Core 门面驱动（`Camera::setUseReversedZ` + `ForwardRenderPipeline` + `RenderTexture` + `RenderTarget` + `Skybox` + `DirectionalLight` + `FrustumBound`，零直调 `RHIContext`），无 HLSL/GLSL 或不支持 `supportsReversedZ` 时安全降级为 Standard-Z（满足 §7.1 第 8 条）。

**功能怎么用上**：

- 主相机（`order = 30`）开启 `setUseReversedZ(true)`，在 D3D11 / GL4（`glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)`）上统一使用 `[1 near, 0 far]` 浮点深度（自动选用 `D32_FLOAT_S8X24_UINT`）与自动反转的深度比较函数、清屏值 `0.0` 和视锥 Near/Far 平面；
- 观测台正前方高架双联望远对比巨幕由两台同视角、同 `near = 0.05 / far = 50000 / fov = 22°` 实时相机驱动，瞄准 3.5 km 外国际空港跑道标线与摩天大楼幕墙：左屏（红色告警顶条，`order = 10`）关闭 Reversed-Z 使用传统 Standard-Z `D24_UNORM_S8_UINT`；右屏（绿色稳定顶条，`order = 11`）开启 Reversed-Z 使用 `D32_FLOAT_S8X24_UINT`。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 双联望远巨幕同帧对比（G-18） | 左屏（红顶条 Standard-Z D24）中 3.5 km 处摩天大楼金白幕墙与跑道斑马线出现明显撕裂、吞没与 Z-fighting，远山雪帽出现锯齿断层；右屏（绿顶条 Reversed-Z D32F）中每一条金白幕墙、红警示带、跑道斑马线与雪山界线均锐利完整、零闪烁 | 两屏同样撕裂（Reversed-Z 未生效或仍用 D24 / 经 `[-1,1]` 重映射相消），或右屏全黑/前后遮挡反转（比较函数或清屏深度未反转） |
| 主视角百万级近远比飞越（G-18） | 贴近观测台护栏（数米）到跨海大桥双黄线（1 km）、对岸空港跑道与摩天大楼（3.5 km）再到 11 km 远山雪帽，全程无 Z-fighting、无远平面误裁剪 | 远景建筑或雪帽消失（`FrustumBound` 裁剪平面未适配 Reversed-Z），或桥面标线与大楼幕墙闪烁 |
| 大气天空盒与方向光阴影共存 | 天空盒正确绘于最远平面（`z = 0.0`）不遮挡任何近远景物体，桥塔/观测站受方向光照明与阴影正常 | 天空盒覆盖全部前景物体（未适配 `tiny3d_ProjectionParams.zw`），或阴影贴图被误切到 Reversed-Z 导致阴影全黑/翻转 |
| D3D11 / GL4 跨后端一致性 | D3D11 与 GL4 主场景、双联巨幕画面朝向、颜色与精度对比表现完全一致，日志均打印 `supportsReversedZ=1, usesZeroToOneDepth=1` 且 0 error / 0 warning | GL4 巨幕上下倒置、画面裁切错误，或未启用 `glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE)` 导致深度被截断 |

**当前进度（覆盖 G-18）**：`source/Samples/33-ReversedZApp` 已实现并接入 `source/Samples/CMakeLists.txt`，D3D11 与 GL4 实机运行并多视角人眼截图验收上述 4 项检查点全部成立且双后端画面一致；第 3 帧触发、第 6 帧完成 9 项契约与 GPU 读回自检，D3D11 与 GL4 均 `PASS=9, FAIL=0, SKIP=0`（`C07` 3500 m 处相距 0.20 m 双板读回：Reversed-Z `green=576/576, redBleed=0` vs Standard-Z D24 `green=0, redBleed=576`；`C08` 天空盒远平面遮挡 `centerOccluded=576/576, cornersSky=4/4`；`C09` 主相机自动选用 `E_PF_D32_FLOAT_S8X24_UINT`）。回归验证：`12-ShadowApp`、`25-PointLightShadowApp`、`27-SoftParticleApp`、`16-SkyboxApp` 在 D3D11 与 GL4 截图无回归，`20-ComputeApp` 均 `38 passed, 0 failed, 0 skipped`。

#### `37-MSAAResolveApp`：广播导播室与虚拟演播厅（G-24）

**场景**：一座设有高架金属龙门架与导播控制台的广播导播室，实时监看隔离层中的两座旋转虚拟演播厅（演播厅 A 为高对比白/金星轨旋转雕塑、珊瑚红细针阵列与高频斜条纹标定板；演播厅 B 为暖橙琥珀特写雕塑）。主相机首 4 秒停留在全景正中机位完整展现五块监视器屏幕，随后沿 4 路点 Catmull-Rom 路径平滑推近左/中大屏、中/右大屏与下排导播台双联小屏。全程仅使用 Core 门面（`Camera` + `RenderTexture` + `RenderTarget` + `Material` + `T3D_GRAPHICS.blit`，零直调 `RHIContext`），Shader 离线跨编译覆盖 `hlsl` / `gl4` / `gles3` / `msl_osx` / `msl_ios`。

**功能怎么用上**：

- 上排三联高架大屏同机位渲染演播厅 A：左大屏（翡翠绿顶条）直接将 4× MSAA 颜色 RT `Studio_MSAA4x_DirectSrc` 绑给监视器材质（**全程零 `blit`**，靠 RHI 首次读取按需解析自动同步最新像素）；中大屏（天蓝顶条）在 `onPostRender` 中显式调用 `T3D_GRAPHICS.blit` 解析到单采样 RT 作严格逐像素对照；右大屏（橙红顶条）使用 1× 单采样 RT 凸显抗锯齿差异；
- 下排导播台双联小屏共用**同一张** 4× MSAA RT `Shared_Dynamic_MSAA4x`，按相机顺序在同帧内执行「Order 14 写 1（冷蓝广角）→ Order 15 材质直采读 1 → Order 16 再写 2（覆写暖橙特写）→ Order 17 材质直采读 2」。

| 检查点 | 正确的效果 | 出错时通常看到 |
|---|---|---|
| 4× MSAA 零 blit 材质直采 vs 显式 blit（G-24） | 上排左屏（翡翠绿）与中屏（天蓝）画面亮度、动态旋转节奏与边缘平滑度完全一致，无黑屏、无静止卡帧、无 1 帧滞后 | 左屏全黑（GL4 未解析）或比中屏慢 1 帧 / 停留在旧画面（D3D11 脏副本未按需解析） |
| 4× MSAA vs 1× 抗锯齿差异（G-24） | 上排左/中屏（4×）的细长星轨杆与高频斜条纹边缘柔和连贯，右屏（1×）明显出现阶梯锯齿与闪烁 | 三块大屏锯齿完全一致（MSAA 未生效或 Resolve 回退成单采样点取） |
| 同帧共享 4× RT 双写双读（G-24） | 下排左屏（青色）实时显示冷蓝广角星轨、右屏（琥珀橙）同帧实时显示暖橙特写雕塑，互不串色、同步旋转 | 下排双屏内容相同（二次写入未置脏导致读 2 命中陈旧 Resolve 缓存）或其中一屏全黑 |
| 跨后端一致性（D3D11 / GL4） | D3D11 与 GL4 五块监视器朝向、色彩与动态表现完全一致，日志 0 error | GL4 监视器画面倒置、黑屏或报错 |

**当前进度（覆盖 G-24）**：`source/Samples/37-MSAAResolveApp` 已实现并接入 `source/Samples/CMakeLists.txt`，D3D11 与 GL4 实机运行（~220 FPS）并人眼截图验收上述 4 项检查点全部成立且双后端一致；第 2～6 帧完成 6 项纯 Core 门面 GPU 读回自检，D3D11 与 GL4 均 `6 passed, 0 failed, 0 skipped`（`C02` 4× 直采 vs 显式 Blit `meanAbsDiff=0.000`、`C03` 帧 3/4 交替写无滞后、`C04` 同帧冷蓝/暖橙双写双读、`C05` 4× vs 1× 边缘差异像素 `3742` / `3733`、`C06` `resize(48, 32)` 后直采读回精确匹配）。

### 7.4 补充的数据校验

> 本节为历史验收记录，数值校验只补充画面。新增可视化能力按 §7.1 / §7.2 独立建样例；纯 RHI 负向契约与无画面的状态机按 §7.1 第 11 条例外处理。`20-ComputeApp` 的 36 / 37 / 38 是不同时点全套用例统计，不是 K37 / K38 / K39 各自的断言数。

异步读回按实际提交与消费帧记录；不得将旧实现的性能数字当作当前管线的验收门槛。

| 条目 | 所在 Sample | 校验内容 |
|---|---|---|
| G-07 | `26-OcclusionCullingApp` | 迁移前记录：顶层 timestamp 分组之和与整帧 GPU 时间相差 < 0.01 ms；当前管线另按 profiling 与 `--check-culling` 开关记录 |
| G-13 | `26-OcclusionCullingApp` | 迁移前同帧 CPU 提交耗时：D3D11 `22.680 ms` vs `47.685 ms`（2.10x）；GL4 `20.277 ms` vs `46.676 ms`（2.30x）。不是当前 Core 的固定对比用例 |
| G-14 | `31-ReflectionProbeApp` | 第 3 帧对 Cubemap 缩放 blit 负向契约（越界 mip/slice、层数不匹配、`kImmutable`、同资源、负偏移）、64²→16² 6 面 RGBA8 缩放、64²→8² 单面指定（`face 4 → face 2` 且不污染 `face 0`）、64²→16² `RGBA8 → RGBA16F` 跨格式缩放及实时探针 `16²` 漫反射 Cube 6 面朝向均值做 GPU 读回校验。**已实现**：D3D11 与 GL4 均 `8/8` PASS，两后端 6 面均值逐通道一致 |
| G-15 | `29-TextureUpdateApp` | 第 2 帧对 6 座展台（含 Booth 1 `kDynamic -> blitTo -> map`、多 Mip、BC3、2DArray、3D、Cubemap）及原 `06-TextureApp` 61×37 读回冒烟做逐字节 GPU 读回校验与引擎层负向校验。**已实现**：D3D11 18/18 PASS、GL4 17/17 PASS，全部 `mismatched=0`（纯 RHI `writeBuffer` 拒绝纹理契约归位 `20-ComputeApp` `K37`） |
| G-16 | `30-ClearColorMRTApp` / `20-ComputeApp` K38 | 第 2 帧通过 Core 检查 Camera RGBA、按附件和矩形清除、3 附件 MRT（RGBA8 / RGBA16F / R32_UINT）、多 mip 与 depth-only RT。专项记录 D3D11 / GL4 均 23/23 PASS；K38 覆盖独立写掩码、scissor 与负向契约，当时全套 37/37 |
| G-17 | `20-ComputeApp` K39 | 活动设备健康态、能力读取（GL4 实测 WGL `WGL_LOSE_CONTEXT_ON_RESET_ARB` 与 dummy/window 共享上下文 `GL_RESET_NOTIFICATION_STRATEGY == GL_LOSE_CONTEXT_ON_RESET` 一致）、普通 API 错误不误报、Mock 跨线程首次根因保留、4 线程并发竞争无撕裂、幂等消费及 Agent 回调 / 退出策略。**已实现（单线程与 RHI 线程双模式）**：D3D11 与 GL4 四组组合均 `42/42` PASS；GL4 回归 `29-TextureUpdateApp` `17/17` PASS。未验证受控环境真实 TDR 重置与在线资源重建 |
| G-19 | `32-HiZOcclusionApp` | 第 3 帧提交、第 5 帧读回校验 23 项：6 项负向契约（`IsComparison + kMin/kMax` 互斥拒绝且不破坏原采样器、`copyTo` `kImmutable`/同资源重叠/跨格式/越界/BC3 非 4×4 对齐拒绝）；已知 4×4 `R32_FLOAT` 图案经硬件 `kMin`/`kMax` 采样器单次 `SampleLevel` 降采样至 2×2 的精确浮点值读回（期望 `[0.10, 0.20, 0.05, 0.25]` 与 `[0.90, 0.80, 0.95, 0.75]`）；真实港口场景 Hi-Z `mip 2`（64×64）全局 `minZ <= maxZ` 不变式与剪影深度跨度检验；`copyTexture` 2D 局部盒 + `dstX/dstY`、2D 3 级 mip 整链（64/32/16）、2D→2DArray 指定层 + 同资源 `slice0→slice1`、Cubemap `face4(+Z)→2D`、BC3 4×4 块对齐局部盒逐字节读回。**已实现**：D3D11 与 GL4 均 `23/23` PASS（`maxErr=0.00000`、`mismatched=0`、双后端场景 `edgeTexels=428, peakSpread=0.752` 一致） |
| G-18 | `33-ReversedZApp` | 第 3 帧开启验证双相机、第 4 帧调度异步读回、第 6 帧完成 9 项校验：`C01` `supportsReversedZ` / `usesZeroToOneDepth` 能力位；`C02` `perspectiveReversedZ_RH/LH` 近远映射（1→0）及 4000 m vs 4000.1 m FP32 分辨力对比（Reversed-Z `3.129e-10` 可分 vs Standard-Z `0.000e+00` 塌陷）；`C03` `orthographicReversedZ_RH/LH`；`C04` `reverseCompareFunction` 全 8 枚举映射与对合性；`C05` `Camera` 开关与 `getEffectiveClearDepth()` 契约；`C06` `FrustumBound` 6 平面在 Reversed-Z / Standard-Z 下 7 组近/远/极远/外部点裁剪一致性；`C07` 隔离层 3500 m 处相距 0.20 m 绿前板/红后板 GPU 读回对比；`C08` 天空盒远平面 `z=0.0` 不遮挡前景读回；`C09` 主相机自动选用浮点深度格式（`E_PF_D32_FLOAT_S8X24_UINT`）并与方向光阴影共存。**已实现**：D3D11 与 GL4 均 `9/9` PASS（`C07` Reversed-Z `green=576/576, redBleed=0` vs Standard-Z D24 `green=0, redBleed=576`） |
| G-21 | `20-ComputeApp` K40 | 0/1/8/9 颜色附件、空槽拒绝、越界子资源读写保护、空 RT、颜色/深度用途错配、非法 mip/slice（含 `mipCount > 1` 与 `uint32_t` 回绕）、尺寸/层数/MSAA 采样数与质量不匹配、非法 `setRenderTarget` 不破坏旧绑定（绿屏哨兵读回）、合法 depth-only / Cube 单面 / `mip1+depth` / 8-MRT 批量清屏读回 / 4× MSAA 同质、双源混合单颜色输出两层校验（`setBlendState` 与 `render`）。**已实现（RHI 线程模式）**：D3D11 与 GL4 全套均 `39/39` PASS；回归 `30-ClearColorMRTApp` 均 `23/23` PASS、`28-OITApp` 0 error/warning、`25-PointLightShadowApp` Cube mip 0 / mip 2 读回 `[PASS]` |
| G-22 | `20-ComputeApp` K41 | 非法 Cube/CubeArray 与 1D/2D/3D/RT 超长 mip 链同步拒绝与同名重试；`65536×65536` 真实后端创建失败（单线程直接返回 `nullptr`；RHI 线程 `kPending → kFailed / isInvalidated()`、失败通知、`getResource` 屏蔽、7 类消费 API 拒绝、同名自动驱逐缓存重试并渲染读回）；自动完整 mip 链 `1024²→256²→1024²`（`11→9→11` 级 + 底级 mip 读回）；显式 mip 超限拒绝且不提前返回；Cube 非正方形及 `65536×65536` 真实后端 `resize` 失败事务性回滚（原尺寸、原 GPU 像素内容、原 SRV 缩放 blit、原 RTV 继续绘制全验证，合法重试成功）。**已实现（单线程与 RHI 线程双模式）**：D3D11 与 GL4 四组组合均 `40/40` PASS；回归 `29-TextureUpdateApp`（D3D11 18/18、GL4 17/17）与 `25-PointLightShadowApp` 均通过 |
| G-23 | `20-ComputeApp` K42 | 3-MRT + 非零偏移（256B 对齐）PS b0 + 缩放/跨格式 blit（含独立目标与直接 blit 到当前绑定 MRT attachment 0）后不重绑直接绘制逐附件读回；GS 隔离 + 跨阶段/高槽位冲突 SRV（VS `t0` / PS `t0` / PS `t9`）暂清与恢复；PS UAV `u1` 保留 + 冲突 CS UAV `u0` 暂清与恢复；假谓词下缩放与直接拷贝 blit 均无条件执行且原谓词保持生效；提交时子资源快照（目标 RT / 源 RT 连续换面及全零 `{0,0,0,0}` 6 面 Cube 默认态快照后立刻改单面，未选面与未选 mip 不被污染）。**已实现（单线程与 RHI 线程双模式）**：D3D11 与 GL4 四组组合均 `41/41` PASS，K42 期间 D3D11 Debug Layer 与 GL4 Debug Context 均 0 新增警告；回归 `31-ReflectionProbeApp` D3D11 与 GL4 均 `8/8` PASS |
| G-25 | `20-ComputeApp` K44 | RGB24 / BGR24 奇数宽、padding 行距与局部上传逐字节往返；RGBA8 自动 mip 成功、无标志调用失败、UINT 格式创建失败；深度整面成功 / 局部失败；BC 对齐成功 / 非对齐失败 / 边缘 mip 整面成功；整数同尺寸 blit 读回成功、缩放失败；默认整资源与显式 `mipCount > 1` 逐级拷贝，局部多 mip 拒绝。**已实现（RHI 线程模式）**：D3D11 与 GL4 全套均 `43/43` PASS；回归 `29-TextureUpdateApp`（D3D11 18/18、GL4 17/17）、`25-PointLightShadowApp` Cube mip 0 / mip 2 读回 `[PASS]`；`32-HiZOcclusionApp` 提交与负向 11 PASS，GPU 读回因 `map()` 时序 SKIP |
| G-24 | `37-MSAAResolveApp` / `20-ComputeApp` K45 | `37-MSAAResolveApp` 第 2～6 帧纯 Core 门面 6 项自检（`C01` 4× 能力位、`C02` 4× 无 blit 直采 vs 显式 blit `meanAbsDiff=0.000`、`C03` 帧间交替写无 1 帧滞后、`C04` 同帧共享 4× RT 写 1 读 1 再写 2 再读 2、`C05` 4× vs 1× 边缘抗锯齿差异、`C06` `resize(48,32)` 后直采）；`20-ComputeApp` K45 补充 10 项纯 RHI 契约（含不重绑 SRV 同帧二次写入、中心斜边亚像素灰阶 `1x=(0,0,0)` vs `4x=(127,127,127)`、`RGBA16F` / `RGBA8_SRGB` / `UINT` 拒绝、2-MRT 4× MSAA、假谓词、活跃 RTV+SRV Hazard 隔离与切走后自动恢复、非法 resize 回滚、4× 深度+颜色 RT）。**已实现（RHI 线程模式）**：D3D11 与 GL4 下 `37-MSAAResolveApp` 均 `6/6` PASS（双后端截图验收一致），`20-ComputeApp` 全套均 `44/44` PASS；回归 `19-PostProcessingApp` 与 `23-HDRApp` 均 0 error |

### 7.5 场景资源从哪来

#### 7.5.1 初始资源清单与工具链进度

以下为最初规划时的资源基线，不是当前仓库完整盘点：

| 类别 | 现有内容 | 位置 |
|---|---|---|
| 模型 | 1 个乌龟 FBX；内置的 cube、sphere、capsule、cylinder、plane、quad | `assets/samples/raw/`、`assets/editor/builtin/meshes/` |
| 贴图 | `blocks.png` 一张；默认天空盒 | `assets/samples/textures/`、`assets/editor/builtin/textures/` |
| 代码生成的网格 | `12-ShadowApp` 等 Sample 在代码里手写顶点，用 `SubMesh::create` 建网格；`Samples/Common/SampleMeshes.cpp` 目前是空文件 | `source/Samples/` |

资源导入链路是：原始文件放在 `assets/samples/raw/`，用 `mconv` / `imgconv` 转成 `.tmesh` / `.ttex` 放进 `assets/samples/meshes/`，构建时由 `14-ResourceApp` / `16-SkyboxApp` 的 POST_BUILD 调 `bundlebuilder` 打成共享的 `assets/samples/bundle`。这条链路对新场景有四个限制：

1. `mconv` 只能导入 FBX，没有 glTF / OBJ 导入（glTF 已在 `Tiny3D-Capability-Status-todo.md` GAP-10 登记）；
2. `imgconv` 已支持 `--compression` 的 `none`、BC1 / BC3 / BC4 / BC5 / BC7；显式选择输出编码后，`--srgb` 对 none / BC1 / BC3 / BC7 生效。未指定编码时保持旧版 UNORM 输出，BC4 / BC5 固定线性。浮点 `.hdr` / `.exr` 导入与 BC6H 编码仍待补，不阻塞普通 sRGB + BC 贴图；
3. Git LFS 只追踪 `dll` / `lib` / `dylib` / `so`，模型和贴图会直接进 Git 历史；
4. 所有 Sample 共用一份 bundle，`build-vs2019-x64-debug.bat` 已经为此关掉了并行构建。新 Sample 继续往里加，打包时间和冲突都会增加。

#### 7.5.2 获取方式

两种来源结合使用：

1. **在代码里生成**：建筑外壳、地形、货架、玻璃杯这类形状规则、需要精确控制尺寸和布局的物体，在 Sample 代码里生成。好处是不占仓库体积、没有许可证问题，而且布局可控。比如遮挡剔除需要「近处高楼正好挡住远处街区」，用代码摆放最容易做到。
2. **使用 CC0 公共素材**：树木、汽车、路灯、帐篷这类形状复杂的物件，以及砖墙、沥青、木材这类写实贴图和 HDR 环境图，从 CC0 素材库下载。CC0 允许修改、再分发和商用，不要求署名。

| 来源 | 内容 | 许可证 | 可用格式 | 适合的场景 |
|---|---|---|---|---|
| [Kenney](https://kenney.nl/assets) | 低多边形模型套件：City Kit (Commercial)、City Kit (Roads)、Car Kit、Nature Kit、Survival Kit 等 | CC0 | FBX、OBJ、glTF | 城市建筑、路灯、车辆、树木、岩石、栅栏、帐篷、篝火 |
| [Poly Haven](https://polyhaven.com) | HDR 环境图、写实 PBR 贴图、扫描模型 | CC0 | HDRI 为 `.hdr` / `.exr`；模型为 glTF、FBX、Blend | 夜景和展厅的环境图、展厅里的写实展品 |
| [ambientCG](https://ambientcg.com) | 写实 PBR 贴图（颜色、法线、粗糙度等） | CC0 | 按分辨率打包的 JPG / PNG | 砖墙、沥青、混凝土、木箱、金属 |

Quaternius 的早期套件是 CC0，但较新的套件改用了自有许可证（Quaternius Asset License），**不能默认当作 CC0**，使用前要逐个核对。

#### 7.5.3 各 Sample 的候选资源方案（非已导入清单）

| Sample | 代码生成 | CC0 素材 | 依赖的工具链改动 |
|---|---|---|---|
| `23-HDRApp` | 街道两侧的建筑外壳、路面、霓虹招牌面片 | ambientCG 的砖墙、沥青贴图；Kenney 路灯；Poly Haven 夜景 HDRI | sRGB + BC 输出已具备；HDRI 仍依赖浮点源导入 |
| `25-PointLightShadowApp` | 仓库房间、货架、木箱、监控屏幕 | ambientCG 的混凝土、木材贴图 | `imgconv` 已支持 sRGB 输出（G-02） |
| `CascadedShadowApp` | 用噪声生成的高度场地形网格 | Kenney Nature Kit 的树木、岩石、栅栏 | 无 |
| `31-ReflectionProbeApp` | 展厅房间、转台、灯箱、展台上的金属球和圆环 | Kenney Car Kit 的车（低多边形），或 Poly Haven 的写实模型 | 写实模型若只有 glTF 版本，需先在 Blender 里转成 FBX |
| `27-SoftParticleApp` | 地面、帐篷（三棱柱）、粒子贴图（柔边圆形与噪声纹理，可在代码里生成） | Kenney Survival Kit 的篝火和帐篷；Kenney Nature Kit 的树 | 无 |
| `26-OcclusionCullingApp` | 城市街区布局、高楼外壳（高度不一的长方体）、电线 | Kenney City Kit (Commercial) 的建筑；City Kit (Roads) 的道路和路灯；Car Kit 的车辆。上千个物件复用这几十种模型，但每个都单独绘制（G-13 需要逐个绘制，不能用实例化） | 无 |
| `28-OITApp` | 玻璃杯、酒瓶（用旋转体 / lathe 生成）、吧台、展柜、彩色玻璃窗 | ambientCG 的木材贴图（吧台） | 无 |

#### 7.5.4 落地要求

1. **先做导入试验。** 正式开工前，从 Kenney 和 Poly Haven 各取一个 FBX 模型走一遍 `mconv` → `bundlebuilder` → 加载显示，确认顶点、UV、材质和贴图引用都能正确导入。`mconv` 目前只用乌龟模型验证过，第三方 FBX 的材质引用方式可能不同。
2. **代码生成的网格放进公共库。** 在 `Samples/Common/SampleMeshes.cpp`（目前为空）里实现长方体（带平铺 UV）、高度场、旋转体、三棱柱等生成函数，各 Sample 共用，不要每个 Sample 各写一份 `SubMesh::create`。
3. **只提交用到的文件。** 不把整个素材包压缩文件放进仓库，只提交实际用到的模型和贴图；贴图优先用 1K 分辨率，HDRI 优先用 1K 或 2K。
4. **记录来源。** 每个第三方素材目录下放一个 `SOURCE.txt`，写明素材名、来源 URL、作者、许可证和下载日期，并保留素材包自带的许可证文件。CC0 虽然不要求署名，但来源要可追溯，方便以后核对或替换。
5. **补 LFS 规则。** 为 `assets/samples/raw/` 下的 `*.fbx`、`*.png`、`*.jpg`、`*.hdr`、`*.exr` 增加 Git LFS 追踪规则，避免二进制资源直接进 Git 历史（2027-01-01 复查：`.gitattributes` 当前仅追踪 `dll` / `lib` / `dylib` / `so`，尚未补充）。转换后的 `.tmesh` / `.ttex` 和 bundle 是否也走 LFS，按体积再定。
6. **新 Sample 用自己的 bundle。** 新 Sample 的资源打进各自的 bundle 目录（如 `assets/samples/<AppName>/bundle`），不再往共享 bundle 里加，避免继续放大打包时间和并行构建冲突。

---

## 8. 剩余未实现项优先级排期清单（后续逐项实现）

> **统计基准**：2027-01-01 文档与代码全量复查。
>
> **范围说明**：本清单涵盖 **Core / RHI / D3D11 / GL4 / 工具链 / Sample** 中按文档设计尚未实现或尚未闭环的全部项目，**不包含 Vulkan / Metal / GLES3 跨后端对齐项**（这些后端的差异与未验证项保留在各条目正文，另行安排）。
>
> 建议严格按 **P0 → P1 → P2 → P3** 顺序逐项推进；每完成一项后更新状态、补充实测记录与回归结果。

### P0：现有缺陷修复、规范清理与回归闭环（改动小、先清历史债）

| 顺序 | 状态 | 任务项 | 关联条目 | 具体范围与代码定位 | 验收目标 |
|---|---|---|---|---|---|
| `T-01` | ⬜ | 修复 `32-HiZOcclusionApp` GPU 读回触发时机 | G-19 / G-25 | 将 `HiZOcclusionApp::scheduleReadbacks()` 从 `HiZHarborBehaviour::onUpdate()` 触发迁移至渲染帧内安全回调（如主相机 `onPostRender`），确保 `map()` 严格落在 `beginRender` / `endRender` 之间 | D3D11 / GL4 下 `32-HiZOcclusionApp` 恢复 `PASS=23, FAIL=0, SKIP=0`（消除 11 项读回 `SKIP`） |
| `T-02` | ⬜ | 清理 `26-OcclusionCullingApp` 的 §7.1 第 11 条规范偏差 | G-07 / G-08 | 通过 `RenderPipeline` 抽象门面暴露遮挡统计与 `GPUProfiler` 数据，移除 `OcclusionCullingBehaviour.cpp` 对 `Render/T3DForwardRenderPipeline.h` 的直接包含与 `dynamic_cast<ForwardRenderPipeline *>`（同步整理统一 `#include <Tiny3D.h>`） | 零直接包含 `T3DForwardRenderPipeline.h`，D3D11 / GL4 下 `--check-culling` 零回归 |
| `T-03` | ⬜ | 补齐 `28-OITApp` 缺 Shader 安全降级 | G-10 / G-11 / §7.1-8 | 修改 `OITApp::applicationDidFinishLaunching` 在必需 shader 为空时不再直接返回 `T3D_ERR_RES_LOAD_FAILED` 退出，按 §7.1 第 8 条退回基础可见场景并打印诊断日志 | 缺失 OIT / 双源混合 shader 时不崩溃、不黑屏、正常渲染基础场景 |
| `T-04` | ⬜ | 补齐单线程模式与 G-09 窗口边界实测 | G-09 / G-21 / G-24 / G-25 | 1) 在 `T3D_ENABLE_RHI_THREAD=0` 单线程模式下重跑 D3D11 / GL4 的 `20-ComputeApp`（K40 / K44 / K45）及 `37-MSAAResolveApp`；<br>2) 实测 D3D11 窗口作源 blit 缩放路径、独占全屏、`FLIP_SEQUENTIAL` / `DISCARD` 兜底分支 | 单线程全套 `44/44` 通过，窗口各边界路径无 DXGI / Debug Layer 警告 |

### P1：现代渲染与画质核心闭环（直接支撑 PBR / HDR / 阴影 / 调试）

| 顺序 | 状态 | 任务项 | 关联条目 | 具体范围与代码定位 | 验收目标 |
|---|---|---|---|---|---|
| `T-05` | ⬜ | **sRGB 后缓冲** + `23-HDRApp` sRGB / BC 贴图闭环 | G-02 / G-09 | 1) `RenderWindowDesc` 新增 sRGB 后缓冲开关；<br>2) D3D11 Flip 模型下 RTV 使用 `*_UNORM_SRGB` 视图（MSAA 离屏颜色缓冲直接建 sRGB），GL4 选择 sRGB 像素格式并在默认帧缓冲同步开启 `GL_FRAMEBUFFER_SRGB`；<br>3) 将 `23-HDRApp` 场景贴图（砖墙、路面、招牌）从程序生成 `E_PF_B8G8R8A8` 切至 sRGB + BC1/BC7 纹理并接入 sRGB 后缓冲 | `23-HDRApp` 与 `24-SRGBApp` 在 D3D11 / GL4 上伽马与线性空间转换一致，无过灰/过暗与块错位 |
| `T-06` | ⬜ | 新建 **`CascadedShadowApp`** 验证 `TT_2D_ARRAY` 与分层渲染 | G-03 / §7.2 | 新建纯 Core 门面驱动的山地森林场景 Sample，使用 4 级 CSM 深度纹理数组（`TT_2D_ARRAY`）与 GS `SV_RenderTargetArrayIndex` 单 Pass 分层渲染 | D3D11 / GL4 实机通过近/远阴影、级联过渡、太阳移动与分层渲染验收，零 Debug Layer / GL Error |
| `T-07` | ⬜ | **HDRI 浮点源导入（`.hdr` / `.exr`）与 BC6H 离线编码** | G-01 / G-02 | 1) 扩展 `T3DFreeImageCodec.cpp` 支持 `.hdr` / `.exr` 浮点解码（输出 `R16G16B16A16_FLOAT` / `R32G32B32A32_FLOAT`）；<br>2) 扩展 `ImageConverter`（`imgconv`）与 `T3DBlockCompressor` 支持 `BC6H_UF16` / `BC6H_SF16` 编码及浮点 mip 链生成 | `.hdr` / `.exr` 可经 `imgconv` 转成浮点或 BC6H `.ttex`，在 D3D11 / GL4 正常加载采样且高动态亮度不截断 |
| `T-08` | ⬜ | **普通纹理运行时 `generateMips()`** + `25-PointLightShadowApp` 监控屏幕 | G-04 / §7.3 | 1) 放宽 `RHICapabilities::checkGenerateMips` 对 `isRenderTexture()` 的硬限制，为普通非 RT `Texture` / `PixelBuffer` 开放 `generateMips()`（D3D11 补齐 `D3D11_BIND_RENDER_TARGET \| D3D11_RESOURCE_MISC_GENERATE_MIPS` 与 `kFormatSupportGenerateMips` 校验，GL4 走 `glGenerateTextureMipmap`）；<br>2) 在 `25-PointLightShadowApp` 补齐墙面“监控屏幕”相机及其逐帧动态 mip 更新检查点 | 普通纹理运行时生成 mip 在 D3D11 / GL4 读回通过；监控屏幕远/斜视角无闪烁摩尔纹且随物体同步更新 |
| `T-09` | ⬜ | **调试名全覆盖 + `26-OcclusionCullingApp` 运行时 GPU 性能面板 + RenderDoc 抓帧记录** | G-07 / G-08 / §7.3 | 1) 补齐 D3D11 / GL4 中 Shader、Sampler、BlendState、DepthStencilState、RasterizerState 对象的 `setDebugName`；<br>2) 在 `26-OcclusionCullingApp` 通过 Core `UISystem::createCanvas` + `UICanvas::setValue` 实现画面角落 GPU 性能面板；<br>3) 在 D3D11 / GL4 下用 RenderDoc 抓帧并记录事件树与资源命名截图 | 性能面板实时显示各 Pass 耗时与可见数；RenderDoc 事件树按管线分组且全部资源/状态均有可读调试名 |

### P2：RHI 能力补齐（G-10 / G-13 / G-15 / G-20）、GL4/D3D11 残余缺口与工具链收口

| 顺序 | 状态 | 任务项 | 关联条目 | 具体范围与代码定位 | 验收目标 |
|---|---|---|---|---|---|
| `T-10` | ⬜ | **`SampleMask` 支持** | G-10 | 在 `BlendDesc` 或 `RHIContext` 暴露 `SampleMask`（默认 `0xFFFFFFFF`）；D3D11 移除 `OMSetBlendState` 中的硬编码 `0xFFFFFFFF`，GL4 接入 `GL_SAMPLE_MASK` / `glSampleMaski` | D3D11 / GL4 上 MSAA 采样掩码生效且默认状态零回归 |
| `T-11` | ⬜ | **独立动态 `StencilRef`** | G-20 | `RHIContext` 新增 `setStencilRef(uint32_t ref)` 动态状态（保留 `DepthStencilDesc::StencilRef` 兼容默认），D3D11 与 GL4 支持同状态对象复用不同模板参考值 | 单一 `DepthStencilState` 连续绘制不同 `StencilRef` 读回精确通过 |
| `T-12` | ⬜ | **Typed UAV Load 按格式探测** | G-20 | `PixelFormatSupportFlags` 新增 `kFormatSupportTypedUAVLoad`；D3D11 查 `D3D11_FORMAT_SUPPORT2_UAV_TYPED_LOAD`，GL4 按驱动 `imageLoad` 格式支持填表并打印日志 | 能力表准确区分只写 UAV 与支持 Typed Load 的 UAV 格式（如 `R32_FLOAT` / `RGBA8` 等） |
| `T-13` | ⬜ | **深度格式 GPU 读回** | G-20 | 放开 D3D11 / GL4 `map(RenderBuffer *, ReadbackRegion)` 对深度纹理的限制（明确 `D32_FLOAT` / `D24_UNORM_S8_UINT` / `D16_UNORM` 读回布局契约与非法格式拒绝） | D3D11 / GL4 深度 RT 异步读回值与预期深度一致，含 Reversed-Z 覆盖 |
| `T-14` | ⬜ | **多视口 / 多裁剪矩形** | G-20 | `RHIContext` 新增 `setViewports(...)` / `setScissorRects(...)` 与 `maxViewports` 能力位；D3D11 接入 `RSSetViewports` / `RSSetScissorRects`，GL4 接入 `glViewportArrayv` / `glScissorArrayv` | D3D11 / GL4 配合 GS `SV_ViewportArrayIndex` 单次绘制输出至多个视口读回通过 |
| `T-15` | ⬜ | **保守光栅化（`RasterizerDesc::Conservative`）** | G-20 | `RHICapabilities` 新增保守光栅化能力位；D3D11 通过 `ID3D11Device3` + `D3D11_FEATURE_D3D11_OPTIONS2::ConservativeRasterizationTier` + `CreateRasterizerState2` 实现，GL4 按 `GL_NV_conservative_raster` / `GL_INTEL_conservative_rasterization` 探测；**不支持时明确报错拒绝，禁止静默忽略** | 支持硬件上亚像素三角形覆盖正确；不支持硬件上 `createRasterizerState` 返回 `nullptr` 并打 error |
| `T-16` | ⬜ | **显存预算查询** | G-20 | 在 RHI / `Agent` 暴露统一显存预算结构与查询接口；D3D11 接入 `IDXGIAdapter3::QueryVideoMemoryInfo`，GL4 按 `GL_NVX_gpu_memory_info` / `GL_ATI_meminfo` 探测或返回不支持 | D3D11 正常返回预算与当前占用字节数，不支持时明确返回不可用状态 |
| `T-17` | ⬜ | **流式纹理驻留控制（`SetResourceMinLOD`）** | G-20 / G-15 | RHI / `Texture` 新增最小常驻 mip 设置（D3D11 `SetResourceMinLOD` / GL4 `GL_TEXTURE_BASE_LEVEL`），明确跳级上传期间未初始化中间 mip 的采样保护契约 | 动态升降 MinLOD 时采样清晰度按级平滑切换且不采样未初始化脏 mip |
| `T-18` | ⬜ | **GL4 与 D3D11 后端零散缺口补齐** | G-02 / G-12 / G-17 | 1) **GL4**：基于 `glTextureView` 线性视图别名支持 sRGB UAV；补齐 GL4 压缩纹理缩放 / 跨格式 blit；验证 Linux GLX robustness 降级路径；<br>2) **D3D11**：为资源型 `PixelBufferCubemap` 补齐默认 UAV，使 `clearUnorderedAccess` 可直接作用 | `24-SRGBApp` 在 GL4 上由 `7 PASS / 1 SKIP` 提升为 `8/8 PASS`；GL4 压缩 blit 与 D3D11 Cubemap UAV 清除通过 |
| `T-19` | ⬜ | **材质系统 CB 子偏移分配器 & 上层迁移 `Texture::update()`** | G-13 / G-15 | 1) `PassInstance` 接入帧级环形动态常量缓冲子偏移分配器，替代当前全缓冲 `ConstantBufferRanges()` 绑定；<br>2) 将 RmlUi（`T3DRmlRenderInterface`）动态纹理、字体图集等增量更新路径迁至 `Texture::update()` | 多物体同材质渲染 CPU 绑定开销下降且无串色；RmlUi 动态纹理更新无错行与泄漏 |
| `T-20` | ⬜ | **工具链与 Sample 公共资产收口** | G-10 / G-11 / §7.5 | 1) 排查 `scc` 编译内置 `Skybox-Cubemap.shader` 失败的既有问题，并验证 `scc` 路径下双源混合 `SV_Target1` 跨编译与 PS UAV 反射绑定；<br>2) 充实 `source/Samples/Common/SampleMeshes.cpp` 公共几何生成库（长方体平铺 UV、高度场、旋转体、三棱柱等）；<br>3) 更新 `.gitattributes` 为 `assets/samples/raw/` 下 `*.fbx` / `*.png` / `*.jpg` / `*.hdr` / `*.exr` 增加 Git LFS 追踪规则；按需推进 CC0 导入试验与新 Sample 独立 bundle | `scc` 双源混合与 PS UAV 离线编译及运行通过；`SampleMeshes.cpp` 可被新 Sample 复用；`.gitattributes` LFS 规则就绪 |

### P3：架构级调研与长期专题（先调研评估再立项）

| 顺序 | 状态 | 任务项 | 关联条目 | 具体范围与决策前提 | 产出 / 验收目标 |
|---|---|---|---|---|---|
| `T-21` | 🔍 | **G-26 调研**：Render Pass 附件 Load / Store / Discard 语义 | G-26 | 盘点 `RHIContext::beginPass()`、相机清屏、多相机共享深度及临时 RT 的保留/丢弃语义，评估是否需要扩展 `beginPass` 参数 | 输出调研结论与收益评估；立项后另定颜色/深度/模板验收场景 |
| `T-22` | 🔍 | **G-27 调研**：GPU 完成通知（Fence）与资源延迟回收生命周期 | G-27 | 梳理 CPU 提交、RHI 线程执行结束、GPU 访问完成三阶段边界，核对 `waitRHIBatch`、`ReadbackHandle`、查询轮询、staging 池与 resize 旧对象释放时机 | 输出所有权与释放时机审计报告，明确是否引入统一 fence / 延迟回收机制 |
| `T-23` | ⬜ | **G-17 专项**：真实受控环境 TDR 验证 & 设备丢失在线重建 | G-17 | 1) 在受控测试机上触发真实驱动重置 / TDR 实测 D3D11 / GL4 首次捕获与干净退出；<br>2) 单独设计设备与全部 GPU 资源的在线重建机制（不阻塞现有退出策略） | 真实 TDR 完整捕获首因且不崩溃；在线重建专题单独验收 |
| `T-24` | ⬜ | **G-22 / G-24 延伸专题**：非纹理缓冲异步失败传播 & 深度 MSAA 采样 | G-22 / G-24 | 1) 将 G-22 的 `CreationState` 异步失败传播扩展至 VB / IB / CB / StructuredBuffer；<br>2) 评估并设计深度 MSAA 采样（`Texture2DMS`）或自定义深度归约（Min/Max Depth Resolve） | 线性缓冲异步失败全链路拦截不崩溃；深度 MSAA 语义清晰且双后端一致 |

