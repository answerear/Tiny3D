# ED-13 设计与实现计划：Play 态 Pause / Step、Game 视口增强与 Play 态编辑守卫

> **对应任务**：`ED-13`（覆盖并大幅扩展原 `T5-1`）  
> **覆盖缺失菜单项与工具栏**：
> - `Edit -> Pause`（`ID_MENU_ITEM_PAUSE`，`Ctrl+Shift+P`）
> - `Game` 工具栏 `Pause`（`ID_GAME_WINDOW_TOOL_BTN_PAUSE`）与 `Step`（`ID_GAME_WINDOW_TOOL_BTN_NEXT`）
> - `Game` 视口分辨率/宽高比选择器、Scale 缩放、`Maximize on Play`、`Stats` 性能浮层
> - 全局 Play 态编辑操作守卫（防止 Play 态误保存或破坏工程资产）  
> **涉及模块**：`source/Core/`（`Agent`、`Time` 与动画时钟）、`source/Editor/TinyEditor/`（控制器、视口、与 ED-24 共用的统计快照）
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
3. **`T3DAgent.cpp`、`T3DTime.cpp` 与 `T3DAnimationPlayer.cpp`**：
   - `Agent` 只有 `enterPlayMode()` / `exitPlayMode()` 切换 `mIsPlaying`。`beginFrame()` 先调 `Time::tick()`，之后才轮询事件、执行 `Agent::update()` 和渲染。仅跳过场景更新仍会累加游戏时间与 `mFixedAccumulator`，恢复时会补帧。
   - `EditorSceneImpl::update()` 已统一执行整树 Update 和 LateUpdate；`SkinnedGeometry::onUpdate()` 驱动播放器，但 `AnimationPlayer::updateBones()` 等路径另读墙钟。帧末 `AnimationPlayerMgr::update()` 负责蒙皮和延迟移除，不负责播放时间推进。

---

## 2. Core 扩展：帧开始确定模拟模式

> 以下为待增加的编辑器行为。Core 中编辑器专用声明、成员和实现成对使用 `#if defined(T3D_EDITOR)` 隔离，保持 Runtime 原有调度与 ABI。

### 2.1 `Agent` 新增接口

```cpp
// Agent 内，编辑器构建专用
public:
    bool isPaused() const { return mIsPaused; }
    void setPaused(bool paused);
    void requestStepFrame();
private:
    enum class SimulationMode { kNormal, kPaused, kStep };
    SimulationMode mFrameMode {SimulationMode::kNormal};
    bool mIsPaused {false};
    uint32_t mPendingSteps {0};
```

### 2.2 `Agent::beginFrame()` 与 `Time::tick()` 共用一次决策
1. UI 请求只改变待处理状态。`beginFrame()` 在 `tick` 前锁定 `mFrameMode`，直到帧末不再变更；帧中请求次帧生效。仅 Play 且暂停时消费步进队列，每个渲染帧最多消费一次，计数防溢出。恢复时取消未执行请求，退出 Play 或关闭工程时清空暂停和队列，不把 Play 的累积余量带入下一次会话。非 Play 保留编辑态调度。
2. 由 `Agent` 通过 `Time` 私有接口传递本帧模式。每帧只 tick 一次，始终按原逻辑采样并刷新 `mLastMSec`、夹取原始间隔，更新未缩放时间与渲染帧计数。暂停不是 `setTimeScale(0)`，也不调用 `Time::start()`；保留业务 `timeScale`（千分比，含 0），不在恢复时写回 1000。
3. 正常帧沿用 `raw * timeScale / 1000` 和现有固定步循环。进入暂停时只保留不足一步的余量 `r = mFixedAccumulator % fixedDeltaTime`，丢弃积压整步，之后暂停帧 `mDeltaTime = 0`、`mTime` 不变、余量不变。恢复只计最近一次墙钟采样后的正常间隔，不累计暂停时长。
4. Step 帧取 `h = Time::fixedDeltaTime()`（毫秒，默认 20，由配置注入）；直接令 `mDeltaTime = h`、`mTime += h`、累加器从 `r` 变为 `r+h`，不再叠加墙钟间隔或乘 `timeScale`。`Agent::update()` 只调一次私有 `stepFixed()` 消费 `h`，余量恢复为 `r`。仅在运行场景有效时接受步进，切场景前取消请求。

