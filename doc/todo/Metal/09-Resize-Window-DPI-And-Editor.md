# 09 — 渲染目标/窗口动态缩放、DPI/VSync/MSAA 与 `MetalRendererEditor`

> **所属总纲**：[Metal-Renderer-Backend-todo.md](./Metal-Renderer-Backend-todo.md)
> **前置依赖**：[07-Array-Cube-Mip-RT-Subresource-And-Mips.md](./07-Array-Cube-Mip-RT-Subresource-And-Mips.md)（缩放必须覆盖子资源视图失效）。
> **状态**：实施计划，未实施。**覆盖编号**：`P1-7`、`P2-1`、`P3-1`。
> **粗估**：3～5 人天（纹理与窗口 2～3、探针及 Editor 插件 1～2；不含待批外部工作）。

## 1. 目标与改动边界

在 `source/Plugins/Renderer/Metal/` 内补齐 `Include/T3DMetalContext.h`、`Source/T3DMetalContext.mm`、`Include/T3DMetalWindow.h`、`Source/T3DMetalWindow.mm`、Tests 和插件 CMake。先让后端独立验证，再验 TinyEditor；不改 Core、平台、Sample 或其他渲染器。父 CMake（E-2）优先避免，编辑器接入与部署（E-8）须单独批准。

## 2. `P1-7`：按真实 RHI 契约缩放

以 `Core/Include/RHI/T3DRHIContext.h`、`Core/Source/Render/T3DRenderTexture.cpp` 和 D3D11 `Window/Source/T3DD3D11Context.cpp` 为准。两个接口均返回 `TResult`，参数是原始指针。空目标、零宽高返回 `T3D_ERR_INVALID_PARAM`，缺必需的底层资源返回 `T3D_ERR_INVALID_POINTER`。

### 2.1 `resizeRenderTexture(RenderTexture *rt, uint32_t w, uint32_t h)`

1. `RenderTexture::resize` 同尺寸短路；否则**先写描述**，已有 RHI 资源才回调。取 `PixelBuffer2D` 和现有 `MetalPixelBuffer2D`，校验 `getDescriptor().width/height` 与参数一致，否则 `T3D_ERR_INVALID_PARAM`。不再改 Core 描述，也不递归调 `rt->resize`。
2. 从 `createRenderTexture(PixelBuffer2D *)` 抽出 `buildRenderTextureResources`。按 `PixelBuffer2DDesc`、GPU 访问标志与 07 规则校验格式、层数、Cube 正方形、mip 上限、采样数及可读性；MSAA 限单层单 mip 非 Cube。先临时强持有新纹理和所需单采样 Resolve，全部成功才替换，保持 RHI 包装对象身份与调试名。
3. 按 02/04 结束受影响的 encoder，清除旧附件快照、Resolve 有效位、07 子资源视图及各阶段待绑定旧引用。提交新资源后重建视图，重绑当前目标、viewport/scissor；旧资源由在途命令保活至完成，禁止旧尺寸视图再入新 Pass。
4. 分配失败报 `T3D_ERR_METAL_TEXTURE`，记录资源名、请求/原生尺寸、格式与采样数。保留旧对象不代表 Core 描述已回滚：描述与原生不一致时拒绝绘制，修复后按已更新描述直接重试 RHI 或销毁重建。不能靠同尺寸 `RenderTexture::resize` 的 `T3D_OK` 判恢复。

### 2.2 `resizeRenderTarget(RenderTarget *rt, uint32_t w, uint32_t h)`

- `E_RT_TEXTURE`：预检附件，按资源去重，依次对颜色和可选深度模板调用 **`RenderTexture::resize(w,h)`**，让描述先更新。宽高指基础级；重验已选 mip、slice、各附件有效尺寸与样本数。遇首错立即返回；部分已改时禁止混尺寸重绑，恢复后再验整组，不承诺跨附件自动回滚。
- `E_RT_WINDOW`：检查 `getRenderWindow()` 及 `getRHIRenderWindow()`，经 `RenderWindow::resize` 更新描述并转发 `MetalWindow::resize`。窗口事件也可直接走这条路径，失效处理不能只写在 context 入口。窗口自带深度与 MSAA 由后端重建；外挂深度须校验有效像素尺寸、格式和样本数，失配时明确失败，不暗换内部深度。

