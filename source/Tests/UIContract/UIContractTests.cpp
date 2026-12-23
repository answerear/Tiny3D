// Copyright (c) 2024 Answer Wong. MIT License.
#include <Tiny3D.h>
#include <cstdio>
#include <limits>
#include <memory>

namespace
{
    using namespace Tiny3D;

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: %s failed: %s\n", __FILE__, __LINE__, __func__, #expr); \
    return false; \
} } while (false)

    // The default Camera constructor skips the global component registry.
    struct TestCamera final : Camera {};

    class FakeUI final : public UISystem
    {
    public:
        struct Context
        {
            Camera *host;
            UIState shown;
            UIState pending;
            int dirtyCount {0};
        };

        TMap<uint64_t, Context> contexts;
        uint64_t created {0};
        uint64_t loading {0};
        int loads {0};
        int closes {0};
        int declarations {0};
        bool failCreation {false};

        const String &getName() const override
        {
            static const String name("FakeUI");
            return name;
        }

        TResult startup() override { return T3D_OK; }
        void shutdown() override { releaseAll(); }
        void render(RHIContext *, Camera *, RenderTarget *, UIRenderPhase) override {}
        bool isPointerOverUI() const override { return false; }
        bool wantsKeyboard() const override { return false; }

        void hit() { queueAction(loading, "hit"); }
        void finishLoad(TResult result = T3D_OK) { reportDocumentStatus(loading, result); }

        void update() override
        {
            dispatchActions();
            // Core validates and forwards writes. The backend batches by key.
            for (auto &entry : contexts)
            {
                Context &ctx = entry.second;
                for (auto &write : ctx.pending)
                {
                    ctx.shown[write.first] = std::move(write.second);
                    ++ctx.dirtyCount;
                }
                ctx.pending.clear();
            }
        }

    private:
        TResult createCanvasImpl(uint64_t id, Camera *camera, const UICanvasDesc &) override
        {
            // Each standalone camera represents one active host.
            for (const auto &entry : contexts)
                if (entry.second.host == camera)
                    return T3D_ERR_DUPLICATED_ITEM;

            contexts.emplace(id, Context{camera});
            if (failCreation)
            {
                contexts.erase(id);
                return T3D_ERR_FAIL;
            }
            created = id;
            return T3D_OK;
        }

        TResult bindModelImpl(uint64_t id, const String &, const UIState &initial) override
        {
            contexts.at(id).shown = initial;
            return T3D_OK;
        }

        TResult setValueImpl(uint64_t id, const String &key, const UIValue &value) override
        {
            contexts.at(id).pending[key] = value;
            return T3D_OK;
        }

        TResult declareActionImpl(uint64_t, const String &) override
        {
            ++declarations;
            return T3D_OK;
        }

        void loadDocumentImpl(uint64_t id, const String &) override
        {
            loading = id;
            ++loads;
        }

        void closeCanvasImpl(uint64_t id) override
        {
            ++closes;
            contexts.erase(id);
        }

        void releaseAllImpl() override { contexts.clear(); }
    };

    bool createHud(FakeUI &ui, Camera *camera, UICanvas &canvas)
    {
        CHECK(ui.createCanvas(camera, {}, canvas) == T3D_OK);
        CHECK(canvas.bindModel("hud", {{"hp", int32_t{86}}}) == T3D_OK);
        return true;
    }

    bool C01_isolation(FakeUI &ui, Camera *camera)
    {
        TestCamera other;
        UICanvas a, b;
        CHECK(createHud(ui, camera, a));
        const auto idA = ui.created;
        CHECK(createHud(ui, &other, b));
        const auto idB = ui.created;
        CHECK(a.setValue("hp", int32_t{76}) == T3D_OK);
        ui.update();
        CHECK(std::get<int32_t>(ui.contexts.at(idA).shown.at("hp")) == 76);
        CHECK(std::get<int32_t>(ui.contexts.at(idB).shown.at("hp")) == 86);

        UICanvas copy = a;
        CHECK(copy.close() == T3D_OK && !a.valid() && !copy.valid());
        CHECK(a.close() == T3D_OK && ui.closes == 1);
        CHECK(a.setValue("hp", int32_t{0}) == T3D_ERR_INVALID_ID);
        CHECK(b.setValue("hp", int32_t{66}) == T3D_OK);
        ui.update();
        CHECK(std::get<int32_t>(ui.contexts.at(idB).shown.at("hp")) == 66);
        CHECK(b.close() == T3D_OK);
        return true;
    }