### 2.3 场景、动画及 UI 分界
- `Agent::update()` 保留 `T3D_EVENT_MGR.dispatchEvent()` 与 `mUISystem->update()`，仅对场景模拟段设门：暂停不执行 `flushPendingStart`、固定步和场景更新；Step 执行一次 `flushPendingStart`、一次 `fixedUpdate` 和一次 `scene->update()`（已含 LateUpdate），不再调用正常固定步循环或额外更新 runtime 子树。`mIsPaused` 全程为真，队列耗尽即停。
- 编辑器 Play 下，动画的推进、切换混合、暂停/恢复等计算时间差的路径统一用模拟时钟 `Time::time()`，切换时钟来源时重设基线；不让墙钟差值绕过暂停或在恢复时跳帧。保留 `SkinnedGeometry` 单一推进入口和帧末蒙皮、移除队列；ED-24 离线预览进入 Play 前必须退出。
- 系统事件、输入收尾、渲染、RHI 同步、延迟销毁、帧末任务与编辑器 ImGui 继续运行。Scene 相机与工具 UI 用 `Time::unscaledDeltaTime()` 或 ImGui 自身帧间隔，运行时 UI 布局/绘制沿用未缩放时间（当前后端已取 `Time::unscaledTime()`）。`EditorApp::engineUpdate()` 现有输入门控还需检查暂停态，阻止向业务转发交互动作且不在恢复时重放；直接读墙钟或自建线程的业务逻辑不在场景调度保证内。

---

## 3. `PlayModeController` 扩展与 Play 态编辑守卫

文件：`source/Editor/TinyEditor/PlayModeController.h` / `.cpp`

### 3.1 新增接口与预暂停语义
```cpp
bool isPaused() const { return mPrePlayPaused || T3D_AGENT.isPaused(); }
void togglePause();
void setPaused(bool paused);
void stepFrame();
```
- 编辑态 Pause 只设置 `mPrePlayPaused`。沿用 `play()` / `stop()` 帧末安全点；`doPlay()` 在 `enterPlayMode()` 后照常 `awakeRuntimeBehaviours()`，若预暂停则转移标记到 Agent 并排入一次 Step，下一帧完成 Start 和首个固定模拟帧后停住，不额外跑正常帧。
- 运行中点击 Step 原子地请求暂停并排入一步；已暂停则再排一步。非 Play 或切换中禁用 Step。进入失败、`doStop()`、项目关闭都清除预暂停和残留请求，场景重载失败也不遗留暂停状态。

### 3.2 主菜单与工具栏接线
按 ED-01 方式 A，`ID_MENU_ITEM_PLAY`、`ID_MENU_ITEM_PAUSE`、`ID_MENU_ITEM_STOP` 分别关联 `ID_CMD_GAME_PLAY`、`ID_CMD_GAME_PAUSE`、`ID_CMD_GAME_STOP`。三条命令使用 `kGlobalPlaySafe`，与工具栏共用启用条件和执行回调，均要求无模式切换或互斥构建任务。
- **`Edit -> Pause`**（`ID_MENU_ITEM_PAUSE`, `Ctrl+Shift+P`）：
  - 设为 **Checkable** 菜单项；
  - 启用条件：`PLAY_MODE_CTRL.canPlay()`（支持编辑态预暂停 + Play 态暂停）；
  - 勾选状态：`PLAY_MODE_CTRL.isPaused()`；
  - 仅 `ID_CMD_GAME_PAUSE` 的执行回调调用 `PLAY_MODE_CTRL.togglePause()`。
- **`UIGameWindow` 工具栏**：按钮 ID 只标识控件。按钮以对应命令 ID 调用 ED-01 `canExecute/execute`，不再直接调用控制器或重复注册菜单回调。
  - Play 开关：编辑时选 `ID_CMD_GAME_PLAY`，运行时选 `ID_CMD_GAME_STOP`；查询与点击时重新判断模式。
  - `ID_GAME_WINDOW_TOOL_BTN_PAUSE`：复用 `ID_CMD_GAME_PAUSE`，按下态读取 `isPaused()`。
  - `ID_GAME_WINDOW_TOOL_BTN_NEXT`：拟新增 `ID_CMD_GAME_STEP`（`Game.Step`，默认无键位），仅 `isPlaying()` 且运行场景有效时可用，由命令回调调用 `stepFrame()`。首期不允许穿透 Game 键盘捕获。