## 3. 窗口与编辑器

### 3.1 `P2-1`：DPI、VSync 和跨 Pass MSAA

- `T3DMetalWindow.mm` 目前只在 init 按宽度比例推算 scale，resize 只改 `drawableSize`。`SDLDesktopWindow::getWindowSize` 用 `SDL_GetWindowSize`，不可把逻辑点默认当像素。主线程在 init、resize 和 `NSWindowDidChangeBackingPropertiesNotification` 共用刷新函数：取当前 `NSView.bounds`、`backingScaleFactor` 和 `convertRectToBacking:`，取整得到物理尺寸，同步 `contentsScale`、`drawableSize`、`mWidth/mHeight`。已是像素的值不再乘 scale；窗口 viewport/scissor 按逻辑与实际像素之比转换并裁剪，离屏 RT 不缩放。按窗口注册，销毁前移除观察者并防止回调访问已释放对象。
- 主线程发布新尺寸及代次，渲染侧在安全帧边界切换。旧 drawable 结束编码后按帧提交/释放，不和新附件混用；`ensureEncoder` 以实际 `drawable.texture` 宽高、格式、样本数、窗口标识重建 `windowDepthTex` 与 MSAA 颜色。最小化/零 bounds 暂停取帧，恢复再刷新；异常 `nextDrawable == nil` 返回 `T3D_ERR_METAL_DRAWABLE`，归还 02 帧额度，不算成功帧。
- macOS 按 `RenderWindowDesc::IsVsync` 设置并读回 `displaySyncEnabled`。从 `desc.MSAA.Count` 经 `supportsTextureSampleCount:` 选支持值，记录请求与实际值，写 `RHIRenderWindow::mMSAA`（`Quality=0`），让 `RenderWindow::init` 回填。实际 1× 直接写 drawable；多采样的颜色、深度模板、PSO 样本数必须一致，drawable 始终单采样。
- 延续 04：需跨 Pass `Load` 的颜色和深度模板用 `Private` 持久附件，禁止 `Memoryless` 或中途只 Resolve 丢样本。中间 Pass 先 `Store`，需同时读取解析结果时用 `StoreAndMultisampleResolve` 或设备支持的保留原样本路径；不能满足则拒绝。最终写入后、present 前保证最新颜色已 Resolve 至对应 drawable；切 RT、Blit、重入窗口与拆 encoder 都须维护内容有效性，不可用旧 MSAA 覆盖更新的 drawable。

### 3.2 `P3-1`：插件构建与宿主接入分开

1. `Metal/CMakeLists.txt` 目前只挂 Runtime。macOS 且 `TINY3D_BUILD_EDITOR=ON` 时加 `Editor/`；其 CMake 补 `.mm`、03 Base、`T3D_EDITOR`、`T3DCoreEditor`、Metal/QuartzCore/Cocoa、ObjC++ ARC、`@rpath`/`@loader_path`。依赖在子目录解决；确需父级声明才报 E-2。
2. **E-8 待批**：`Editor/TinyEditor/EditorApp.cpp` 硬编码 `D3D11RendererEditor` 和 `DIRECT3D11`；`ImGuiImplTiny3D.cpp` 非 D3D 分支使用 GLSL；`ProjectManager.cpp` 默认 `hlsl`，仅 OpenGL 切 `glsl`。macOS 需分别接入 `MetalRendererEditor` + `RHIRenderer::METAL`、ImGui 的 MSL 和实际资源绑定、`msl_macos` 导入。核实通用 RHI 路径后才能决定 `getEditorInfo` 是否可留空。
3. **E-8 待批**：核对 Editor Bundle、配置、插件与资源、`scc.app/Contents/MacOS/scc` 相对 `Dir::getAppPath()` 的部署、依赖与签名。工具与内置资产另受 03 审批约束。没有这些条件只能验插件，不得宣布 TinyEditor 可用。