    bool C02_validation(FakeUI &ui, Camera *camera)
    {
        UICanvas canvas;
        UIList items;
        items.columns = {{"name", UIScalarKind::kString}, {"count", UIScalarKind::kInt32}};
        CHECK(ui.createCanvas(camera, {}, canvas) == T3D_OK);
        CHECK(canvas.bindModel("hud", {{"hp", int32_t{86}}, {"items", items}}) == T3D_OK);
        const auto &ctx = ui.contexts.at(ui.created);
        const auto rows = [&]() -> const TArray<UIRow> & {
            return std::get<UIList>(ctx.shown.at("items")).rows;
        };
        CHECK(rows().empty());
        items.rows.push_back({{"name", String("Potion")}, {"count", int32_t{2}}});
        items.rows.push_back({{"name", String("Arrow")}, {"count", int32_t{15}}});
        CHECK(canvas.setValue("items", items) == T3D_OK);
        ui.update();
        CHECK(rows() == items.rows);

        CHECK(canvas.setValue("missing", false) == T3D_ERR_NOT_FOUND);
        CHECK(canvas.setValue("hp", 1.0f) == T3D_ERR_INVALID_PARAM);
        UIList bad = items;
        bad.rows.back().erase("count");
        CHECK(canvas.setValue("items", bad) == T3D_ERR_INVALID_PARAM);
        bad.rows.back()["count"] = String("15");
        CHECK(canvas.setValue("items", bad) == T3D_ERR_INVALID_PARAM);
        bad.rows.clear();
        bad.columns["count"] = UIScalarKind::kString;
        CHECK(canvas.setValue("items", bad) == T3D_ERR_INVALID_PARAM);
        CHECK(ctx.pending.empty());
        ui.update();
        CHECK(rows() == items.rows && std::get<int32_t>(ctx.shown.at("hp")) == 86);

        items.rows.clear();
        CHECK(canvas.setValue("items", items) == T3D_OK);
        ui.update();
        CHECK(rows().empty());
        items.rows.push_back({{"name", String("Key")}, {"count", int32_t{1}}});
        CHECK(canvas.setValue("items", items) == T3D_OK);
        ui.update();
        CHECK(rows() == items.rows);
        return true;
    }

    bool C03_batch(FakeUI &ui, Camera *camera)
    {
        UICanvas canvas;
        UIConnection hit;
        int32_t hp = 86;
        int calls = 0;
        bool writesOK = true;
        CHECK(createHud(ui, camera, canvas));
        CHECK(canvas.onAction("hit", [&] {
            ++calls;
            hp -= 10;
            if (canvas.setValue("hp", hp) != T3D_OK)
                writesOK = false;
        }, hit) == T3D_OK);
        CHECK(canvas.loadDocument("hud.rml") == T3D_OK);
        ui.hit(); // Pending input must not be replayed when the document becomes ready.
        ui.finishLoad();
        ui.hit();
        ui.hit();
        CHECK(calls == 0);
        ui.update();
        const auto &ctx = ui.contexts.at(ui.created);
        CHECK(calls == 2 && writesOK);
        CHECK(std::get<int32_t>(ctx.shown.at("hp")) == 66 && ctx.dirtyCount == 1);
        ui.update();
        CHECK(calls == 2 && ctx.dirtyCount == 1);
        return true;
    }

    bool C04_reentrancy(FakeUI &ui, Camera *camera)
    {
        UICanvas canvas;
        UIConnection hit;
        int calls = 0;
        CHECK(createHud(ui, camera, canvas));
        CHECK(canvas.onAction("hit", [&] { ++calls; hit.disconnect(); }, hit) == T3D_OK);
        CHECK(canvas.loadDocument("hud.rml") == T3D_OK);
        ui.finishLoad();
        ui.hit();
        ui.hit();
        ui.update();
        CHECK(calls == 1 && !hit.connected());

        CHECK(canvas.onAction("hit", [&] { ++calls; }, hit) == T3D_OK);
        ui.hit();
        hit.disconnect();
        bool deferred = false;
        CHECK(canvas.onAction("hit", [&] {
            ++calls;
            deferred = canvas.close() == T3D_OK && !canvas.valid() && ui.closes == 0;
        }, hit) == T3D_OK);
        ui.update();
        CHECK(calls == 1 && hit.connected() && ui.declarations == 1);
        ui.hit();
        ui.hit();
        ui.update();
        CHECK(calls == 2 && deferred && !hit.connected());
        CHECK(ui.closes == 1 && ui.contexts.empty());
        return true;
    }

    bool C05_replacement(Agent &agent, Camera *camera, UIConnection &late)
    {
        UICanvas old, next;
        UIConnection stale;
        int calls = 0;
        {
            SmartPtr<FakeUI> first = T3D_NEW FakeUI();
            CHECK(agent.setUISystem(first) == T3D_OK);
            CHECK(createHud(*first, camera, old));
            auto capture = std::make_shared<int>(0);
            std::weak_ptr<int> observer = capture;
            CHECK(old.onAction("hit", [capture] { ++*capture; }, stale) == T3D_OK);
            capture.reset();
            CHECK(old.loadDocument("hud.rml") == T3D_OK);
            first->finishLoad();
            first->hit();
            first->releaseAll();
            CHECK(observer.expired() && !stale.connected() && !old.valid());
            CHECK(createHud(*first, camera, next));
            CHECK(old.setValue("hp", int32_t{0}) == T3D_ERR_INVALID_ID);
            CHECK(next.valid() && first->contexts.size() == 1);
            CHECK(agent.setUISystem(nullptr) == T3D_OK);
            CHECK(agent.setUISystem(first) == T3D_OK);
            CHECK(!next.valid() && first->contexts.empty());
            CHECK(agent.setUISystem(nullptr) == T3D_OK);
        }

        // The new system can reuse both the first canvas and subscription numbers.
        SmartPtr<FakeUI> second = T3D_NEW FakeUI();
        CHECK(agent.setUISystem(second) == T3D_OK);
        UICanvas fresh;
        CHECK(createHud(*second, camera, fresh));
        CHECK(fresh.onAction("hit", [&] { ++calls; }, late) == T3D_OK);
        CHECK(fresh.loadDocument("hud.rml") == T3D_OK);
        second->finishLoad();
        CHECK(!old.valid() && !next.valid() && !stale.connected());
        stale.disconnect();
        CHECK(old.close() == T3D_OK && fresh.valid() && late.connected());
        second->hit();
        second->update();
        CHECK(calls == 1);
        second->releaseAll();
        return true;
    }

