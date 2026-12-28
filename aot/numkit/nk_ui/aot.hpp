#pragma once
// modules/nk_ui/aot/numkit/nk_ui/aot.hpp
// Pure-keel AOT entry runner for .nk `use("ui")` backed by numkit_nk_ui.

#include <keel/function_ref.h>
#include <numkit/nk_lang/ui_host.hpp>

namespace numkit::nk_ui {

void runWithNativeGuiKitUiHost(keel::FunctionRef<void(nk_lang::UiHost &)> fn);

namespace aot {

inline void runUiEntry(keel::FunctionRef<void(nk_lang::UiHost &)> fn) {
    runWithNativeGuiKitUiHost(fn);
}

} // namespace aot
} // namespace numkit::nk_ui
