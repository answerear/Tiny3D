# 06 — 全维度纹理上传（1D / 2DArray / 3D / Cubemap）与 `updateTexture` 完善

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[05-Blit-CopyTexture-And-CopyBuffer.md](./05-Blit-CopyTexture-And-CopyBuffer.md)
> **覆盖编号**：`P1-2`, `P1-8b`, `P2-2`
> **状态**：计划，未实施。**粗估**：4～6 人天（含用例与回归，不含待批准项）。

## 1. 目标与范围

现有 `uploadTexture2D` 只处理单层 Shared 数据，短数据会中断循环；1D、3D 和 Cube 创建未上传初值，`updateTexture` 无条件 `replaceRegion`。本步覆盖普通纹理初始上传、合法可变纹理的帧内/帧外更新，以及深度裁剪和边界色。多层 RenderTexture 挂载与视图留 07。

## 2. 改动边界

- `source/Plugins/Renderer/Metal/Source/`：`T3DMetalContext.mm` 的 `createPixelBuffer*`、`updateTexture`、`applyEncoderState`、`createSamplerState`；`T3DMetalMapping.mm` 的格式和寻址映射。只在 `Metal/Tests/` 为 01 计划新增的可选 macOS `MetalRHIProbe.app` 增加独立直调 RHI 用例 `texture-upload`。
- E-5a / E-5b 仅补 `SkyboxApp.cpp` 和 `TextureUpdateShaders.cpp` 的 Metal MSL 分支。不改 Core；其他 Sample 测试或打包（E-10）、RmlUi（E-9）先确认。

## 3. 实现与失败处理

### 3.1 创建与初始数据（`P1-2`）

1. 四个创建入口统一检查设备、非零尺寸、格式映射、设备上限和 `checkCompressedTextureFormat(tag, func, format, dimension, width, height, sampleCount, wantsUAV)`。按 `getGPUAccess()`、格式、设备能力选 storage/usage，需采样时保证 `ShaderRead`；仅合法 UAV 加 `ShaderWrite`，不提前开启 12 的能力。拒绝不支持的存储模式、采样数或初值格式；`D24S8` 当前映射 `Depth32Float_Stencil8`，不能按相同字节布局上传。
2. 按描述精确设置 `mipmapLevelCount`（底层 0 当 1，不能由布尔 `mipmapped` 任意扩成全链）。原生 1D/1DArray 只用单 mip，不支持的多级请求明确拒绝；2DArray 层数为 `arraySize`。3D 只有 slice 0，深度随 mip 缩小。Cube 要求正方形，普通 Cubemap 按至少 6 面规范化，CubeArray 总面数须为 6 的倍数，`arrayLength = 总面数 / 6`，面号为 `cube * 6 + face`。
3. 抽 `uploadTextureSubresources`，传入完整 `Buffer`，先验证全部范围再上传。参照 D3D11 `buildSubresourceData`：先层/面，再 mip，再体积内 z。各维缩至最小 1；用 `PixelFormatUtil::getRowPitch`、`getRowCount`、`getSliceSize` 计算行字节、行数、单张 XY 字节，一级占 `sliceBytes * mipDepth`，不是把整级大小当层距。BC 按块行、块字节计，末级至少一块，Metal region 仍用像素。
4. 仅合法无初值请求可跳过；指针与长度矛盾、乘加溢出、`DataSize` 不够、纹理分配或上传失败均记录类型、尺寸、格式和子资源，创建返回 `nullptr`。验收检查实际 RHI 和原生资源，不能仅看上层包装对象非空。

### 3.2 `updateTexture` 与命令保序（`P1-8b`）

