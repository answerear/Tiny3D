# ED-07 设计与实现计划：Play 态 Pause / Step、Game 视口增强与 Play 态编辑守卫

> **对应任务**：`ED-07`（覆盖并大幅扩展原 `T5-1`）  
> **覆盖缺失菜单项与工具栏**：
> - `Edit -> Pause`（`ID_MENU_ITEM_PAUSE`，`Ctrl+Shift+P`）
> - `Game` 工具栏 `Pause`（`ID_GAME_WINDOW_TOOL_BTN_PAUSE`）与 `Step`（`ID_GAME_WINDOW_TOOL_BTN_NEXT`）
> - `Game` 视口分辨率/宽高比选择器、Scale 缩放、`Maximize on Play`、`Stats` 性能浮层
> - 全局 Play 态编辑操作守卫（防止 Play 态误保存或破坏工程资产）  
> **涉及模块**：`source/Core/`（`Agent` 暂停/单帧步进状态，约 40 行小改动）、`source/Editor/TinyEditor/`  
> **预估工作量**：2.5 人日  
> **文档状态**：待实施

---

## 1. 现状分析与源码核验

1. **`UIGameWindow.cpp:234-243`**：
   - 工具栏 `Play` 按钮已接入 `PLAY_MODE_CTRL.play()` / `stop()`；
   - `Pause`（`ID_GAME_WINDOW_TOOL_BTN_PAUSE`）与 `Step`（`ID_GAME_WINDOW_TOOL_BTN_NEXT`）均绑定在 `queryDisableDefault` + 空回调 `clickedDefault` 上；
   - 主菜单 `Edit -> Pause`（`UIMainWindow.cpp`）同样绑定 `queryDisableDefault`。
2. **`EditorSceneImpl.h:137-138` 与 `EditorSceneImpl.cpp:351-394`**：
   - Game RT 尺寸硬编码为 `mGameRTWidth = 1920`、`mGameRTHeight = 1080`，`refreshGameRenderTarget(const ImVec2 &size)` 忽略了传入的 `size` 参数；
   - 无法预览 `Free Aspect`、16:9、16:10、4:3 或移动端竖屏分辨率下的运行时 UI 与相机适配效果。
3. **`T3DAgent.h:210, 571`**：
   - `Agent` 目前仅有 `mIsPlaying` 布尔标记，缺少 `mIsPaused` 与 `mPendingStepFrame` 单步计数；
   - 渲染循环与逻辑更新耦合在同一帧内：暂停时必须**停止 `Scene::fixedUpdate` / `Scene::update` / 动画推进 / 游戏时间累加，但仍继续渲染画面**，这样用户在暂停状态下依然可以在 Scene 视口漫游观察、在 Inspector 检视任意物体的实时状态！

---

## 2. 跨领域最小 Core 扩展：`Agent` 暂停与单步机制

> **归属建议**：由 `core-implementer` 在 `source/Core/Include/Kernel/T3DAgent.h` 与 `Source/Kernel/T3DAgent.cpp` 落地（约 40 行，对非编辑器 standalone 零行为影响）。

### 2.1 `Agent` 新增接口

```cpp
class T3D_ENGINE_API Agent
{
public:
    /// 当前是否处于逻辑暂停态（仅影响游戏模拟更新，不影响渲染与编辑器 UI）
    bool isPaused() const { return mIsPaused; }

    /// 切换暂停状态；退出 Play 时自动重置为 false
    void setPaused(bool paused);

    /// 在暂停态请求向前推进 1 个逻辑帧（消费完后自动恢复暂停）
    void requestStepFrame();

    /// 本帧是否允许推进场景模拟：非暂停，或本帧正处于 Step 单步
    bool shouldStepSimulation() const;

protected:
    bool mIsPaused {false};
    bool mStepOneFrame {false};
};
```

### 2.2 `Agent::pollEvents()` / `update()` 行为约束
1. **当 `mIsPlaying && mIsPaused && !mStepOneFrame`**：
   - **跳过**：`Scene::flushPendingStart()`、`Scene::fixedUpdate()`、`Scene::update()`、游戏逻辑 `Time` 推进（`deltaTime` 保持不变或冻结逻辑时钟，动画与脚本静止）；
   - **保留**：编辑器 UI 事件、Scene 视口相机更新、RenderPipeline 全流程渲染（Scene 与 Game 视口画面保持实时渲染，Inspector 修改属性后画面立即可见反馈！）。
