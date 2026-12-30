# 07 — 多维/Cube/Mip 渲染目标、子资源 SRV 视图、多 Slice Blit 与 `generateMips`

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[06-Full-Texture-Upload-And-Update.md](./06-Full-Texture-Upload-And-Update.md)
> **覆盖编号**：`P1-1`, `P1-3`, `P1-4`, `P1-5`
> **状态**：计划，未实施。**粗估**：5～7 人天（含用例与回归，不含待批准项）。

## 1. 目标与范围

目前 `createRenderTexture` 拒绝数组、Cube 和多 mip，附件未选 level/slice，VS/PS 忽略 `subresources`，`generateMips` 为错误桩。本步实现选层/分面渲染、范围 SRV、多层 Blit 及整链生成（对照 D3D11 G-03 / G-04 / G-14），不承诺单次 Draw 分层输出。

## 2. 改动边界

- `source/Plugins/Renderer/Metal/`：`Source/T3DMetalContext.mm` 负责描述、挂载、视图创建与绑定、Blit、生成 mip；`Include/T3DMetalRenderBuffer.h` 与 `Source/T3DMetalRenderBuffer.cpp` 管理缓存和失效，Objective-C 调用留 `.mm`。只在 `Metal/Tests/` 为 01 计划新增的可选 macOS `MetalRHIProbe.app` 添加独立直调 RHI 用例 `subresources`。
- E-5b 仅补 `PointLightShadowShaders.cpp`、`ReflectionProbeShaders.cpp` 的 Metal MSL 分支。不改 Core；其他 Sample 测试或打包（E-10）、RmlUi（E-9）先确认。

## 3. 实现与失败处理

### 3.1 创建与 0 值语义（`P1-3a`，属 `P1-3`）

- `RenderTexture::create(name, dimension, …)` 已把 `mipmaps == 0` 展开为 `TextureSubresource::getFullMipCount(width, height)`，CubeArray 个数已转面数。普通 2D 重载不做这一步；到 `PixelBuffer2DDesc` 仍为 0 的 `mipmaps` / `arraySize` 各按 **1**。`TextureSubresource` 的 `mipLevel == 0` 仅指基级，`mipCount` / `sliceCount` 为 0 才表示从起点至末尾。
- 保留 `mCapabilities.checkRenderTextureFormat(tag, func, desc.format, samples, wantsUAV)`，增加 `mCapabilities.checkRenderTextureLayout(tag, func, desc, buffer->getGPUAccess())`。校验实际尺寸、设备限制、完整链上限、Cube 方形及 `6*N` 面；MSAA 仅单层单 mip 非 Cube，沿用 04。失败记录描述并返回 `nullptr`。
- 2DArray 用实际层数，Cube/CubeArray 的 `arrayLength` 分别为 1 / 面数除以 6；`mipmapLevelCount` 精确等于规范化级数。设置 `RenderTarget`，依采样和生成需求加 `ShaderRead`，按设备视图要求预留 `PixelFormatView`，仅合法 UAV 加 `ShaderWrite`。深度和不可过滤格式不生成 mip。

### 3.2 单层附件与尺寸（`P1-3b`）

`setRenderTarget` 从 `getColorSubresource(i)`、`getDepthStencilSubresource()` 逐个取范围。附件只用 `mipLevel`，忽略 `mipCount`，校验起点后将级数规范成 1，再按实际总面数展开 slice。`supportsLayeredRendering` 保持 false；选中多层（含数组默认全层）明确拒绝，不能偷选首层。分面用 `TextureSubresource::slice(cube * 6 + face, mip)` 分次挂载。

核对各附件所选级尺寸、样本数及写入别名，再按 02 刷旧目标并切换，失败不留下半套新绑定。`ensureEncoder` 分别写颜色、深度和模板 `level/slice`；`getCurrentTargetSize` 按 `getMipSize` 算选中级，与 `RenderTarget::getAttachmentSize` 对照，含纯深度。重算 viewport 与 scissor，清除只影响选定面和级；重置时清空选择。

### 3.3 SRV 维度与缓存（`P1-4`）

