// tests/nk_ui_core_test.cpp
// Headless unit tests for numkit_nk_ui_core (zero guikit, zero nk_codegen).
#include <gtest/gtest.h>

#include <keel/atomic.h>
#include <numkit/engine/engine.hpp>
#include <numkit/nk_lang/lang.hpp>
#include <numkit/nk_lang/runtime.hpp>
#include <numkit/nk_ui/ui_host.hpp>

namespace {

using namespace numkit;
using namespace numkit::nk_ui;

struct RecordingCanvas final : UiCanvas {
    keel::i64 hits = 0;
    void fillRect(const UiRect &, keel::u32) override { ++hits; }
    void fillRoundedRect(const UiRect &, keel::f64, keel::u32) override { ++hits; }
    void strokePolyline(const UiRect &, keel::ArrayRef<keel::f64>, keel::i64, keel::f64, keel::f64, keel::u32, keel::f64) override { ++hits; }
    void drawText(const UiRect &, keel::StringRef, keel::u32, keel::f64, keel::StringRef) override { ++hits; }
};

struct RecordingHost final : UiHost {
    keel::Atomic<keel::i32> wakes{0};
    keel::i64 widgets = 0;
    RecordingCanvas cv;
    void run(const UiRunOpts &, keel::FunctionRef<void()> pass) override { pass(); }
    void wake() noexcept override { wakes.fetch_add(1, keel::MemoryOrder::Relaxed); }
    void toast(keel::StringRef, keel::StringRef) override { ++widgets; }
    void card(keel::u64, const UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void row(keel::u64, const UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void column(keel::u64, const UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void splitView(keel::u64, keel::f64, bool, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void tabBar(keel::u64, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void tab(keel::u64, keel::StringRef, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void modal(keel::u64, keel::StringRef, keel::FunctionRef<void()> c, keel::FunctionRef<void()> b) override { ++widgets; c(); b(); }
    void scrollArea(keel::u64, const UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }
    void heading(keel::u64, keel::StringRef, keel::i64) override { ++widgets; }
    void label(keel::u64, keel::StringRef) override { ++widgets; }
    bool button(keel::u64, keel::StringRef, keel::StringRef, keel::StringRef) override { ++widgets; return true; }
    bool slider(keel::u64, keel::f64 &v, keel::f64, keel::f64, keel::StringRef) override { ++widgets; v += 2.0; return true; }
    bool stepSlider(keel::u64, keel::f64 &v, keel::f64, keel::f64, keel::f64 s, keel::StringRef) override { ++widgets; v += s; return true; }
    bool toggleSwitch(keel::u64, bool &v, keel::StringRef) override { ++widgets; v = !v; return true; }
    bool checkbox(keel::u64, bool &v, keel::StringRef) override { ++widgets; v = !v; return true; }
    bool inputField(keel::u64, keel::String &v, keel::StringRef) override { ++widgets; v = keel::String::from("ok"); return true; }
    bool select(keel::u64, keel::i64 &v, keel::ArrayRef<keel::String>, keel::StringRef) override { ++widgets; v = 2; return true; }
    void canvasWidget(keel::u64, keel::f64, keel::f64, keel::FunctionRef<void(UiCanvas &, const UiRect &)> d) override {
        ++widgets;
        d(cv, {0.0, 0.0, 100.0, 60.0});
    }
};

TEST(NkUiCoreTest, BareEngineRejectsUiModule)
{
    Engine eng;
    nk_lang::install(eng);
    const auto res = nk_lang::evalSourceSafe(eng, "u = use(\"ui\");\n");
    EXPECT_FALSE(res.ok);
}

TEST(NkUiCoreTest, StructViewMethodValidationAndAllWidgetsWork)
{
    Engine eng;
    RecordingHost host;
    nk_ui::install(eng, &host);

    // Reject struct without view(self: ref)
    const auto bad = nk_lang::evalSourceSafe(eng, R"(
        ui = use("ui");
        NoView = struct { x: i64 = 0; }
        nv = NoView();
        ui.run(&nv);
    )");
    EXPECT_FALSE(bad.ok);

    // All widgets + struct.view + Canvas callback
    const auto ok = nk_lang::evalSourceSafe(eng, R"(
        ui = use("ui");
        App = struct {
            val: f64 = 1.0;
            view = fn(self: ref) {
                flag = false;
                txt = "";
                sel = 1;
                ui.Card(.gap = 4.0, .padding = 6.0) {
                    ui.Heading("T");
                    ui.Label("L");
                    if ui.Button("Go", .variant = .Primary) {
                        ui.Slider(&self.val, 0.0, 10.0, .format = "{:.1f}");
                        ui.StepSlider(&self.val, 0.0, 10.0, .step = 0.5);
                        ui.Switch(&flag, .label = "Sw");
                        ui.Checkbox(&flag, .label = "Cb");
                        ui.InputField(&txt, .placeholder = "Ph");
                        ui.Select(&sel, ["a", "b"], .placeholder = "Pick");
                        ui.wake();
                        ui.toast("done", .variant = .Info);
                    }
                    ui.CanvasWidget(.width = 100.0, .height = 60.0, .draw = fn(cv, rc) {
                        cv.fillRect(rc, .color = 0x112233FF);
                        cv.fillRoundedRect(rc, .radius = 4.0, .color = 0x223344FF);
                        cv.strokePolyline(rc, [1.0, 2.0, 3.0]);
                        cv.drawText(rc, "hi", .color = 0xFFFFFFFF, .fontSize = 12.0, .align = .Center);
                    });
                }
            }
        }
        app = App();
        ui.run(&app, .title = "Test", .width = 320, .height = 240);
    )");
    EXPECT_TRUE(ok.ok) << ok.errorMessage.c_str();
    EXPECT_GE(host.widgets, 12);
    EXPECT_EQ(host.cv.hits, 4);
    EXPECT_GE(host.wakes.load(keel::MemoryOrder::Relaxed), 1);
    setUiHost(eng, nullptr);
}

} // namespace