2. **当 `mIsPlaying && mIsPaused && mStepOneFrame`**：
   - 以固定步长（例如 `fixedDeltaTime` = 1/60s 或上一帧实际 `dt` 夹取在 `[1/120, 1/30]`）推进 **恰好 1 帧** 的 `flushPendingStart` + `fixedUpdate` + `update` + `lateUpdate`；
   - 本帧结束时自动将 `mStepOneFrame = false`，下一帧立即回到冻结暂停态。
3. **退出 Play（`setPlaying(false)`）**：自动重置 `mIsPaused = false; mStepOneFrame = false;`。

---

## 3. `PlayModeController` 扩展与 Play 态编辑守卫

文件：`source/Editor/TinyEditor/PlayModeController.h` / `.cpp`

### 3.1 新增接口与“预暂停”语义（对齐 Unity）
```cpp
bool isPaused() const { return mPrePlayPaused || T3D_AGENT.isPaused(); }
void togglePause();
void setPaused(bool paused);
void stepFrame();
```
- **对齐 Unity 的极佳细节（预暂停 Pre-Pause）**：
  - 允许用户在**进入 Play 之前**就先按下 `Pause` 按钮（记 `mPrePlayPaused = true`）；
  - 随后点击 `Play` 时，完成第 1 帧 `Awake` / `Start` 后立即自动暂停在首帧，极其便于调试开局初始化逻辑！
  - 点击 `Step` 时：若当前在 Play 态且未暂停，则先置暂停再步进 1 帧；若当前在 Play 态且已暂停，则步进 1 帧；若未在 Play 态则按钮置灰。

### 3.2 主菜单与工具栏接线
- **`Edit -> Pause`**（`ID_MENU_ITEM_PAUSE`, `Ctrl+Shift+P`）：
  - 设为 **Checkable** 菜单项；
  - 启用条件：`PLAY_MODE_CTRL.canPlay()`（支持编辑态预暂停 + Play 态暂停）；
  - 勾选状态：`PLAY_MODE_CTRL.isPaused()`；
  - 回调：`PLAY_MODE_CTRL.togglePause()`。
- **`UIGameWindow` 工具栏**：
  - `ID_GAME_WINDOW_TOOL_BTN_PAUSE`：启用 `canPlay()`、按下态 `isPaused()`、回调 `togglePause()`；
  - `ID_GAME_WINDOW_TOOL_BTN_NEXT`（Step）：启用 `isPlaying()`、回调 `stepFrame()`。

### 3.3 全局 Play 态编辑守卫（防破坏工程数据）
在 Play 态运行的是临时态场景（退出 Stop 会从磁盘重载还原），必须在以下入口统一加入 `!PLAY_MODE_CTRL.isPlaying()` 守卫（同时配合现有的 `playModeTint` 视觉染色提醒用户）：
- 禁用 `File -> Save` / `Save As` / `New Scene` / `Open Scene` / `Open Recent Scene`；
- 禁用 `Assets -> Create -> *` / `Rename` / `Delete` / `Import` / `Reimport` / `Compile C++`；
- 禁用 `Edit -> Undo / Redo`（已在 `ED-03` 约定：保留编辑态栈、Play 期置灰）；
- 允许在 Play 态在 Inspector 临时调试数值或 Hierarchy 检视运行态对象（Stop 自动回滚），并在 Inspector 顶部显示轻量提示条 `"Play Mode — Changes will not be saved"`。

---

## 4. `Game` 视口增强设计（`UIGameWindow` + `EditorSceneImpl`）

### 4.1 分辨率 / 宽高比预设下拉框（解除 `1920x1080` 硬编码）

在 `UIGameWindow` 工具栏（`Play / Pause / Step` 右侧或独立副工具栏）新增分辨率选择器：

| 预设名 | 模式 | 目标 RT 尺寸规则 |
|--------|------|------------------|
| `Free Aspect` | 自适应面板 | 跟随 `UIGameView` 可用区域像素尺寸（夹取 `[64, 4096]`） |
| `16:9 Aspect` | 固定比例 | 按可用区域最大内接 16:9 尺寸 |
| `16:10 Aspect` | 固定比例 | 按可用区域最大内接 16:10 尺寸 |
| `4:3 Aspect` | 固定比例 | 按可用区域最大内接 4:3 尺寸 |
| `1920 x 1080 (Full HD)` | 固定分辨率 | `1920 × 1080`（默认） |
| `1280 x 720 (HD)` | 固定分辨率 | `1280 × 720` |
| `1080 x 1920 (Mobile Portrait)` | 固定竖屏 | `1080 × 1920`（便于调试移动端 UI 竖屏布局） |

