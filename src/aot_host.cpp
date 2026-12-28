// modules/nk_ui/src/aot_host.cpp
#include "nk_ui_aot_paths.hpp"

#include <keel/ref.h>
#include <numkit/nk_ui/aot_host.hpp>
#include <numkit/sys/plugin.hpp>

namespace numkit::nk_ui {

namespace {

constexpr keel::StringRef kNkUiAotIncludes[] = {"<numkit/nk_ui/aot.hpp>"};
constexpr keel::StringRef kNkUiAotIncDirs[] = {
    NUMKIT_NK_UI_AOT_INCLUDE_DIR,
    NUMKIT_NK_UI_NK_LANG_INCLUDE_DIR,
};
constexpr keel::StringRef kNkUiAotLinkLibs[] = {
    "numkit_nk_ui", "guikit_native", "guikit_gl", "guikit_text", "guikit_core",
    "keel_font", "keel_imagefile", "keel_compress", "keel_json",
};
constexpr sys::AotFnView kNkUiAotFns[] = {
    {"__run_entry", 1, 1, sys::AotTypeTag::Void, "numkit::nk_ui::aot::runUiEntry", 0u, ExportScope::NamespaceOnly},
};
constexpr sys::AotModuleView kNkUiAotModule{
    "ui",
    keel::ArrayRef<keel::StringRef>(kNkUiAotIncludes),
    keel::ArrayRef<keel::StringRef>(kNkUiAotIncDirs),
    keel::ArrayRef<keel::StringRef>(kNkUiAotLinkLibs),
    {},
    keel::ArrayRef<sys::AotFnView>(kNkUiAotFns),
};

} // namespace

const sys::AotModuleView &aotModuleView() noexcept {
    return kNkUiAotModule;
}

void installAot(PluginContext &ctx) {
    ctx.registerAotModule(kNkUiAotModule);
}

} // namespace numkit::nk_ui
