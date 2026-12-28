#pragma once
// include/numkit/nk_ui/embedded_ui_manager.hpp
// Cooperative multi-slot runner hosting `.nk` `use("ui")` apps inside an existing `guikit::Context`.

#include <guikit/context.hpp>
#include <keel/array.h>
#include <keel/core.h>
#include <keel/function.h>
#include <keel/ref.h>
#include <keel/smart_ptr.h>
#include <keel/string.h>
#include <numkit/engine/engine.hpp>

namespace numkit::nk_ui {

struct EmbeddedUiAppInfo
{
    keel::u64 appId = 0u;
    keel::u64 slotPid = 0u;
    keel::FixedString<64> title{};
    keel::FixedString<160> sourcePath{};
};

/// Hosts one or more interactive `.nk` `use("ui")` scripts on cooperative worker threads
/// without opening separate OS windows. Each frame renders into the caller's `guikit::Context`
/// via `GuiKitUiHost::renderFrame(...)` (with 0-lag settle pass, IdScope, Modal, TabBar, Toast).
class EmbeddedUiAppManager
{
public:
    using EngineSetupFn = keel::Function<void(Engine &)>;

    explicit EmbeddedUiAppManager(EngineSetupFn setupFn = {}, keel::u64 pidBase = 200u);
    ~EmbeddedUiAppManager() noexcept;

    EmbeddedUiAppManager(const EmbeddedUiAppManager &) = delete;
    EmbeddedUiAppManager &operator=(const EmbeddedUiAppManager &) = delete;

    /// Returns true if `source` parses as `.nk`, imports `"ui"` (under any alias), and invokes `<alias>.run(...)`
    /// (or imports `run = use("ui").run` and calls `run(...)`).
    [[nodiscard]] static bool scriptCallsUiRun(keel::StringRef source) noexcept;

    /// Returns true if `source` parses as `.nk` (including single-expression REPL input) and invokes
    /// `<alias>.run(...)` for either an explicit `use("ui")` binding or `defaultUiAlias`.
    [[nodiscard]] static bool snippetCallsUiRun(keel::StringRef source,
                                                keel::StringRef defaultUiAlias = "ui") noexcept;

    /// Launches a `.nk` UI script on its own cooperative worker thread and waits until `ui.run(...)`
    /// registers its window title or fails during startup.
    [[nodiscard]] bool launchSource(keel::StringRef source,
                                    keel::StringRef virtualPath,
                                    keel::StringRef displayPath,
                                    keel::String &outMsg,
                                    keel::u64 &outAppId);

    [[nodiscard]] keel::usize listRunningApps(keel::MutArrayRef<EmbeddedUiAppInfo> out) const;
    void renderApp(keel::u64 appId, guikit::Context &ui);
    void closeApp(keel::u64 appId);
    void closeAll() noexcept;

private:
    struct Slot;
    keel::Arc<EngineSetupFn> setupFn_{};
    keel::u64 pidBase_ = 200u;
    keel::u64 nextAppId_ = 1u;
    keel::Array<keel::UniquePtr<Slot>> slots_;
};

} // namespace numkit::nk_ui
