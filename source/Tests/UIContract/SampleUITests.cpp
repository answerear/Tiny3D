// Copyright (c) 2024 Answer Wong. MIT License.
// Replaces Common/main.cpp only in the Windows integration test targets.
#include <Tiny3D.h>
#include <RmlUi/Core.h>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace
{
    using namespace Tiny3D;
    namespace fs = std::filesystem;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return false; } } while (false)

    // Change only the deployed file timestamps. Restore them even on a failed assertion.
    struct WatchProbe
    {
        fs::path path;
        fs::file_time_type stamp;
        bool advance(const char *file)
        {
            std::error_code error;
            if (path.empty())
            {
                auto deployed = fs::path(Dir::getAppPath()) / "assets/samples/ui" / file;
                stamp = fs::last_write_time(deployed, error);
                if (error)
                    return false;
                path = deployed;
            }
            auto current = fs::last_write_time(path, error);
            if (error)
                return false;
            fs::last_write_time(path, current + std::chrono::seconds(1), error);
            return !error;
        }
        ~WatchProbe()
        {
            std::error_code error;
            if (!path.empty())
                fs::last_write_time(path, stamp, error);
        }
    };

    struct Scenario
    {
        WatchProbe layout, style;
        int frame = 0;
        bool done = false;
        UICanvas canvas;
        UIConnection action;
        fs::path probe;
        int calls = 0;

        ~Scenario()
        {
            std::error_code error;
            if (!probe.empty())
                fs::remove(probe, error);
        }

        // Reuse the dedicated sample's camera, not the MRT or batching scene.
        bool lifecycle()
        {
            auto *ui = T3D_AGENT.getUISystem();
            if (frame == 18)
            {
                CHECK(!canvas.valid() && !action.connected() && Rml::GetNumContexts() == 0);
                CHECK(calls == 1);
                done = true;
                return true;
            }
            const auto &cameras = T3D_SCENE_MGR.getCurrentScene()->getCameras();
            CHECK(cameras.size() == 1);
            Camera *camera = cameras.begin()->second;
            auto *owner = camera->getGameObject();
            UIDocumentStatus status;
            if (frame == 11)
            {
                ui->releaseAll();
                ui->releaseAll();
                CHECK(Rml::GetNumContexts() == 0);
                UICanvasDesc desc;
                desc.phase = UIRenderPhase::kBeforePostProcess;
                CHECK(ui->createCanvas(camera, desc, canvas) == T3D_OK);
                CHECK(canvas.bindModel("test", {{"hp", 86}}) == T3D_OK);
                CHECK(canvas.onAction("hit", [this]() { ++calls; }, action) == T3D_OK);
                String path = "assets/samples/ui/test_" + camera->getUUID().toString() + ".rml";
                auto file = fs::path(Dir::getAppPath()) / path;
                CHECK(!fs::exists(file));
                probe = file;
                CHECK(canvas.loadDocument(path) == T3D_OK);
            }
            else if (frame == 12 || frame == 13)
            {
                CHECK(canvas.getDocumentStatus(status) == T3D_OK && status.state == UIDocumentState::kFailed);
                CHECK(status.result == T3D_ERR_NOT_FOUND);
                if (frame == 12)
                {
                    std::ofstream file(probe);
                    file << R"(<rml><head><title>Test</title><link type="text/rcss" href="main.rcss"/></head>)"
                            R"(<body data-model="test"><button id="hit" data-event-click="hit">{{ hp }}</button></body></rml>)";
                    CHECK(file.good());
                }
                else
                {
                    owner->setActive(false);
                    CHECK(canvas.reloadDocument() == T3D_OK);
                    CHECK(canvas.setValue("hp", 66) == T3D_OK);
                }
            }
            else if (frame == 14)
            {
                CHECK(canvas.getDocumentStatus(status) == T3D_OK && status.state == UIDocumentState::kPending);
                owner->setActive(true);
            }
            else
            {
                CHECK(canvas.getDocumentStatus(status) == T3D_OK && status.state == UIDocumentState::kReady);
                CHECK(Rml::GetNumContexts() == 1 && Rml::GetContext(0)->GetNumDocuments() == 1);
                auto *hit = Rml::GetContext(0)->GetDocument(0)->GetElementById("hit");
                CHECK(hit && hit->GetInnerRML() == "66");
                CHECK(calls == (frame == 17 ? 1 : 0));
                hit->Click();
                if (frame == 17)
                    GameObject::destroy(owner); // The just-queued click must not be delivered.
                else
                    T3D_INPUT.setEnabled(frame == 16);
            }
            ++frame;
            return true;
        }

        bool step()
        {
            if (frame >= 11)
                return lifecycle();
            CHECK(Rml::GetNumContexts() == 1);
            auto *context = Rml::GetContext(0);
            CHECK(context && context->GetNumDocuments() == 1);
            auto *doc = context->GetDocument(0);
            CHECK(doc);
            Rml::ElementList elements;
            doc->GetElementsByTagName(elements, "button");
            TMap<String, Rml::Element *> buttons;
            for (auto *element : elements)
            {
                const auto action = element->GetAttribute<String>("data-event-click", "");
                CHECK(!action.empty() && buttons.emplace(action, element).second);
            }
            if (auto *hud = doc->GetElementById("hud"))
            {
                CHECK(buttons.size() == 5);
                const String text = hud->GetInnerRML();
                auto *clicks = doc->GetElementById("clicks");
                CHECK(clicks && clicks->GetInnerRML().find(std::to_string(frame == 0 ? 0 : frame < 8 ? 1 : 2)) != String::npos);
                if (frame == 0)
                {
                    CHECK(text.find("HP 86") != String::npos && text.find("Score 120") != String::npos);
                    CHECK(text.find("Potion x 2") != String::npos && text.find("Arrow x 15") != String::npos);
                    doc->SetAttribute("probe", true);
                    buttons.at("ping")->Click();
                    for (int i = 0; i < 10; ++i)
                        buttons.at("hit")->Click();
                    buttons.at("add_score")->Click();
                    buttons.at("add_item")->Click();
                }
                else
                {
                    CHECK(text.find("HP 0") != String::npos && text.find("Score 145") != String::npos);
                    if (frame <= 8)
                        CHECK(text.find("Item 3 x 1") != String::npos);
                    if (frame >= 2 && frame <= 4)
                        CHECK(!doc->HasAttribute("probe")); // New document, same model.
                    if (frame >= 5 && frame <= 7)
                        CHECK(doc->HasAttribute("probe"));  // Style reload only.
                    doc->SetAttribute("probe", true);
                    if (frame <= 3)
                        CHECK(layout.advance("main.rml"));
                    else if (frame <= 6)
                        CHECK(style.advance("main.rcss"));
                    else if (frame == 7)
                        buttons.at("ping")->Click();
                    else if (frame == 8)
                        for (int i = 0; i < 4; ++i)
                            buttons.at("remove_item")->Click();
                    else if (frame == 9)
                    {
                        // GetInnerRML also contains the hidden data-for template.
                        CHECK(text.find("Potion x") == String::npos && text.find("Arrow x") == String::npos);
                        CHECK(text.find("Item 3 x") == String::npos);
                        buttons.at("add_item")->Click();
                    }
                    else
                    {
                        CHECK(text.find("Item 1 x 1") != String::npos);
                    }
                }
            }
            else if (doc->GetElementById("stats_box"))
            {
                CHECK(buttons.size() == 3);
                if (frame)
                {
                    const bool enabled = frame == 2;
                    CHECK(T3D_RENDER_PIPELINE.isDynamicBatchEnabled() == enabled);
                    CHECK(doc->QuerySelector(enabled ? ".active_on" : ".active_off"));
                }
                const char *steps[] = {"disable_batch", "enable_batch", "toggle_batch"};
                if (frame < 3)
                    buttons.at(steps[frame])->Click();
                else
                    done = true;
            }
            else
            {
                CHECK(doc->GetElementById("hud_panel") && buttons.size() == 8);
                const char *steps[] = {"mode_normal", "mode_alpha_one", "mode_uniform_zero", "mode_clear_rect",
                                       "cycle_mode", "toggle_pause", "hide_hud", "show_hud"};
                if (frame < 5)
                {
                    const char *classes[] = {"active_ok", "active_warn", "active_warn", "active_rect"};
                    CHECK(buttons.at(steps[frame % 4])->IsClassSet(classes[frame % 4]));
                }
                if (frame == 5)
                    CHECK(buttons.at("toggle_pause")->IsClassSet("paused"));
                if (frame == 6 || frame == 7)
                    CHECK(buttons.at("show_hud")->IsVisible() == (frame == 6));
                if (frame < 8)
                    buttons.at(steps[(frame + 1) % 8])->Click();
                else
                {
                    CHECK(buttons.at("mode_normal")->IsClassSet("active_ok"));
                    done = true;
                }
            }
            ++frame;
            return true;
        }

        void tick()
        {
            if (!step() || done)
                T3D_AGENT.requestExit();
            else
                T3D_AGENT.postFrameEndTask([this]() { tick(); });
        }
    };
}

int main(int argc, char **argv)
{
    Tiny3D::Agent engine;
    if (engine.init(argc, argv, true, true) != T3D_OK || !engine.getUISystem())
        return 1;
    Scenario scenario;
    engine.postFrameEndTask([&]() { scenario.tick(); });
    engine.run();
    if (!scenario.done || Rml::GetNumContexts() != 0)
        return 1;
    std::printf("Sample UI passed: %d frames, no remaining contexts\n", scenario.frame);
    return 0;
}
