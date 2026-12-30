# 运行时 UI 系统接口设计（Core 侧）

> 业务通过 `T3D_AGENT.getUISystem()` **创建画布、提交状态、响应动作**。Core 负责公开契约与帧驱动；插件向 `Agent` 注册实现，负责把契约适配到具体 UI 库。
>
> §3–§6 说明引擎驱动接口与接入点；[§7](#7-业务公开接口) 定义业务 API 并给出示例。§8 是待执行的回归清单，不是测试结果。
>
> 相关文档：
> - [`RmlUi-Integration-Design-todo.md`](RmlUi-Integration-Design-todo.md)：本接口的第一个实现。
> - [`Runtime-UI-System-Design-todo.md`](Runtime-UI-System-Design-todo.md)：此前的自研 UI 方案，UI 本体部分已被 RmlUi 方案取代。

---

## 1. 背景：Core 够不着 UI 的几个地方

运行时 UI 作为可选的独立模块（`T3DRmlUi` 链接 `T3DCore`），依赖方向决定了 Core 不能直接调用它。但有几件事必须由 Core 在特定时机触发：

| 需求 | 时机 | 不能交给 UI 模块自己做的原因 |
|------|------|------------------------------|
| 释放 UI 的 GPU 资源与全局缓存 | `~Agent` 中 RHI 销毁之前 | 插件的 `shutdown()` 在 `~Agent` 末尾的 `unloadPlugins()`（`T3DAgent.cpp:248`）才执行，那时 RHI（`:117-126`）和渲染资源管理器（`:219-220`）早已销毁。渲染后端自己也是插件，不能把所有插件的关闭整体提前 |
| 在后处理之后绘制屏幕空间 UI | 每台相机效果链与 blit 之后（`T3DForwardRenderPipeline.cpp:591-595` 之间） | 管线现有的钩子都在效果链之前（`onPostRender`，`:566`）；`Application::onRender` 拿不到相机与它的最终目标 |
| 刷新布局与数据绑定 | 所有游戏逻辑（含 `onLateUpdate`）之后 | 由 UI 组件的 `onUpdate` 做，顺序取决于组件更新队列，不确定 |
| 屏蔽 UI 点击穿透 | 游戏逻辑读输入时 | 业务与编辑器需要通过 Core 查询最近一次输入结果 |
| 编辑器卸载业务 DLL 前清理 UI | `PlayModeController::unloadGamePlugin` | 只有宿主掌握卸载时机，必须在卸载前经 Core 清理回调 |

### 1.1 考虑过的方案

| 方案 | 问题 |
|------|------|
| Agent 提供「拆除前回调」列表（`addPreShutdownCallback`） | 只解决关闭顺序；多一套注册机制和顺序约定 |
| `Plugin` 增加 `preShutdown()` 虚函数 | 只解决关闭顺序；让所有插件的生命周期变复杂 |
| `CameraBehaviour` 增加 `onRenderOverlay` 虚函数 | 只解决绘制时机；多个 UI 组件之间的绘制顺序、输入分发仍无人统筹 |
| **Core 定义 `UISystem` 接口，UI 模块实现并注册** | 一次性覆盖上表全部需求；与渲染器的组织方式一致 |

### 1.2 先例：渲染器

引擎已有完全相同的结构：Core 定义 `RHIRenderer` 抽象，D3D11 / GL4 / Vulkan / Metal 插件实现后在 `install` 时调用 `T3D_AGENT.addRHIRenderer`（`T3DAgent.h:294`，示例 `T3DMetalPlugin.cpp:66`），`uninstall` 时 `removeRHIRenderer`；Agent 只持有接口，在 `~Agent` 中直接调用 `destroy()`。UI 照搬这套做法，插件接口本身不需要任何改动。

---

## 2. 设计边界

### 2.1 接口覆盖什么

同一套 `UISystem` 服务两类调用方：

- 业务：为相机创建画布，按值提交模型和列表，订阅无参数命名动作，请求加载或重载资源，查询状态、关闭画布。业务决定游戏规则，资源决定显示方式。
- 生命周期：启动、关闭。
- 帧驱动：每帧更新、按相机绘制。
- 查询：指针是否在 UI 上、UI 是否占用键盘。
- 编辑器配合：卸载业务代码前释放所有 UI 实例。

### 2.2 接口不覆盖什么

`Samples`（包括 `21-RmlUiApp`）与 `GamePlugin` 只通过 `<Tiny3D.h>` 或已聚合它的公共头使用引擎 API。不得包含或前置声明插件、第三方 UI 类型，不添加其 include 路径或直接链接其库，也不按实现类型名反射创建组件。构建顺序、插件配置、库和资源打包是部署层的职责。

具体组件、Context、DOM、原生监听器、模型适配和布局刷新只在后端实现中使用。Core 不解析标记或选择具体插件。业务可传 `.rml` 路径，但不在 C++ 中拼接标记或样式，不持有原生指针，不轮询节点。布局、条件样式、列表和动作声明留在 RML/RCSS 资源里。

更换后端时可以沿用业务的状态字段和动作名，布局资源与路径仍需适配。首版不提供通用 DOM 包装、双向表单、脚本绑定或新布局格式。

**编辑器里的两种画布不能混用**：

- **运行时受管画布**：业务在 Play 或独立运行时调用 `UISystem::createCanvas`，通过 `UICanvas` 管理文档、状态和动作。句柄、订阅和运行时状态不写入场景。已有同类组件时创建失败，不接管或覆盖原配置。
- **持久化场景画布**：Inspector 通过通用反射机制编辑场景组件，保存文档路径、排序、缩放和渲染阶段等配置。编辑器菜单应按后端声明的组件用途发现候选，检查相机宿主及单实例约束，不写死类型名，也不用临时 `UICanvas` 代替可序列化组件。专用菜单和用途元数据是编辑器待办，不是现有 Core 接口。

### 2.3 其它约定

- **同一时刻只有一套 UI 实现**：单槽位，不像渲染器那样维护列表。
- **编辑器 ImGui 不在此列**：ImGui 是编辑器自身的界面，不进 Player，与本接口无关。
- **可选**：未登记 UI 实现时，`Agent::getUISystem()` 返回 `nullptr`。普通样例只跳过 HUD，保留游戏逻辑和自检；专用样例报告缺少前置条件。配置显式要求却找不到插件属于启动错误，不能靠业务判空处理。

---

## 3. 引擎驱动接口（节选）

以下只列引擎调用的接口。`UISystem` 同时提供 §7 的 `createCanvas`；启动、更新、绘制、全局清理均不由业务驱动。

```cpp
// source/Core/Include/UI/T3DUICanvas.h、T3DUISystem.h（省略业务入口和后端扩展点）
namespace Tiny3D
{
    /**
     * \brief 运行时 UI 的绘制阶段
     */
    enum class UIRenderPhase : uint32_t
    {
        /// 场景绘制之后、相机效果链之前，UI 会参与后处理（对齐 Unity Screen Space - Camera）
        kBeforePostProcess = 0,
        /// 相机效果链与 blit 之后，UI 不受后处理影响（对齐 Unity Screen Space - Overlay）
        kOverlay,
    };

    /**
     * \brief 运行时 UI 系统接口
     * \remarks 由 UI 实现模块（如 T3DRmlUi）实现，并在插件 install 时通过
     *          Agent::setUISystem 注册。所有方法都在主线程调用。
     */
    class T3D_ENGINE_API UISystem : public Object
    {
    public:
        /// 实现名称，用于日志
        virtual const String &getName() const = 0;

        /**
         * \brief 启动
         * \remarks 调用时 RHI、渲染资源管理器、AssetManager 均已就绪。
         *          失败时 Agent 记录错误并注销该实现，引擎继续运行。
         */
        virtual TResult startup() = 0;

        /**
         * \brief 关闭，释放全部 GPU 资源与全局缓存
         * \remarks 在 ~Agent 最开始调用，此时 RHI 与资源管理器仍然有效、场景尚未卸载。
         *          调用之后不会再收到 update / render；之后才销毁的 UI 组件必须能容忍这一点。
         */
        virtual void shutdown() = 0;

        /**
         * \brief 每帧更新
         * \remarks 在 Agent::update 中 Scene::update 之后调用。实现在这里投递本帧输入、
         *          执行 UI 回调、刷新布局与数据绑定。编辑模式下同样调用（用于静态预览），
         *          是否处理输入由实现根据 T3D_INPUT.isEnabled() 决定。
         */
        virtual void update() = 0;

        /**
         * \brief 绘制某台相机上的 UI
         * \param [in] ctx : RHI 上下文；进入时上一个 pass 已结束
         * \param [in] camera : 当前相机；该相机没有 UI 时实现应立即返回
         * \param [in] target : 本阶段的绘制目标。kBeforePostProcess 为相机源目标，
         *                      kOverlay 为相机最终目标（窗口或 RT）
         * \param [in] phase : 绘制阶段
         * \remarks 需自行 setRenderTarget + beginPass / endPass，不要清屏；
         *          退出时无需 reset，管线随后会 reset。不得在这里执行任何 UI 回调或改动布局。
         */
        virtual void render(RHIContext *ctx, Camera *camera, RenderTarget *target, UIRenderPhase phase) = 0;

        /// 指针是否落在可交互的 UI 上（截至最近一次 update）
        virtual bool isPointerOverUI() const = 0;

        /// 是否有 UI 输入框占用键盘（截至最近一次 update）
        virtual bool wantsKeyboard() const = 0;

        /**
         * \brief 释放所有 UI 实例，以及可能引用业务代码的缓存
         * \remarks 编辑器卸载业务插件 DLL 之前调用。调用后 UI 系统仍可继续使用，
         *          新创建的 UI 组件照常工作。
         */
        void releaseAll();  // Core 清理受管记录，再由后端 releaseAllImpl() 释放实例
    };
}
```

```cpp
// T3DTypedef.h
T3D_DECLARE_SMART_PTR(UISystem);
```

```cpp
// T3DAgent.h
/**
 * \brief 注册运行时 UI 实现；传 nullptr 表示注销
 * \return 已有其它实现注册时返回错误，不替换
 * \remarks 插件 install 时调用。渲染器尚未初始化时只登记，由 Agent::init
 *          在渲染器与窗口就绪后调用 startup；否则立即 startup。
 */
TResult setUISystem(UISystemPtr system);

/// 当前 UI 实现；未加载 UI 时为 nullptr
UISystem *getUISystem() const { return mUISystem.get(); }

UISystemPtr mUISystem {nullptr};
bool        mUISystemStarted {false};
```

`isPointerOverUI()` / `wantsKeyboard()` 反映最近一次输入处理结果。场景 `onUpdate` 早于本帧 UI 投递，不能据此判断刚落下的触点是否命中。按钮由动作处理；需要本帧命中的全屏轻触逻辑应放到 UI 投递后的应用阶段，避免同一次点击又触发场景操作。

---

## 4. Core 调用点

| 调用 | 位置 | 说明 |
|------|------|------|
| `startup()` | `Agent::init`：`initRenderer()`（`T3DAgent.cpp:428`）与默认窗口创建（`:434-445`）之后、`applicationDidFinishLaunching`（`:450`）之前；`Settings` 版本的 `init`（`:462` 起）同理 | 插件在 `initRenderer` 之前加载（`:421`），注册时 RHI 还未就绪，所以推迟到这里。放在 `applicationDidFinishLaunching` 之前，应用在启动回调里就能创建 UI |
| `update()` | `Agent::update`：`scene->update()`（`:892`）之后 | 场景不存在时同样调用，UI 可以独立于场景存在（如启动加载界面） |
| `render(..., kBeforePostProcess)` | `ForwardRenderPipeline::renderForward`：`invokeCameraBehaviours(ctx, camera, false)`（`T3DForwardRenderPipeline.cpp:566`）之后 | `target` 传 `rt`（相机源目标，没有源目标时即最终目标） |
| `render(..., kOverlay)` | 同上：blit（`:591`）之后、`ctx->reset()`（`:595`）之前 | `target` 传 `camera->getRenderTarget()` |
| `shutdown()` | `~Agent`：`mFrameEndTasks.clear()`（`:110`）之后、`stopRenderThread()`（`:117`）之前；调用后 `mUISystem = nullptr` | 先于 RHI 销毁、场景卸载。后续插件 `uninstall` 里的 `setUISystem(nullptr)` 成为空操作 |
| `releaseAll()` | `PlayModeController::unloadGamePlugin`：`flushPendingDestroys()`（`PlayModeController.cpp:210`）之后、`T3D_AGENT.unloadPlugin` 之前 | 打开工程、热重载、关闭工程都经过这个函数，一处覆盖所有卸载路径 |
| `wantsKeyboard()` | `EditorApp` 的输入门控（`EditorApp.cpp:879-897`） | Play 模式下 UI 输入框获得焦点时，ImGui 不再控制系统文本输入，避免互相关闭输入法 |
| `isPointerOverUI()` | 游戏代码 | 经 `T3D_AGENT.getUISystem()` 判空后查询，注意 §3 的命中时机 |

编辑器中，编辑器场景相机与 GameView 相机都会经过 `renderForward`。实现按相机判断有没有 UI，编辑器相机上不挂 UI 组件，自然不绘制。

---

## 5. 生命周期时序

```mermaid
sequenceDiagram
    participant P as UI 插件
    participant A as Agent
    participant U as UISystem 实现
    participant R as ForwardRenderPipeline

    Note over A: Agent::init
    A->>P: loadPlugins → install
    P->>A: setUISystem(impl)（仅登记）
    A->>A: initRenderer / 创建窗口
    A->>U: startup()

    loop 每帧
        A->>A: pollEvents（实现自己的 AppEvent 监听器入队）
        A->>A: Scene::update（游戏逻辑）
        A->>U: update()（投递输入、UI 回调、布局）
        A->>R: render
        R->>U: render(camera, srcTarget, kBeforePostProcess)
        R->>R: 效果链 + blit
        R->>U: render(camera, finalTarget, kOverlay)
    end

    Note over A: ~Agent
    A->>U: shutdown()
    A->>A: 销毁 RHI、卸载场景（UI 组件在此析构）
    A->>P: unloadPlugins → uninstall
    P->>A: setUISystem(nullptr)（空操作）
```

---

## 6. 实现方须遵守的约定

| 方面 | 约定 |
|------|------|
| 注册 | 插件 `install` 中 `setUISystem`，`uninstall` 中 `setUISystem(nullptr)`。注册失败（已有其它实现）时插件应放弃初始化并返回错误 |
| 输入 | 实现自行注册 `IAppEventListener`（`Application::addEventListener`），事件只入队，在 `update()` 中投递。投递前检查 `T3D_INPUT.isEnabled()`，坐标经 Core `Input` 的指针映射转换（编辑器 GameView 需要，见 RmlUi 文档 §6.2） |
| 回调时机 | 所有 UI 回调（事件、数据绑定）只在 `update()` 中执行。`render()` 只绘制，保证渲染阶段不会运行游戏代码或脚本 |
| 绘制 | 进入 `render()` 时上一个 pass 已结束；自行 `setRenderTarget + setViewport + beginPass`，不清屏，结束时 `endPass`。不得假设继承任何渲染状态 |
| 开销 | `render()` 对每台相机、每个阶段都会调用，相机没有 UI 时必须廉价返回 |
| GPU 资源 | 只通过 `RHIContext` 与渲染资源管理器创建和使用；释放靠丢弃智能指针，交给资源管理器 `GC()`（`T3DAgent.cpp:735-736`），RHI 线程开启时同样安全 |
| 关闭 | `shutdown()` 必须释放全部 GPU 资源。之后才析构的 UI 组件（场景在 `shutdown` 之后卸载）不得再访问 GPU 资源，只做登记的注销 |
| UI 组件 | 由实现模块定义并通过 RTTR 注册，Core 不认识它们。需要在编辑模式预览的组件应 `executeInEditMode`（`T3DGameObject.cpp:60-70`） |
| 业务代码引用 | `releaseAll()` 之后，实现内部不得再持有任何指向业务插件代码的函数指针、虚表或回调 |

---

## 7. 业务公开接口

### 7.1 入口、句柄与状态

业务只需 `#include <Tiny3D.h>`。以下是 `Tiny3D` 命名空间中的 C++17 接口摘要，省略导出宏、内部成员及 §3 已列的系统方法。声明见 [模型](../../source/Core/Include/UI/T3DUIModel.h)、[画布](../../source/Core/Include/UI/T3DUICanvas.h) 与 [系统](../../source/Core/Include/UI/T3DUISystem.h)。`createCanvas` 是既有 `UISystem` 的成员，创建和订阅都返回 `TResult`，通过最后一个参数交付结果。

```cpp
struct UICanvasDesc
{
    UIRenderPhase phase {UIRenderPhase::kOverlay};
    int32_t sortOrder {0};
    Real dpRatio {0};  // <= 0 使用平台自动值
};

enum class UIDocumentState { kEmpty, kPending, kReady, kFailed };
struct UIDocumentStatus
{
    UIDocumentState state {UIDocumentState::kEmpty};
    TResult result {T3D_OK};
    String path;
    String message;
};

enum class UIScalarKind { kBool, kInt32, kFloat, kString };
using UIScalar = TVariant<bool, int32_t, float, String>;
using UIRow = TMap<String, UIScalar>;
struct UIList
{
    TMap<String, UIScalarKind> columns;
    TArray<UIRow> rows;
};
using UIValue = TVariant<bool, int32_t, float, String, UIList>;
using UIState = TMap<String, UIValue>;

class UIConnection
{
public:
    UIConnection() = default;
    UIConnection(UIConnection&&) noexcept;
    UIConnection &operator=(UIConnection&&) noexcept;
    UIConnection(const UIConnection&) = delete;
    UIConnection &operator=(const UIConnection&) = delete;
    ~UIConnection();
    void disconnect();
    bool connected() const;
};

class UICanvas
{
public:
    UICanvas() = default;
    bool valid() const;
    TResult bindModel(const String &name, const UIState &initial);
    TResult setValue(const String &key, const UIValue &value);
    TResult onAction(const String &name, TFunction<void()> fn, UIConnection &out);
    TResult loadDocument(const String &path);
    TResult reloadDocument();
    TResult getDocumentStatus(UIDocumentStatus &out) const;
    TResult close();
};

// UISystem 的 public 成员
TResult createCanvas(Camera *camera, const UICanvasDesc &desc, UICanvas &out);
```

### 7.2 创建与所有权

- 所有操作都在引擎主线程执行。系统须已启动，相机及宿主有效、宿主已激活并能执行 Awake。`out` 必须为空或已失效；失败不覆盖有效句柄，只回滚本次创建的组件。
- 每个相机宿主最多一块受管画布，每块最多一个模型和一份主文档。已有同类组件时报重复，不接管 Inspector 或场景配置的画布。多个相机可以使用同名模型，状态和订阅互相隔离。
- `UICanvas` 默认无效，可复制，不拥有组件，析构不会关闭画布。任一副本 `close()` 或宿主实际销毁后，全部副本失效。`close()` 可重复调用。暂时停用宿主只暂停交互和更新，不删除模型。
- `UIConnection` 只能移动，移动赋值先释放原订阅，析构自动断开。保留令牌，在业务对象开始析构、切换场景或应用终止时主动 `disconnect()`，可重复调用。回调不要强持有保存它的对象。

### 7.3 状态数据

`bindModel` 一次声明全部字段和初值，静态文档可省略。`setValue` 只能按原类型更新已有字段，失败保留旧值。值在返回前保存为快照，不绑定调用方地址。同一刷新批次同名键以最后一次写入为准，等值标量不重复标脏。

- 模型、字段、动作名以 ASCII 字母开头，其后只用字母、数字、下划线，区分大小写。动作和变量不重名，避开 `it`、`it_index`、`ev`、`true`、`false`、`size`、`literal` 等保留名。
- 字符串是 UTF-8 纯文本，使用显式 `String("ON")`；超出 `int32_t` 范围的统计值格式化为十进制文本，不截断。
- `UIList.columns` 至少声明一列，空表也要保留列定义。每行的键和标量类型须与列完全一致。仅在列表变化时整表提交，不绑定行地址，不支持按索引写入或嵌套列表。

### 7.4 动作、文档与错误

1. 顺序为 `createCanvas` → `bindModel` → `onAction` → `loadDocument`。订阅要求已绑定模型、回调非空且输出令牌未连接。首次有效加载请求锁定字段、动作名和路径。每个无参数动作最多一个活动订阅；可断开后重新订阅已声明动作，未订阅时忽略。旧事件不能交给新订阅。
2. `loadDocument` 成功仅表示请求受理，状态从 `kEmpty` 转为 `kPending`。在下一次活动画布加载点尝试，停用时保留请求。重复请求同一路径不重复加载；更换路径须关闭后重建。
3. `getDocumentStatus` 返回按值快照。`kReady` 表示主文档已加载并显示，不保证所有资源或表达式正确；`kFailed` 记录错误，不逐帧重试。用 `reloadDocument()` 或受监控的资源变更触发重试；未指定路径时不能重载，已有待处理请求时不重复排队。重载复用模型与订阅，不保证焦点、滚动位置、未绑定文本或失败时的旧画面。`message` 仅诊断用，不作控制流。
4. 空相机报 `T3D_ERR_INVALID_POINTER`；非法名称、空路径、类型或顺序错误报 `T3D_ERR_INVALID_PARAM`；已知缺失的键或文件报 `T3D_ERR_NOT_FOUND`；重复项报 `T3D_ERR_DUPLICATED_ITEM`；过期句柄的写入和查询报 `T3D_ERR_INVALID_ID`；后端创建或加载失败报 `T3D_ERR_FAIL`。区分请求的同步返回值与异步加载的 `status.result`。关闭不是文档状态。

### 7.5 最小示例

以下独立示例使用示意资源 `health.rml`，不是 `main.rml` 的完整模型。假定已挂载资源、宿主地址稳定，退出前调用 `stop()`。无 UI 时普通样例可直接跳过此初始化。

```cpp
#include <Tiny3D.h>
using namespace Tiny3D;

class HealthHud
{
    UICanvas canvas;
    UIConnection hit;
    int32_t hp {86};

public:
    TResult start(Camera *camera)
    {
        auto *ui = T3D_AGENT.getUISystem();
        if (!ui) return T3D_ERR_NOT_FOUND;
        TResult rc = ui->createCanvas(camera, UICanvasDesc{}, canvas);
        if (T3D_FAILED(rc)) return rc;
        rc = canvas.bindModel("hud", UIState{{"hp", hp}});
        if (T3D_SUCCEEDED(rc))
            rc = canvas.onAction("hit", [this]() {
                hp = hp > 10 ? hp - 10 : 0;
                if (T3D_FAILED(canvas.setValue("hp", hp)))
                    T3D_LOG_ERROR("HealthHud", "hp update failed");
            }, hit);
        if (T3D_SUCCEEDED(rc))
            rc = canvas.loadDocument("assets/samples/ui/health.rml");
        if (T3D_FAILED(rc)) stop();
        return rc;
    }

    void stop() { hit.disconnect(); canvas.close(); }
};
```

对应的 RML 片段。点击 `hit` 只表达意图，扣血和下限由业务决定，`.low` 样式在 RCSS 中定义。

```xml
<body data-model="hud">
  <p data-class-low="hp &lt; 30">HP {{ hp }}</p>
  <button type="button" data-event-click="hit">Hit -10</button>
</body>
```

### 7.6 帧内与退出时序

1. `pollEvents()` 只收集输入；场景 `onUpdate` / `onLateUpdate` 发布本帧状态。`UISystem::update()` 投递输入，后端只将动作入队，不在遍历原生节点时调用业务。
2. 输入桥返回后，Core 按顺序校验画布和订阅身份并派发本批动作。动作不合并，回调里的 `setValue` 可在本帧提交。回调中断开或关闭立即阻止后续派发；实际释放和重载等到安全点。布局期间新增动作留到下次派发，丢弃旧文档未派发动作。
3. 处理延迟清理、资源变更和加载，同步尺寸、提交脏值，每个有效活动画布正常布局更新一次。首帧加载前的输入不追投。应用 `onPreRender`、相机绘制和 `onPostRender` 不刷新布局；此时提交的统计在下一次 UI 更新可见。
4. `close()`、宿主销毁及 `releaseAll()` 应先停发动作、清空对应队列和业务回调、失效句柄，再安全释放后端对象。业务 DLL 卸载须等回调栈退出且临时回调副本销毁；`releaseAll()` 后可重新 Play，旧句柄和令牌不能命中新对象。`shutdown()` 复用清理流程并在 RHI 销毁前关闭后端。释放画布不等于可带存活组件卸载后端 DLL。

---

## 8. 验证

以下为回归要点，平台、构建组合、交互和退出结果须分别实测记录。

- **Core 契约**：使用无需 GPU 的最小测试后端验证双画布同名字段隔离、复制后关闭、重复创建与失败回滚、未知键和错型保留原值、空表与缺列、清空后重填。一次更新内两次点击应执行两次，只提交最终值；首个回调自取消或关闭时跳过第二次。断开再订阅、系统替换及 Agent 退出后，旧事件、句柄和令牌均不得影响新对象。
- **集成**：验证首帧初值、缺文件仅报告一次、修复后显式重试、热重载保持状态且不重复触发。检查键鼠、中文 IME、触摸防穿透、相机销毁、反复 Play / Stop 和退出前无残留回调。三个样例和 `TINY3D_BUILD_RMLUI` 开关的验收见 [RmlUi 接入设计 §10、§14](RmlUi-Integration-Design-todo.md)。

渲染调用点可另外使用测试实现验证：

- 在独立测试目标中使用 `DebugUISystem`：`render(kOverlay)` 画一个半透明色块，`render(kBeforePostProcess)` 画另一个色块，`update` 统计帧数，`isPointerOverUI` 在鼠标位于色块内时返回 true。
- **验收**：
  - 相机挂灰度等后处理时，`kOverlay` 色块保持原色，`kBeforePostProcess` 色块被处理。
  - D3D11 / GL4 / Vulkan 下 `kOverlay` 色块下方的场景内容保留（验证不清屏，见 §9 第 1 项）。
  - 编辑器 GameView 显示色块，Scene View 不显示。
  - 退出引擎时 `shutdown` 先于 RHI 销毁被调用，无崩溃、无泄漏。
  - 编辑器热重载业务插件时 `releaseAll` 被调用。

### 8.1 可执行回归与本次结果

Windows 已配置 `TINY3D_BUILD_SAMPLES=ON`、`TINY3D_BUILD_RMLUI=ON` 后，在仓库根目录用 PowerShell 执行。测试目标位于 `source/Tests/UIContract/`，不参与默认构建；关闭 UI 时仍可单独构建并运行 `UIContractTests`。

同一目录下有两层测试，按**目标**区分依赖：

- `UIContractTests` 验证 Core 契约，不能依赖具体后端。新增通用用例只验证公开行为，不用原生 DOM 作为断言依据。
- `RmlModelTests` 和三个 `*AppUITests` 是 RmlUi 后端白盒测试，仅在开关打开时构建。前者直接验证适配器，后者由独立测试入口模拟点击、读取 DOM。原生头和库仅供这些测试目标私用，不能传给共用的样例源码、正式可执行目标或公共测试支持库。后续可将这组用例移到后端测试目录。

```powershell
$tests = 'UIContractTests','RmlModelTests','RmlUiAppUITests','DynamicBatchAppUITests','ClearColorMRTAppUITests'
cmake --build source/vs2019-x64 --config Debug --target $tests
if ($LASTEXITCODE) { throw '测试目标构建失败' }
Push-Location source/bin/Windows/Debug
try {
    foreach ($test in $tests) {
        & ".\$test.exe"
        if ($LASTEXITCODE) { throw "$test 失败" }
    }
} finally { Pop-Location }
```

- **Windows x64 / Debug / D3D11**：Core C01–C06、真实解析器的三份布局与 16 个命名动作、64 行列表扩容及清空均通过。三个 `*AppUITests` 只替换样例 `main`，在真实主循环的帧末触发按钮，下一帧核对业务状态和界面；只有测试入口直接观察 DOM。
- **主 HUD**：扣血至 0、加分、清空后重新添加、RML 和 RCSS 各连续变更三次通过。通过修改并恢复部署副本时间戳测试监听，不改源码资产。`AssetManager` 返回组合档案；文件桥按挂载优先级查找实际磁盘档案，不监控 APK。重复 `releaseAll()` 后复用相机，验证文件缺失不逐帧重试、补齐后显式重载、停用期间保持等待、禁用输入丢弃点击、销毁宿主后令牌及画布失效。测试在部署目录临时创建并清理一份重试文档。
- **两个普通样例**：动态合批关闭、打开、切换及 MRT 四模式、轮换、暂停、隐藏、恢复通过。MRT 读回自检 `PASS=23, FAIL=0, SKIP=0`，自检预期的非法参数日志不是 UI 失败。Windows 同一目录 ON → OFF → ON，两普通样例 OFF 可启动；配置要求插件但库缺失时启动明确失败。三个样例及两套 Core 的导入表均无后端库。
- **Android x86_64 / Debug**：检查 21-RmlUiApp ON、22-DynamicBatchApp ON 和 OFF、01-HelloApp OFF 的 APK 配置、库和资源，使用 NDK `llvm-readelf -d` 核对样例链接边界。构建复用已生成的主机 `rpp.exe`。模拟器因 SurfaceFlinger 图层耗尽而无法创建窗口，未验证设备交互。
- **未覆盖**：真实键鼠与中文 IME、移动端轻触和拖动、DPI 与后处理视觉对照、编辑器反复 Play / Stop 及真实业务 DLL 卸载、静态宿主、其他 ABI 和图形后端。自动化的按钮调用不等同于物理输入验证。

---

## 9. 待确认项

| # | 问题 | 验证方式 |
|---|------|---------|
| 1 | Vulkan 后端在不调用 `clearColor` 时 `beginPass` 的 loadOp 是否为 `LOAD` | 读 `VKContext::beginPass`；§8 的半透明色块实测 |
| 2 | `ctx->reset()` 是否恢复 scissor 与 stencil 状态 | 读各后端 `reset()`；UI 设置 scissor 后下一台相机是否被裁 |
| 3 | 相机直接渲染到窗口（无源 RT）时，两个阶段的 `target` 相同，`kBeforePostProcess` 与 `kOverlay` 是否都能正确绘制 | §8 测试实现在无后处理的窗口相机上实测 |
| 4 | 无窗口的控制台应用（`ConsoleApplication`）加载 UI 插件时的行为 | 预期 `startup` 失败并被注销；实测确认不崩溃 |