    bool C06_recovery(FakeUI &ui, Camera *camera)
    {
        UICanvas canvas, duplicate;
        UICanvasDesc desc;
        CHECK(ui.createCanvas(nullptr, {}, canvas) == T3D_ERR_INVALID_POINTER);
        desc.dpRatio = std::numeric_limits<Real>::infinity();
        CHECK(ui.createCanvas(camera, desc, canvas) == T3D_ERR_INVALID_PARAM);
        ui.failCreation = true;
        CHECK(ui.createCanvas(camera, {}, canvas) == T3D_ERR_FAIL);
        CHECK(!canvas.valid() && ui.contexts.empty());
        ui.failCreation = false;
        CHECK(ui.createCanvas(camera, {}, canvas) == T3D_OK);
        CHECK(ui.createCanvas(camera, {}, duplicate) == T3D_ERR_DUPLICATED_ITEM);
        CHECK(!duplicate.valid() && canvas.valid() && ui.contexts.size() == 1);

        UIConnection hit, extra;
        int calls = 0;
        CHECK(canvas.onAction("hit", [] {}, hit) == T3D_ERR_INVALID_PARAM);
        CHECK(canvas.reloadDocument() == T3D_ERR_INVALID_PARAM);
        CHECK(canvas.loadDocument("") == T3D_ERR_INVALID_PARAM && ui.loads == 0);
        CHECK(canvas.bindModel("hud", {{"hp", int32_t{86}}}) == T3D_OK);
        CHECK(canvas.onAction("hit", [&] { ++calls; }, hit) == T3D_OK);
        CHECK(canvas.onAction("hit", [] {}, extra) == T3D_ERR_DUPLICATED_ITEM);
        CHECK(!extra.connected() && hit.connected() && ui.declarations == 1);
        CHECK(canvas.loadDocument("hud.rml") == T3D_OK);
        CHECK(canvas.onAction("other", [] {}, extra) == T3D_ERR_INVALID_PARAM);
        CHECK(canvas.loadDocument("other.rml") == T3D_ERR_INVALID_PARAM);
        CHECK(canvas.loadDocument("hud.rml") == T3D_OK && ui.loads == 1);
        UIDocumentStatus status;
        CHECK(canvas.getDocumentStatus(status) == T3D_OK && status.state == UIDocumentState::kPending);
        ui.finishLoad(T3D_ERR_NOT_FOUND);
        CHECK(canvas.getDocumentStatus(status) == T3D_OK && status.state == UIDocumentState::kFailed);
        CHECK(status.result == T3D_ERR_NOT_FOUND && status.path == "hud.rml");
        ui.hit();
        CHECK(canvas.reloadDocument() == T3D_OK && ui.loads == 2);
        ui.finishLoad();
        CHECK(canvas.getDocumentStatus(status) == T3D_OK && status.state == UIDocumentState::kReady);
        ui.hit();
        CHECK(canvas.reloadDocument() == T3D_OK);
        ui.finishLoad(); // The old document's event must not reach this generation.
        ui.hit();
        ui.update();
        CHECK(calls == 1 && ui.contexts.size() == 1);
        return true;
    }

    bool runTests()
    {
        // Platform owns the thread manager used by ~Agent. Object needs a live
        // tracer even with tracing disabled. No Agent::init, window or renderer.
        Platform platform;
        ObjectTracer tracer;
        UIConnection late;
        {
            Agent agent;
            TestCamera camera;
            for (auto test : {C01_isolation, C02_validation, C03_batch, C04_reentrancy, C06_recovery})
            {
                SmartPtr<FakeUI> ui = T3D_NEW FakeUI();
                CHECK(agent.setUISystem(ui) == T3D_OK);
                CHECK(test(*ui, &camera));
                ui->releaseAll();
                CHECK(agent.setUISystem(nullptr) == T3D_OK);
            }
            CHECK(C05_replacement(agent, &camera, late));
        }
        CHECK(Agent::getInstancePtr() == nullptr && !late.connected());
        return true; // The token's destructor runs after ~Agent.
    }
}

int main()
{
    if (!runTests())
        return 1;
    std::puts("UIContractTests: C01-C06 passed");
    return 0;
}