- 先调用 `mCapabilities.checkUpdateTexture(tag, func, buffer, mipLevel, arraySlice, box, data, rowPitch, depthPitch, info)` 并透传错误。不可变、深度、MSAA、非法层/盒、过小行距或层距均拒绝。压缩起点须块对齐，尺寸非整块只允许到 mip 边界。更新接口无源总长度，调用者保证源数据可读，不假设可校验 `DataSize`。
- 按 `info.srcDepthPitch` 跳 z、`srcRowPitch` 跳行，每层仅拷 `rowCount` 行、每行 `tightRowPitch` 字节。可先用 `packTextureUpdateData` 紧排，再按设备和格式对齐 staging 的 offset、行距及层距，校验容量和溢出；不可把 CPU padding 当像素。1D、2D、3D 分别按 API 设置有效步长与 origin，3D 用 z，数组/Cube 用目标 slice。
- 帧内或目标为 Private 时，先复制源数据到 Shared `MTLBuffer`，复用 05 的传输顺序：落实待清除、结束渲染 encoder、同一帧 `cmd` 录制 `copyFromBuffer:…toTexture:`，完成前不复用 staging，下一 Draw 重放状态。帧外 Private 用同队列独立命令，结束、提交、等待并检查 `status/error`。仅新建或确认无在途访问的 CPU 可写纹理才可直接 `replaceRegion`，`cmd == nil` 不等于 GPU 空闲。
- staging、命令或 encoder 获取失败立即返回错误并回收未提交资源；帧外 GPU 错误同步返回，帧内失败经 02 完成回调上报并使验收失败。不得在失败后改用 CPU 写 Private。

### 3.3 深度裁剪与边界色（`P2-2`）

`applyEncoderState` 在切状态和重开 encoder 时按 `DepthClipEnable` 设置 `setDepthClipMode:`（真 Clip、假 Clamp、解绑恢复 Clip）。`createSamplerState` 先验 `checkSamplerDesc`；仅 `kBorder` 轴使用 `ClampToBorderColor`，按 RGBA 匹配透明黑、不透明黑、不透明白。检查系统和设备支持；不支持的 Clamp、任意边界色或原生创建失败明确报错，不把近似色或 `ClampToEdge` 当等价结果。

## 4. 验收

实施后在仓库根目录、总纲 §2 同一 Bash 会话启用 Probe 和 Metal 验证：

```bash
metal_build MetalRenderer MetalRHIProbe SkyboxApp TextureUpdateApp &&
metal_run MetalRHIProbe texture-upload &&
metal_run SkyboxApp &&
metal_run TextureUpdateApp
```

1. 确认构建、各进程启动及实际 Metal 设备。`29-TextureUpdateApp` **未覆盖 1D**：Probe 用 `PixelBuffer1DDesc` 经 `loadPixelBuffer1D` 建可更新 1D/1DArray，MSL 采样已知色条；整段及非零 x 局部更新，核对目标层和未修改边界。再测 2D/数组、3D 非零 z、Cube/CubeArray 分面分 mip、带填充行距和层距、BC3 块及尾 mip。
2. 用可写 Private 颜色纹理测帧外上传后首帧采样、帧内 Draw A → 更新 → Draw B，两区分别保持旧色/新色。负测短初值、非法 pitch、未对齐块、越界、不可变目标及测试私有失败注入。用越过远面的几何比较 Clip/Clamp，越界 UV 检查三种边界色和 alpha。
3. `16-SkyboxApp` 对照 `+X, -X, +Y, -Y, +Z, -Z` 及接缝；`29-TextureUpdateApp` 核对动态展台、BC3、数组、体积和反射球无占位。10 前用已知颜色、GPU 捕获或测试私有原生校验，不依赖 RHI 读回。记录路径计数和结果；Probe 全部命中、结果一致、Metal 验证无错误才输出 `CASE texture-upload PASS`，否则 `CASE texture-upload FAIL` 并非零退出。必测零执行、回退或 SKIP 均不能 PASS。

## 5. 执行勾选清单

- [ ] `P1-2` 验证各维初值、完整布局、压缩格式与失败返回。
- [ ] `P1-8b` 验证 Private 帧内外、行距/层距及保序。
- [ ] `P2-2` 验证 DepthClip、BorderColor 和不支持组合。
- [ ] 留存 `texture-upload`（含真实 1D）和两个 Sample 的证据。
