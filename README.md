# `numkit/nk_ui`

[![License: 0BSD](https://img.shields.io/badge/License-0BSD-blue.svg)](LICENSE)

Reusable GuiKit host implementing `numkit::nk_lang::UiHost` for `.nk` `use("ui")` applications, plus a cooperative multi-slot runner (`EmbeddedUiAppManager`) for embedding interactive `.nk` UI apps inside an existing `guikit::Context`.

## Targets

- `numkit_nk_ui` (`numkit::nk_ui`) — `GuiKitUiHost` (0-lag immediate settle pass, `IdScope`, `TabBar`, `Modal`, `ToastHost`, AA `VectorPath` canvas playback), `EmbeddedUiAppManager`, and `runWithNativeGuiKitUiHost(...)`.

## Build & Test

```bash
cmake -S . -B build -DNUMKIT_BUILD_TESTS=ON -DNUMKIT_NK_UI_WITH_NATIVE=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) — static analyzer for C, C++, C#, and Java code.