### 3.3 全局 Play 态编辑守卫（防破坏工程数据）
进入前由 ED-10 `EditorDocumentManager` 处理未保存文档；保存失败或取消不得进入 Play。当前 Stop 从磁盘重载运行场景。Play（含暂停、单步）及切换期间，命令查询与实际执行均须守卫，并与 ED-17 `EditorTaskManager` 的互斥任务状态一致：
- 禁用 `File -> Save` / `Save As` / `Save All` / `Save Project` / `New Scene` / `Open Scene` / `Open Recent Scene`；
- 禁用 `Assets -> Create -> *` / `Rename` / `Delete` / `Import` / `Reimport` / `Compile C++`；
- 禁用 `Edit -> Undo / Redo`（已在 `ED-02` 约定：保留编辑态栈、Play 期置灰）；
- 禁止增删组件、创建节点、重挂层级与编辑资产。仅允许在 Inspector 临时调试运行对象的非持久数值或在 Hierarchy 检视；不进编辑态 Undo、不标记文档脏，提示 `"Play Mode — Changes will not be saved"`。重载场景不能回滚外部文件写入。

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
- 与 ED-12 一致：按帧合并尺寸请求，经 `T3D_AGENT.postFrameEndTask` 在帧末安全重建颜色与深度纹理并更新 `mGameRT`。现有 `bindGameRenderTarget()` 只设 RT，需扩展为对运行相机同时设置 `setAspectRatio(Real(width) / height)`；首次创建、换场景与新增相机也走该路径。以实际图像矩形和已生效 RT 刷新 `T3D_INPUT.setPointerMapping(view, target)`，考虑缩放、滚动、黑边。游戏与运行时 UI 共用映射，视口不直接操作后端 Context。

### 4.2 `Scale` 缩放滑条、`Maximize on Play` 与 `Stats` 性能浮层
1. **`Scale` 缩放滑条**（`0.25x ~ 2.0x`）：在固定高分（如 1920×1080）超出小窗口时自动 Fit，并允许手动放大检视像素细节（带滚动条）。
2. **`Maximize on Play`**（Toggle 开关）：
   - 开启时进入 Play 态自动放大 Game 窗口（隐藏其他停靠面板或独立全视口展示），Stop 时恢复原 Docking 布局。
3. **`Stats` 性能浮层**（Toggle 开关，对齐 Unity Game View Stats 卡片）：
   - 开启后在 Game 视口右上角绘制半透明浮动统计框（`ImGui::GetWindowDrawList()` 或 `BeginChild` 浮层），显示：
     - **FPS & Frame Time (ms)**：`Agent::getCurrentFPS()` 与 `Agent::getFrameTimingStats().cpuFrameMs`，不以模拟 `deltaTime` 推算。
     - **Resolution**：当前 Game RT 分辨率与缩放比
     - **Rendering**：复用 `RenderPipeline::getFrameStats()` 的 `totalDrawCalls`、`shadowDrawCalls`、`forwardDrawCalls`、`dynamicBatchCount`、`batchedObjects`。这是最近一次 `cull` 起的管线统计，并非 Game 单相机计数；合批顶点数不是总顶点或三角形数。
     - **Scene Objects**：低频统计运行场景对象和活跃相机，标明采样范围。
   - 与 ED-24 共用一份只读快照：在下一帧 `EditorApp::engineUpdate()` 入口（绘制面板和下一次 `cull` 前）按值复制上个完整帧的计时和管线统计，关联上一渲染帧号。缺失或未产生有效样本显示 `N/A`；Stats 不依赖 Profiler 窗口或 Record，不建第二套计数器。

---

## 5. 涉及文件清单

| 文件路径 | 改动性质 | 说明 |
|----------|----------|------|
| `source/Core/{Include,Source}/Kernel/T3DAgent.*`、`T3DTime.*` | 修改 | 同帧锁定模式、时钟与固定步余量、场景调度和退出复位 |
| `source/Core/{Include,Source}/Animation/T3DAnimationPlayer.*` | 修改 | 编辑器 Play 动画统一模拟时钟，避免墙钟追帧 |
| `source/Editor/TinyEditor/EditorApp.*`、ED-24 共享采样层 | 修改 | 按帧复制已完成的 `FrameTimingStats` 与 `FrameStats` |
| `source/Editor/TinyEditor/PlayModeController.h` / `.cpp` | 修改 | 实现 `togglePause`、`setPaused`、`stepFrame` 与 `mPrePlayPaused` |
| `source/Editor/TinyEditor/EditorSceneImpl.h` / `.cpp` | 修改 | 解除 `1920x1080` 硬编码，增加帧末安全 `requestGameRenderTargetResize` |
| `source/Editor/TinyEditor/UIGameWindow.h` / `.cpp` | 修改 | 接通 Pause/Step 按钮，增加分辨率下拉、Scale、Maximize on Play、Stats 浮层 |
| `source/Editor/TinyEditor/UIMainWindow.cpp` | 修改 | 接通 `Edit -> Pause (Ctrl+Shift+P)` Checkable 菜单与 Play 态编辑菜单守卫 |