**RT 重建安全红线**：
- 在 `EditorSceneImpl` 中新增 `requestGameRenderTargetResize(uint32_t width, uint32_t height)`；
- 与 `ED-02` 的 Scene RT 一致：尺寸变化时通过 **`T3D_AGENT.postFrameEndTask`** 在帧末释放旧 `mGameTarget`、创建新尺寸 `RenderTexture` + `DepthStencil`、立即重新调用 `bindGameRenderTarget()` 同步更新所有运行态 `Camera` 的 `setRenderTarget` 与 `setAspectRatio(width / height)`，同时刷新 `UIGameView` 的 `T3D_INPUT.setPointerMapping(view, target)`。游戏与运行时 UI 使用同一指针映射，视口不直接调整后端 Context 或触发布局更新。

### 4.2 `Scale` 缩放滑条、`Maximize on Play` 与 `Stats` 性能浮层
1. **`Scale` 缩放滑条**（`0.25x ~ 2.0x`）：在固定高分（如 1920×1080）超出小窗口时自动 Fit，并允许手动放大检视像素细节（带滚动条）。
2. **`Maximize on Play`**（Toggle 开关）：
   - 开启时进入 Play 态自动放大 Game 窗口（隐藏其他停靠面板或独立全视口展示），Stop 时恢复原 Docking 布局。
3. **`Stats` 性能浮层**（Toggle 开关，对齐 Unity Game View Stats 卡片）：
   - 开启后在 Game 视口右上角绘制半透明浮动统计框（`ImGui::GetWindowDrawList()` 或 `BeginChild` 浮层），显示：
     - **FPS & Frame Time (ms)**（平滑指数移动平均，如 `60.0 FPS (16.6 ms)`）
     - **Resolution**：当前 Game RT 分辨率与缩放比
     - **Rendering**：从当前活动 `RenderPipeline` 读取本帧 `DrawCalls`、`Triangles` / `Vertices`、`BatchedDrawCalls`（若 `RenderPipeline` 尚未暴露统计结构，可在 `RenderPipeline` 新增轻量 `struct RenderStats { uint32_t drawCalls; uint32_t triangles; uint32_t batchedDraws; }`，在每帧 `render()` 清零累加，约 20 行）
     - **Scene Objects**：当前运行时场景 `GameObject` 总数与活跃 `Camera` 数量。

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Core/Include/Kernel/T3DAgent.h` & `Source/Kernel/T3DAgent.cpp` | 修改（小增强） | 增加 `isPaused` / `setPaused` / `requestStepFrame` / `shouldStepSimulation` |
| `source/Core/Include/Render/T3DRenderPipeline.h` & `ForwardRenderPipeline.cpp` | 可选小增强 | 暴露每帧轻量 `RenderStats`（DrawCalls / Triangles / Batches） |
| `source/Editor/TinyEditor/PlayModeController.h` / `.cpp` | 修改 | 实现 `togglePause`、`setPaused`、`stepFrame` 与 `mPrePlayPaused` |
| `source/Editor/TinyEditor/EditorSceneImpl.h` / `.cpp` | 修改 | 解除 `1920x1080` 硬编码，增加帧末安全 `requestGameRenderTargetResize` |
| `source/Editor/TinyEditor/UIGameWindow.h` / `.cpp` | 修改 | 接通 Pause/Step 按钮，增加分辨率下拉、Scale、Maximize on Play、Stats 浮层 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 `Edit -> Pause (Ctrl+Shift+P)` Checkable 菜单与 Play 态编辑菜单守卫 |

---

## 6. 验收测试清单

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | Play 运行带移动/旋转脚本的场景 → 按 `Ctrl+Shift+P` 或点工具栏 `Pause` | 物体运动与动画立刻冻结，但 Scene/Game 画面继续正常渲染，可在 Scene 视口漫游观察 |
| **V2** | 暂停状态下连续点击 `Step` 按钮 5 次 | 每次点击游戏逻辑精确前进恰好 1 帧，随后再次冻结 |
| **V3** | 编辑态先按下 `Pause` 再点击 `Play` | 进入 Play 后执行完首帧初始化自动停在首帧 |
| **V4** | 切换 Game 视口分辨率（`Free Aspect` ↔ `16:9` ↔ `1080x1920`） | RT 帧末重建无 RHI 报错，相机宽高比正确；有运行时 UI 时按钮命中位置与显示一致，无后端时游戏输入仍正常 |
| **V5** | 勾选 `Stats` 浮层 | Game 视口右上角实时显示 FPS、帧耗时、分辨率、DrawCall 与对象数 |
| **V6** | Play 态下检查 `File -> Save` / `Assets -> Create` / `Edit -> Undo` | 全部置灰禁用，防止运行态脏数据覆写工程文件 |