1. `setVSPixelBuffers` / `setPSPixelBuffers` 校验槽位、范围数组为空或等长。空元素解绑；按 04 先选实际资源，再用 `resolve(totalMips, totalSlices, out)` 展开，并以剩余量校验避免整数溢出。全范围同类型复用原纹理，受限范围用 `newTextureViewWithPixelFormat:textureType:levels:slices:`。越界、类型冲突或创建失败清除受影响槽及 Pending，记录错误并返回失败，不退回整图。
2. 遵循 `T3DRenderConstant.h`：2D 保持 2D；2DArray、Cube、CubeArray 选择全部层时保留原类型，即使只选部分 mip；选部分层统一为 `texture2d_array`，**单面也不降为 2D**，CubeArray 的 6 面子集也不是整个 CubeArray。核对 MSL 反射与视图内相对层/LOD。1D/1DArray 保留合法维度，3D 只选 mip、不把 z 当数组；不合法的原生视图组合显式拒绝。
3. 每个资源按原生版本、类型、格式及展开范围缓存；`sub.key()` 是截位打包，使用前校验可表示性或比较完整字段。沿用 01 的所有权约定。替换原生/Resolve、析构、设备重建及 09 resize 时清缓存，Pending 重新解析或解绑；在途命令仍持有旧对象。视图创建、重绑及失效实测通过后才在适用设备声明 `supportsTextureSubresourceViews`。

### 3.4 多 slice Blit（`P1-1`）

延续 05 的端点、矩形、样本数、格式和 usage 检查。`blit` 用各自选定的单级 mip，要求展开后层数相等；原生复制或渲染均按 `src.firstSlice + i → dst.firstSlice + i` 执行，不等同于一次分层 Draw。渲染转换优先用 2DArray 面视图与相对层，或用 Cube/CubeArray 专用变体把面 UV 转方向并传 cube 索引，指定源 LOD，防止重复偏移、翻面和跨面串色。逐次设置目标 level/slice，失败停止并报告具体层。

### 3.5 生成整链（`P1-5`）

`mCapabilities.checkGenerateMips(tag, "generateMips", buffer)` 要求有效的 RenderTexture 型 `PixelBuffer2D`、`kGPUGenerateMips` 和多级描述；失败返回 `T3D_ERR_INVALID_PARAM`。再核对真实纹理可过滤、非深度、单采样、级数和 usage。所有面 mip 0 就绪后按 05 落实待清除、结束渲染 encoder，在原纹理而非局部视图调用 `generateMipmapsForTexture:`，覆盖所有层的后续级。沿用帧外提交及错误处理。

## 4. 验收

实施后在仓库根目录、总纲 §2 同一 Bash 会话启用 Probe 和 Metal 验证：

```bash
metal_build MetalRenderer MetalRHIProbe PointLightShadowApp ReflectionProbeApp &&
metal_run MetalRHIProbe subresources &&
metal_run PointLightShadowApp &&
metal_run ReflectionProbeApp
```

1. 确认构建与各进程 Metal 启动。Probe 验证两种创建入口的 0 mip、2DArray、六面 Cube 和双 Cube 数组；给非零层/面、非零级的颜色和深度写不同标记，验证裁剪、相邻层不变。负测越界、尺寸/样本错配、非法 Cube、多层附件和错误生成标志。
2. VS/PS 分别采样全量、单面数组视图和受限 mip；检查重复命中、解绑、替换底层纹理后不再读旧色。非零起点连续多层执行等格式复制及缩放转换，对比层号、角标和边界。给各面基级写不同棋盘色，生成后对照末级均值（给出格式容差）、层间隔离及基级不变。
3. `25-PointLightShadowApp` 核对六个距离矩 Pass、生成 mip 与连续阴影；`31-ReflectionProbeApp` 核对六面更新、生成 mip 和不同粗糙度反射。10 前不依赖 Sample 读回自检，使用已知颜色、捕获或测试私有原生校验。记录计数与结果：Probe 全部命中、Metal 验证无错误且断言通过才输出 `CASE subresources PASS`；失败输出 `CASE subresources FAIL` 并非零退出。必测零执行、回退、SKIP 不得 PASS。

## 5. 执行勾选清单

- [ ] `P1-3a` / `P1-3b` 验证创建、单层挂载和按 mip 计算尺寸。
- [ ] `P1-4` 验证 SRV 类型、缓存失效与能力开关。
- [ ] `P1-1` / `P1-5` 验证多层 Blit 与逐面整链生成。
- [ ] 留存 `subresources` 和两个 Sample 的独立证据。