---

## 6. 验收测试清单

### 6.1 验证方式（`XXTests` 单测 + `D:\private\TestProj` 实机验证）

1. **自动化单测（`XXTests`）**：
   - 新增无头单测目标 `EditorPlayModeTests`（置于 `source/Tests/EditorPlayMode/`，链接 `T3DCoreEditor`），精确验证 `Agent` + `Time` 的 `kNormal/kPaused/kStep` 帧首锁定、固定步余量 `r` 保留、不同 `timeScale`（500/0/2000）下连续 Step 推进、长时间暂停恢复不追帧及退出复位（V2、V2a、V3）；同时回归双变体生命周期单测与 Undo 单测，验证 Runtime 无编辑器接口泄漏（V7）：
     ```powershell
     cmake --build source/vs2019-x64 --config Debug --target CoreObjectLifecycleTests CoreEditorObjectLifecycleTests EditorUndoRedoTests EditorPlayModeTests
     .\source\bin\Windows\Debug\CoreObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\CoreEditorObjectLifecycleTests.exe
     .\source\bin\Windows\Debug\EditorUndoRedoTests.exe
     .\source\bin\Windows\Debug\EditorPlayModeTests.exe
     ```
   - 若验证带运行时 UI 的 Game 视口分辨率映射（V4），同步回归 `UIContractTests`、`RmlModelTests`、`RmlUiAppUITests`。
2. **`D:\private\TestProj` 实机交互验证**：
   - 直接打开 `D:\private\TestProj`（`SimpleScene.tscene` 的 `Cube` 已挂自定义 `NewBehaviour`，可直接观察 Play/Pause/Step 驱动与 Stop 还原），实测 V1–V6 的 Pause、Step、预暂停、分辨率/宽高比切换、Scale、`Maximize on Play`、`Stats` 浮层及 Play 态编辑守卫：
     ```powershell
     .\source\bin\Windows\Debug\TinyEditor.exe -p D:\private -n TestProj -o
     ```

### 6.2 验收场景矩阵

| 编号 | 验收场景 | 预期结果 |
|------|----------|----------|
| **V1** | Play 运行带移动/旋转脚本的场景 → 按 `Ctrl+Shift+P` 或点工具栏 `Pause` | 物体运动与动画立刻冻结，但 Scene/Game 画面继续正常渲染，可在 Scene 视口漫游观察 |
| **V2** | 设置 `h=20ms`、暂停前余量 `7ms`，分别以 `timeScale=500/0/2000` 连发 5 次 Step | 5 帧各 1 次 FixedUpdate、Update、LateUpdate；模拟时间共加 100ms，余量仍 7ms，原缩放值不变，动画无双驱动 |
| **V2a** | 暂停 30 秒后恢复；观察普通动画、混合动画、输入与时钟 | 暂停 `deltaTime=0`、`time` 不变，未缩放时间与 UI 继续；恢复只计新间隔，不补帧、不跳动画、不回放业务输入 |
| **V3** | 预暂停再 Play，排入多步后 Stop 并重新 Play；再试取消进入和关闭工程 | 首次 Awake / Start 各一次并只运行首个模拟帧；后续会话无旧请求或预暂停残留 |
| **V4** | 切换 Game 视口分辨率（`Free Aspect` ↔ `16:9` ↔ `1080x1920`） | RT 帧末重建无 RHI 报错，相机宽高比正确；有运行时 UI 时按钮命中位置与显示一致，无后端时游戏输入仍正常 |
| **V5** | 开 Stats 并切换 ED-24 Record，暂停后对照同一帧 | FPS 仍更新；CPU 帧耗时、管线 DrawCall 与合批字段一致；关闭 Profiler 不影响浮层 |
| **V6** | Play、暂停及切换时经菜单、快捷键和 Inspector 尝试保存、建资产、Undo 和增删组件 | 统一拒绝，不落盘、不改编辑态撤销栈；临时运行值不污染文档 |
| **V7** | 分别构建编辑器与 Runtime，运行原有非编辑器样例 | 编辑态仍更新视口，Runtime 不依赖编辑器接口，原有固定步与动画行为不变 |
