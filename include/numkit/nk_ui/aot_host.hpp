#pragma once
// include/numkit/nk_ui/aot_host.hpp
// Registers the pluggable `ui` AOT codegen extension & optional GuiKit host descriptor.

#include <numkit/sys/aot_module.hpp>

namespace numkit {
class Engine;
class PluginContext;
} // namespace numkit

namespace numkit::nk_codegen {
class IAotModuleCodegen;
} // namespace numkit::nk_codegen

namespace numkit::nk_ui {

[[nodiscard]] const nk_codegen::IAotModuleCodegen &uiAotModuleCodegen() noexcept;
[[nodiscard]] const sys::AotModuleView &aotModuleView() noexcept;

/// Install `"ui"` NativeModuleDef + IAotModuleCodegen (+ GuiKit AotModuleView when linked) onto `engine`.
void installAot(Engine &engine);
void installAot(PluginContext &ctx);

} // namespace numkit::nk_ui
