#pragma once
// include/numkit/nk_ui/aot_host.hpp
// Registers the `ui` PureKeel AOT host descriptor backed by numkit_nk_ui.

#include <numkit/sys/aot_module.hpp>

namespace numkit {
class PluginContext;
} // namespace numkit

namespace numkit::nk_ui {

[[nodiscard]] const sys::AotModuleView &aotModuleView() noexcept;
void installAot(PluginContext &ctx);

} // namespace numkit::nk_ui
