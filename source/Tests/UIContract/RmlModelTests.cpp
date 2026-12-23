// Copyright (c) 2024 Answer Wong. MIT License.
// Plugin-side integration test. Run from the Windows runtime directory.
#include "T3DRmlModelAdapter.h"
#include <RmlUi/Core/ElementDocument.h>
#include <cstdio>

namespace
{
    using namespace Tiny3D;

    class Renderer final : public Rml::RenderInterface
    {
    public:
        Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 1; }
        void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
        void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
        Rml::TextureHandle LoadTexture(Rml::Vector2i &size, const Rml::String &) override
        {
            size = {32, 32};
            return 1;
        }
        Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
        void ReleaseTexture(Rml::TextureHandle) override {}
        void EnableScissorRegion(bool) override {}
        void SetScissorRegion(Rml::Rectanglei) override {}
    };

    class Diagnostics final : public Rml::SystemInterface
    {
    public:
        bool failed {false};
        bool LogMessage(Rml::Log::Type type, const Rml::String &text) override
        {
            if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT || type == Rml::Log::LT_WARNING)
            {
                std::fprintf(stderr, "%s\n", text.c_str());
                failed = true;
            }
            return true;
        }
    };

#define REQUIRE(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return false; } } while (false)

    bool check(const String &model, const String &path, const UIState &state, const TArray<String> &actions)
    {
        RmlModelAdapter adapter;
        auto *context = Rml::CreateContext(model, {1280, 720});
        REQUIRE(context);
        TMap<String, int> calls;
        struct Cleanup
        {
            const String &name;
            ~Cleanup() { Rml::RemoveContext(name); }
        } cleanup {model};
        REQUIRE(adapter.bind(context, model, state) == T3D_OK);
        for (const auto &action : actions)
            REQUIRE(adapter.declareAction(action, [&calls, action] { ++calls[action]; }) == T3D_OK);

        for (int pass = 0; pass < 4; ++pass)
        {
            auto *doc = context->LoadDocument("assets/samples/ui/" + path);
            REQUIRE(doc);
            doc->Show();
            context->Update();
            Rml::ElementList buttons;
            doc->GetElementsByTagName(buttons, "button");
            REQUIRE(buttons.size() == actions.size());
            for (auto *button : buttons)
                button->Click();
            for (const auto &action : actions)
                REQUIRE(calls[action] == pass + 1);

            if (model == "hud")
            {
                auto *hud = doc->GetElementById("hud");
                REQUIRE(hud && hud->GetInnerRML().find(pass ? "HP 26" : "HP 86") != String::npos);
                REQUIRE(adapter.setValue("hp", int32_t{26}) == T3D_OK);
                UIList items = std::get<UIList>(state.at("items"));
                for (int i = 0; i < 64; ++i)
                    items.rows.push_back({{"name", String("Potion")}, {"count", int32_t{i}}});
                REQUIRE(adapter.setValue("items", items) == T3D_OK);
                adapter.flush();
                context->Update();
                REQUIRE(hud->GetInnerRML().find("Potion x 63") != String::npos);
                REQUIRE(hud->QuerySelector(".low"));
                items.rows.clear();
                REQUIRE(adapter.setValue("items", items) == T3D_OK);
                adapter.flush();
                context->Update();
                REQUIRE(hud->GetInnerRML().find("Potion x") == String::npos);
            }
            else if (model == "batch")
            {
                REQUIRE(adapter.setValue("enabled", false) == T3D_OK);
                adapter.flush();
                context->Update();
                REQUIRE(doc->QuerySelector(".active_off"));
            }
            else
            {
                REQUIRE(adapter.setValue("mode", int32_t{3}) == T3D_OK);
                adapter.flush();
                context->Update();
                REQUIRE(doc->QuerySelector(".active_rect"));
            }
            doc->ReloadStyleSheet();
            context->UnloadAllDocuments();
        }
        return true;
    }
}

int main()
{
    Diagnostics diagnostics;
    Renderer renderer;
    Rml::SetSystemInterface(&diagnostics);
    Rml::SetRenderInterface(&renderer);
    if (!Rml::Initialise())
        return 1;
    if (!Rml::LoadFontFace("assets/samples/ui/NotoSansSC-Regular.otf", "Noto Sans SC",
            Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, true))
    {
        Rml::Shutdown();
        return 1;
    }
    Tiny3D::UIList items;
    items.columns = {{"name", Tiny3D::UIScalarKind::kString}, {"count", Tiny3D::UIScalarKind::kInt32}};
    Tiny3D::UIState stats {{"enabled", true}, {"touch_hint", false}};
    for (auto key : {"batches", "batched_objects", "unbatched_objects", "vertices", "indices",
                     "draw_calls", "shadow_calls", "forward_calls"})
        stats.emplace(key, String("0"));
    const bool ok = check("hud", "main.rml",
        {{"clicks", 0}, {"hp", 86}, {"score", 120}, {"items", items}},
        {"ping", "hit", "add_score", "add_item", "remove_item"})
        && check("batch", "dynamic_batch.rml", stats, {"toggle_batch", "enable_batch", "disable_batch"})
        && check("mrt", "clear_color_mrt.rml",
            {{"mode", 0}, {"visible", true}, {"paused", false}, {"scene_ready", true}},
            {"mode_normal", "mode_alpha_one", "mode_uniform_zero", "mode_clear_rect",
             "cycle_mode", "toggle_pause", "hide_hud", "show_hud"});
    Rml::Shutdown();
    if (!ok || diagnostics.failed)
        return 1;
    std::puts("RmlModelTests: 3 layouts, 16 actions, list resizing and reloads passed");
    return 0;
}
