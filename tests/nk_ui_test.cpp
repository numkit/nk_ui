// tests/nk_ui_test.cpp
// Headless TestDriver tests for GuiKitUiHost and EmbeddedUiAppManager.
#include <gtest/gtest.h>

#include <guikit/testing/test_driver.hpp>
#include <keel/string.h>
#include <numkit/engine/engine.hpp>
#include <numkit/nk_lang/lang.hpp>
#include <numkit/nk_lang/runtime.hpp>
#include <numkit/nk_ui/embedded_ui_manager.hpp>
#include <numkit/nk_ui/guikit_ui_host.hpp>
#include <numkit/nk_ui/ui_host.hpp>

namespace {

TEST(NkUiTest, HeadlessGuiKitUiHostClickWithImmediateSettle)
{
    static constexpr keel::StringRef kSrc =
        "ui = use(\"ui\");\n"
        "count = box(0);\n"
        "ui.run(fn() {\n"
        "    ui.Heading(\"Counter Demo\");\n"
        "    ui.Label(fmt(\"count={}\", *count));\n"
        "    if ui.Button(\"Inc\") {\n"
        "        *count = *count + 1;\n"
        "    }\n"
        "}, .title = \"Counter\", .width = 480, .height = 320);\n";

    numkit::Engine eng;
    numkit::nk_lang::install(eng);
    numkit::nk_ui::GuiKitUiHost host;
    numkit::nk_ui::install(eng, &host);

    bool sawInitial = false;
    bool sawAfterClick = false;
    guikit::TestDriver driver;
    host.setHeadlessDriver(&driver, [&](guikit::TestDriver &d) {
        sawInitial = d.ContainsText("count=0");
        d.Click("Inc");
        sawAfterClick = d.ContainsText("count=1");
    });

    const auto res = numkit::nk_lang::evalSourceSafe(eng, kSrc);
    host.clearHeadlessDriver();
    numkit::nk_ui::setUiHost(eng, nullptr);

    ASSERT_TRUE(res.ok) << res.errorMessage.c_str();
    EXPECT_TRUE(sawInitial);
    EXPECT_TRUE(sawAfterClick);
}

TEST(NkUiTest, EmbeddedUiAppManagerLifecycleAndClick)
{
    static constexpr keel::StringRef kSrc =
        "ui = use(\"ui\");\n"
        "toggled = box(false);\n"
        "ui.run(fn() {\n"
        "    ui.Heading(\"Embedded Slot\");\n"
        "    st = \"STATE=OFF\";\n"
        "    if *toggled { st = \"STATE=ON\"; }\n"
        "    ui.Label(st);\n"
        "    if ui.Button(\"Flip\") {\n"
        "        *toggled = !(*toggled);\n"
        "    }\n"
        "}, .title = \"Slot Demo\", .width = 640, .height = 400);\n";

    EXPECT_TRUE(numkit::nk_ui::EmbeddedUiAppManager::scriptCallsUiRun(kSrc));

    numkit::nk_ui::EmbeddedUiAppManager mgr({}, 300u);
    keel::String msg;
    keel::u64 appId = 0u;
    ASSERT_TRUE(mgr.launchSource(kSrc, "slot_demo.nk", "/data/apps/slot_demo.nk", msg, appId))
        << msg.c_str();
    EXPECT_NE(appId, 0u);

    numkit::nk_ui::EmbeddedUiAppInfo list[4]{};
    const keel::usize count = mgr.listRunningApps(keel::MutArrayRef<numkit::nk_ui::EmbeddedUiAppInfo>(list, 4u));
    ASSERT_EQ(count, 1u);
    EXPECT_EQ(list[0].appId, appId);
    EXPECT_EQ(list[0].slotPid, 301u);
    EXPECT_EQ(list[0].title.as_ref(), keel::StringRef("Slot Demo"));

    guikit::TestDriver driver;
    driver.SetViewport({640.0f, 400.0f});
    driver.Mount([&](guikit::Context &ui) { mgr.renderApp(appId, ui); }, 2u);
    EXPECT_TRUE(driver.ContainsText("STATE=OFF"));
    driver.Click("Flip");
    EXPECT_TRUE(driver.ContainsText("STATE=ON"));

    mgr.closeApp(appId);
    EXPECT_EQ(mgr.listRunningApps(keel::MutArrayRef<numkit::nk_ui::EmbeddedUiAppInfo>(list, 4u)), 0u);
}

TEST(NkUiTest, AstUiRunDetectionIgnoresCommentsStringsAndSupportsAliases)
{
    using numkit::nk_ui::EmbeddedUiAppManager;

    EXPECT_FALSE(EmbeddedUiAppManager::scriptCallsUiRun("// ui = use(\"ui\"); ui.run(fn() {})\nprint(1);\n"));
    EXPECT_FALSE(EmbeddedUiAppManager::scriptCallsUiRun("s = \"ui.run(\"; print(s);\n"));
    EXPECT_FALSE(EmbeddedUiAppManager::scriptCallsUiRun("ui.run(fn() {})\n"));

    EXPECT_TRUE(EmbeddedUiAppManager::scriptCallsUiRun("u = use(\"ui\"); u.run(fn() { u.Label(\"hi\"); });"));
    EXPECT_TRUE(EmbeddedUiAppManager::snippetCallsUiRun("ui.run(fn() { ui.Label(\"hi\"); })", "ui"));
    EXPECT_FALSE(EmbeddedUiAppManager::snippetCallsUiRun("// ui.run(fn() {})\nx = 42", "ui"));
    EXPECT_FALSE(EmbeddedUiAppManager::snippetCallsUiRun("print(\"ui.run(\")", "ui"));
}

} // namespace
