#pragma once
// include/numkit/nk_ui/ui_host.hpp
// Pure-keel UI host contract for .nk `use("ui")` (owned solely by modules/nk_ui).

#include <keel/core.h>
#include <keel/function_ref.h>
#include <keel/ref.h>
#include <keel/string.h>

namespace numkit {
class Engine;
} // namespace numkit

namespace numkit::nk_ui {

struct UiRect
{
    keel::f64 x = 0.0;
    keel::f64 y = 0.0;
    keel::f64 w = 0.0;
    keel::f64 h = 0.0;
};

struct UiBorder
{
    keel::f64 width = 0.0;
    keel::f64 radius = 0.0;
    bool set = false;
};

struct UiBoxOpts
{
    keel::f64 gap = -1.0;
    keel::f64 padding = -1.0;
    keel::f64 width = -1.0;
    keel::f64 height = -1.0;
    keel::f64 maxHeight = -1.0;
    UiBorder border{};
};

struct UiRunOpts
{
    keel::String title;
    keel::i32 width = 960;
    keel::i32 height = 640;
    keel::i32 maxFrames = 0;
};

class UiCanvas
{
public:
    virtual ~UiCanvas() = default;
    virtual void fillRect(const UiRect &rect, keel::u32 rgba) = 0;
    virtual void fillRoundedRect(const UiRect &rect, keel::f64 radius, keel::u32 rgba) = 0;
    virtual void strokePolyline(const UiRect &rect, keel::ArrayRef<keel::f64> samples,
                                keel::i64 gridDivs, keel::f64 minY, keel::f64 maxY,
                                keel::u32 rgba, keel::f64 lineWidth) = 0;
    virtual void drawText(const UiRect &rect, keel::StringRef text, keel::u32 rgba,
                          keel::f64 fontSize, keel::StringRef align) = 0;
};

class UiHost
{
public:
    virtual ~UiHost() = default;

    virtual void run(const UiRunOpts &opts, keel::FunctionRef<void()> viewPass) = 0;
    virtual void wake() noexcept = 0;
    virtual void toast(keel::StringRef message, keel::StringRef variant) = 0;

    virtual void card(keel::u64 siteId, const UiBoxOpts &opts, keel::FunctionRef<void()> body) = 0;
    virtual void row(keel::u64 siteId, const UiBoxOpts &opts, keel::FunctionRef<void()> body) = 0;
    virtual void column(keel::u64 siteId, const UiBoxOpts &opts, keel::FunctionRef<void()> body) = 0;
    virtual void splitView(keel::u64 siteId, keel::f64 ratio, bool vertical, keel::FunctionRef<void()> body) = 0;
    virtual void tabBar(keel::u64 siteId, keel::FunctionRef<void()> body) = 0;
    virtual void tab(keel::u64 siteId, keel::StringRef title, keel::FunctionRef<void()> body) = 0;
    virtual void modal(keel::u64 siteId, keel::StringRef title,
                       keel::FunctionRef<void()> onClose, keel::FunctionRef<void()> body) = 0;
    virtual void scrollArea(keel::u64 siteId, const UiBoxOpts &opts, keel::FunctionRef<void()> body) = 0;

    virtual void heading(keel::u64 siteId, keel::StringRef text, keel::i64 level) = 0;
    virtual void label(keel::u64 siteId, keel::StringRef text) = 0;
    [[nodiscard]] virtual bool button(keel::u64 siteId, keel::StringRef label,
                                      keel::StringRef icon, keel::StringRef variant) = 0;
    [[nodiscard]] virtual bool slider(keel::u64 siteId, keel::f64 &ioVal,
                                      keel::f64 minVal, keel::f64 maxVal, keel::StringRef format) = 0;
    [[nodiscard]] virtual bool stepSlider(keel::u64 siteId, keel::f64 &ioVal,
                                          keel::f64 minVal, keel::f64 maxVal,
                                          keel::f64 step, keel::StringRef format) = 0;
    [[nodiscard]] virtual bool toggleSwitch(keel::u64 siteId, bool &ioVal, keel::StringRef label) = 0;
    [[nodiscard]] virtual bool checkbox(keel::u64 siteId, bool &ioVal, keel::StringRef label) = 0;
    [[nodiscard]] virtual bool inputField(keel::u64 siteId, keel::String &ioVal,
                                          keel::StringRef placeholder) = 0;
    [[nodiscard]] virtual bool select(keel::u64 siteId, keel::i64 &ioIndex1,
                                      keel::ArrayRef<keel::String> items,
                                      keel::StringRef placeholder) = 0;
    virtual void canvasWidget(keel::u64 siteId, keel::f64 width, keel::f64 height,
                              keel::FunctionRef<void(UiCanvas &, const UiRect &)> draw) = 0;
};

/// Install the pluggable `"ui"` native module and optional `UiHost` onto `engine` (idempotent).
void install(Engine &engine, UiHost *host = nullptr);

/// Attach or detach the active `UiHost` on `engine` (per-Engine, zero global singletons).
void setUiHost(Engine &engine, UiHost *host) noexcept;

/// Return the currently attached `UiHost` on `engine`, or `nullptr`.
[[nodiscard]] UiHost *getUiHost(const Engine &engine) noexcept;

} // namespace numkit::nk_ui