## 4. 独立构建与四层验收

实施后在仓库根沿用总纲 §2 同一 Bash 会话及验证环境。[01](./01-ARC-Fix-And-Basic-Pipeline.md) 计划在 `Metal/Tests` 新增 macOS `MetalRHIProbe.app`，本篇加 `resize` 直调 RHI 用例：

```bash
metal_build MetalRenderer MetalRHIProbe &&
metal_run MetalRHIProbe resize
```

单独验证插件（若打开 Editor 导致外部工程配置失败，记录阻塞）：

```bash
cmake -S source -B "$METAL_BUILD" -DTINY3D_BUILD_EDITOR=ON &&
metal_build MetalRendererEditor
```

仅在 E-8 和 03 相关工具部署就绪后执行。先启动配套 Launcher 服务（`127.0.0.1:5327`），令 `EDITOR_ROOT` 为测试工程父目录、`EDITOR_NAME` 为其子目录名；用可丢弃的工程副本。`EditorApp::parseCommandLine` 需要 `-p`、`-n` 和操作参数，不能裸启动。

```bash
cmake -S source -B "$METAL_BUILD" -DTINY3D_BUILD_EDITOR=ON -DTINY3D_BUILD_TOOLS=ON &&
metal_build MetalRendererEditor MetalRendererConsole FileSystemArchiveEditor ShaderCrossCompiler TinyEditor &&
test -d "${EDITOR_ROOT:?需设置工程父目录}/${EDITOR_NAME:?需设置工程名}" &&
  metal_run TinyEditor -p "$EDITOR_ROOT" -n "$EDITOR_NAME" -o
```

1. **构建**：分别记录 Runtime/探针、Editor 插件、宿主目标及实际包内依赖；任一缺失不能用旧包代验。
2. **启动**：确认 Metal 设备、窗口、首帧 present，记录初始点/像素、VSync、请求与实效 MSAA。编辑器另验真实插件、ImGui、工程打开和一次 MSL 导入。
3. **功能命中**：探针先用错误描述直调验证拒绝，再经高层回调及直调两种 RHI 接口，反复切换 `320×240 ↔ 641×359` 的 MRT+深度、另测方形 Cube/数组多 mip 视图；覆盖空参、零尺寸、分配失败恢复。窗口分别实测 1× 与设备支持的多采样，首 Pass 画底色和深度，切离屏再回窗口 `Load` 叠加局部图案；切换 VSync、缩放、最小化恢复、跨不同 backing scale 屏幕。记录重建、视图失效、跨 Pass Load/Resolve 与 present 次数。编辑器拖动主窗口及 SceneView/GameView 分割线，按调用记录确认实际路径。
4. **结果**：比对原生尺寸、样本数、子资源代次与帧捕获，底图、深度遮挡和叠加均保留，边缘清晰，连续缩放无泄漏、闪烁或 Validation 错误。探针断言及必要计数全部满足输出 `CASE resize PASS`；失败输出 `CASE resize FAIL` 并非零退出。双屏缺失或外部未批分项记阻塞，零执行、降级回退或 SKIP 不能 PASS，探针不能替代编辑器验收。

## 5. 执行勾选清单

- [ ] `P1-7`：裸指针契约、共享构建、子资源失效、错误传播和恢复路径通过。
- [ ] `P2-1`：动态 DPI、VSync、窗口跨 Pass MSAA 与 `resize` 正负例通过。
- [ ] `P3-1`：独立构建 `MetalRendererEditor`，核实 Editor ABI、ARC 及依赖。
- [ ] E-8 等获批后，TinyEditor 工程、导入与视口缩放四层实测通过并留证。
