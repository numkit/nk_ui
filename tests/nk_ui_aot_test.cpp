// tests/nk_ui_aot_test.cpp
// Component-mode (emitMain=false) AOT E2E test for all 21 `.nk` `use("ui")` widgets.
#include <gtest/gtest.h>

#include <keel/format.h>
#include <keel/fs.h>
#include <keel/process.h>
#include <numkit/codegen/aot.hpp>
#include <numkit/engine/engine.hpp>
#include <numkit/nk_codegen/aot.hpp>
#include <numkit/nk_codegen/module_codegen.hpp>
#include <numkit/nk_ui/aot_host.hpp>
#include <numkit/nk_ui/ui_host.hpp>

namespace {

namespace aot = numkit::codegen::aot;

TEST(NkUiAotTest, AllUiWidgetsAliasClosureRunAndDecoupledHost)
{
    numkit::Engine eng;
    numkit::nk_ui::install(eng);
    numkit::nk_codegen::registerModuleCodegen(eng, &numkit::nk_ui::uiAotModuleCodegen());

    // 1. Missing standalone host module with emitMain=true produces a clean diagnostic.
    bool threwMissingUiHost = false;
    keel::String missMsg;
    try {
        numkit::nk_codegen::AotOptions noHostOpts;
        noHostOpts.emitMain = true;
        numkit::nk_codegen::bindEngineAotOptions(eng, noHostOpts);
        keel::discard(numkit::nk_codegen::transpileSource(
            "u = use(\"ui\");\nu.run(fn() { u.Label(\"hi\"); });\n", noHostOpts, "ui_no_host.nk"));
    } catch (const keel::Exception &e) {
        threwMissingUiHost = true;
        missMsg = keel::String::from(e.what());
    }
    EXPECT_TRUE(threwMissingUiHost);
    EXPECT_NE(missMsg.find("'ui' AOT host module"), keel::kInvalidIndex) << missMsg.c_str();

    if (!aot::available()) GTEST_SKIP() << "no external C++ compiler configured";

    // 2. Pure component mode (emitMain=false, zero guikit dependency) covering all 21 widgets.
    static constexpr keel::StringRef kUiSrc =
        "u = use(\"ui\");\n"
        "Variant = enum { Primary; Info; }\n"
        "Border = struct { width: f64; radius: f64; }\n"
        "drawHelper = fn(cv: u.Canvas, rc: u.Rect) {\n"
        "    if rc.width > 0.0 && rc.height > 0.0 {\n"
        "        cv.fillRect(rc, .color = 0x112233FF);\n"
        "        cv.fillRoundedRect(rc, .radius = 4.0, .color = 0x223344FF);\n"
        "        cv.drawText(rc, \"ok\", .color = 0xFFFFFFFF, .fontSize = 12.0, .align = \"center\");\n"
        "    }\n"
        "}\n"
        "u.run(fn() {\n"
        "    iVal = 2;\n"
        "    fVal = 1.5;\n"
        "    bVal = false;\n"
        "    cVal = true;\n"
        "    sVal = \"abc\";\n"
        "    selIdx = 1;\n"
        "    items = [\"one\", \"two\"];\n"
        "    u.Card(.gap = 8.0, .padding = 6.0, .border = Border(.width = 1.0, .radius = 4.0)) {\n"
        "        u.Row(.gap = 4.0) {\n"
        "            u.Column(.gap = 2.0) {\n"
        "                u.Heading(\"H\", .level = 2);\n"
        "                u.Label(\"L\");\n"
        "                if u.Button(\"B\", .variant = Variant.Primary) { u.wake(); }\n"
        "            }\n"
        "            u.ScrollArea(.maxHeight = 200.0) {\n"
        "                u.Slider(&iVal, 0.0, 10.0, .format = \"{:.0f}\");\n"
        "                u.StepSlider(&fVal, 0.0, 10.0, .step = 0.5);\n"
        "                u.Switch(&bVal, .label = \"S\");\n"
        "                u.Checkbox(&cVal, .label = \"C\");\n"
        "                u.InputField(&sVal, .placeholder = \"P\");\n"
        "                u.Select(&selIdx, items, .placeholder = \"Pick\");\n"
        "            }\n"
        "        }\n"
        "        u.SplitView(.ratio = 0.4, .vertical = true) {\n"
        "            u.TabBar() {\n"
        "                u.Tab(\"Main\") {\n"
        "                    u.CanvasWidget(.width = 120.0, .height = 80.0, .draw = fn(cv, rc) {\n"
        "                        drawHelper(cv, rc);\n"
        "                        cv.strokePolyline(rc, [1.0, 2.0, 3.0]);\n"
        "                    });\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "        u.Modal(.title = \"M\", .onClose = fn() {}) {\n"
        "            u.toast(\"done\", .variant = Variant.Info);\n"
        "        }\n"
        "    }\n"
        "}, .title = \"All Widgets\", .width = 800, .height = 600, .maxFrames = 1);\n";

    numkit::nk_codegen::AotOptions opts;
    opts.emitMain = false;
    numkit::nk_codegen::bindEngineAotOptions(eng, opts);
    const numkit::nk_codegen::AotResult em = numkit::nk_codegen::transpileSource(kUiSrc, opts, "all_ui.nk");
    EXPECT_TRUE(em.usesModuleContext);
    EXPECT_TRUE(em.requiresEmscriptenWasm);
    EXPECT_FALSE(em.requiresSdk);
    EXPECT_NE(em.cppSource.find("<numkit/nk_ui/rt_aot.hpp>"), keel::kInvalidIndex) << em.cppSource.c_str();

    keel::String fullCpp = em.cppSource.clone();
    fullCpp.append(
        "\nstruct StubCanvas final : numkit::nk_ui::UiCanvas {\n"
        "    keel::i64 hits = 0;\n"
        "    void fillRect(const numkit::nk_ui::UiRect &, keel::u32) override { ++hits; }\n"
        "    void fillRoundedRect(const numkit::nk_ui::UiRect &, keel::f64, keel::u32) override { ++hits; }\n"
        "    void strokePolyline(const numkit::nk_ui::UiRect &, keel::ArrayRef<keel::f64>, keel::i64, keel::f64, keel::f64, keel::u32, keel::f64) override { ++hits; }\n"
        "    void drawText(const numkit::nk_ui::UiRect &, keel::StringRef, keel::u32, keel::f64, keel::StringRef) override { ++hits; }\n"
        "};\n"
        "struct StubUiHost final : numkit::nk_ui::UiHost {\n"
        "    keel::i64 widgets = 0;\n"
        "    StubCanvas cv;\n"
        "    void run(const numkit::nk_ui::UiRunOpts &, keel::FunctionRef<void()> pass) override { pass(); }\n"
        "    void wake() noexcept override { ++widgets; }\n"
        "    void toast(keel::StringRef, keel::StringRef) override { ++widgets; }\n"
        "    void card(keel::u64, const numkit::nk_ui::UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void row(keel::u64, const numkit::nk_ui::UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void column(keel::u64, const numkit::nk_ui::UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void splitView(keel::u64, keel::f64, bool, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void tabBar(keel::u64, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void tab(keel::u64, keel::StringRef, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void modal(keel::u64, keel::StringRef, keel::FunctionRef<void()> c, keel::FunctionRef<void()> b) override { ++widgets; c(); b(); }\n"
        "    void scrollArea(keel::u64, const numkit::nk_ui::UiBoxOpts &, keel::FunctionRef<void()> b) override { ++widgets; b(); }\n"
        "    void heading(keel::u64, keel::StringRef, keel::i64) override { ++widgets; }\n"
        "    void label(keel::u64, keel::StringRef) override { ++widgets; }\n"
        "    bool button(keel::u64, keel::StringRef, keel::StringRef, keel::StringRef) override { ++widgets; return true; }\n"
        "    bool slider(keel::u64, keel::f64 &v, keel::f64, keel::f64, keel::StringRef) override { ++widgets; v += 1.0; return true; }\n"
        "    bool stepSlider(keel::u64, keel::f64 &v, keel::f64, keel::f64, keel::f64 s, keel::StringRef) override { ++widgets; v += s; return true; }\n"
        "    bool toggleSwitch(keel::u64, bool &v, keel::StringRef) override { ++widgets; v = !v; return true; }\n"
        "    bool checkbox(keel::u64, bool &v, keel::StringRef) override { ++widgets; v = !v; return true; }\n"
        "    bool inputField(keel::u64, keel::String &v, keel::StringRef) override { ++widgets; v = keel::String::from(\"xyz\"); return true; }\n"
        "    bool select(keel::u64, keel::i64 &v, keel::ArrayRef<keel::String>, keel::StringRef) override { ++widgets; v = 2; return true; }\n"
        "    void canvasWidget(keel::u64, keel::f64, keel::f64, keel::FunctionRef<void(numkit::nk_ui::UiCanvas &, const numkit::nk_ui::UiRect &)> d) override { ++widgets; d(cv, {0.0, 0.0, 120.0, 80.0}); }\n"
        "};\n"
        "int main() {\n"
        "    StubUiHost h;\n"
        "    nk_entry_main(h);\n"
        "    keel::println(\"W={} C={}\", h.widgets, h.cv.hits);\n"
        "    return (h.widgets >= 18 && h.cv.hits == 4) ? 0 : 1;\n"
        "}\n");

    auto tmp = keel::fs_create_temp_dir("nk_ui_aot_all_");
    ASSERT_TRUE(tmp.is_ok());
    const keel::String exe = keel::path_join(*tmp, keel::format("all_ui{}", keel::process_exe_extension()));
    const aot::CompileResult cr = aot::compileToExecutable(fullCpp, exe, numkit::nk_codegen::defaultCompileOptions(em));
    ASSERT_TRUE(cr.ok()) << cr.log.c_str() << "\ncpp:\n" << fullCpp.c_str();
    const aot::RunResult rr = aot::runExecutable(exe);
    EXPECT_EQ(rr.exitCode, 0) << rr.log.c_str();
    EXPECT_NE(rr.log.find("C=4"), keel::kInvalidIndex) << rr.log.c_str();
    keel::discard(keel::fs_remove_all(*tmp));
}

} // namespace
