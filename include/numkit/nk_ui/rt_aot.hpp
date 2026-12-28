#pragma once
// include/numkit/nk_ui/rt_aot.hpp
// Pure-keel UI runtime helpers for AOT-compiled .nk `use("ui")` programs.

#include <keel/array.h>
#include <keel/core.h>
#include <keel/hash.h>
#include <keel/hash_map.h>
#include <keel/ref.h>
#include <keel/string.h>
#include <numkit/nk_codegen/rt/types.hpp>
#include <numkit/nk_ui/ui_host.hpp>

namespace numkit::nk_ui::rt {

inline thread_local keel::HashMap<keel::u64, keel::u32> g_uiSiteCounters;

inline void resetUiSiteCounters() noexcept {
    g_uiSiteCounters.clear();
}

[[nodiscard]] inline keel::u64 nextUiSiteId(keel::u64 rawSite) {
    keel::u32 hit = 0u;
    if (keel::u32 *cnt = g_uiSiteCounters.get(rawSite)) {
        hit = *cnt;
        ++(*cnt);
    } else {
        g_uiSiteCounters.put(rawSite, 1u);
    }
    return keel::hash_combine(rawSite, keel::as<keel::u64>(hit));
}

[[nodiscard]] inline keel::StringRef toUiOptStr(keel::StringRef s) noexcept { return s; }
[[nodiscard]] inline keel::StringRef toUiOptStr(const keel::String &s) noexcept { return s.as_ref(); }

template <typename E>
    requires requires(E v) { numkit::nk_codegen::rt::EnumMeta<E>::toName(v); }
[[nodiscard]] inline keel::StringRef toUiOptStr(E v) noexcept {
    return numkit::nk_codegen::rt::EnumMeta<E>::toName(v);
}

[[nodiscard]] inline UiRect toUiRect(const UiRect &r) noexcept { return r; }

template <typename R>
    requires requires(const R &r) { r.x; r.y; r.w; r.h; }
[[nodiscard]] inline UiRect toUiRect(const R &r) noexcept {
    return {keel::as<keel::f64>(r.x), keel::as<keel::f64>(r.y),
            keel::as<keel::f64>(r.w), keel::as<keel::f64>(r.h)};
}

template <typename R>
    requires (!requires(const R &r) { r.w; } && requires(const R &r) { r.x; r.y; r.width; r.height; })
[[nodiscard]] inline UiRect toUiRect(const R &r) noexcept {
    return {keel::as<keel::f64>(r.x), keel::as<keel::f64>(r.y),
            keel::as<keel::f64>(r.width), keel::as<keel::f64>(r.height)};
}

[[nodiscard]] inline UiBorder toUiBorder(const UiBorder &b) noexcept { return b; }

template <typename B>
    requires requires(const B &b) { b.width; b.radius; }
[[nodiscard]] inline UiBorder toUiBorder(const B &b) noexcept {
    return {keel::as<keel::f64>(b.width), keel::as<keel::f64>(b.radius), true};
}

template <typename T>
inline bool uiSlider(UiHost &h, keel::u64 siteId, T &val,
                     keel::f64 mn, keel::f64 mx, keel::StringRef fmt) {
    keel::f64 cur = keel::as<keel::f64>(val);
    const bool ch = h.slider(siteId, cur, mn, mx, fmt);
    if (ch) val = keel::as<T>(cur);
    return ch;
}

template <typename T>
inline bool uiStepSlider(UiHost &h, keel::u64 siteId, T &val,
                         keel::f64 mn, keel::f64 mx, keel::f64 step, keel::StringRef fmt) {
    keel::f64 cur = keel::as<keel::f64>(val);
    const bool ch = h.stepSlider(siteId, cur, mn, mx, step, fmt);
    if (ch) val = keel::as<T>(cur);
    return ch;
}

inline bool uiSwitch(UiHost &h, keel::u64 siteId, bool &val, keel::StringRef lbl) {
    return h.toggleSwitch(siteId, val, lbl);
}

inline bool uiCheckbox(UiHost &h, keel::u64 siteId, bool &val, keel::StringRef lbl) {
    return h.checkbox(siteId, val, lbl);
}

inline bool uiInputField(UiHost &h, keel::u64 siteId,
                         keel::String &val, keel::StringRef ph) {
    return h.inputField(siteId, val, ph);
}

[[nodiscard]] inline keel::ArrayRef<keel::String> uiItemsSpan(
    const numkit::nk_codegen::rt::List<keel::String> &items) noexcept {
    return items.buf ? items.buf->items.as_ref() : keel::ArrayRef<keel::String>{};
}

[[nodiscard]] inline keel::ArrayRef<keel::String> uiItemsSpan(
    const numkit::nk_codegen::rt::Tensor<keel::String> &items) noexcept {
    return items.span();
}

template <typename Seq>
inline bool uiSelect(UiHost &h, keel::u64 siteId, keel::String &val,
                     const Seq &items, keel::StringRef ph) {
    const keel::ArrayRef<keel::String> span = uiItemsSpan(items);
    keel::i64 idx1 = 1;
    for (keel::usize k = 0u; k < span.size(); ++k) {
        if (span[k] == val) {
            idx1 = keel::as<keel::i64>(k + 1u);
            break;
        }
    }
    const bool ch = h.select(siteId, idx1, span, ph);
    if (ch && idx1 >= 1 && keel::as<keel::usize>(idx1) <= span.size())
        val = span[keel::as<keel::usize>(idx1 - 1)].clone();
    return ch;
}

template <typename T, typename Seq>
    requires (!keel::IsSame<T, keel::String>)
inline bool uiSelect(UiHost &h, keel::u64 siteId, T &val,
                     const Seq &items, keel::StringRef ph) {
    const keel::ArrayRef<keel::String> span = uiItemsSpan(items);
    keel::i64 idx1 = keel::as<keel::i64>(val);
    const bool ch = h.select(siteId, idx1, span, ph);
    if (ch) val = keel::as<T>(idx1);
    return ch;
}

template <typename R>
inline void uiStrokePolyline(UiCanvas &cv, const R &rc,
                             const numkit::nk_codegen::rt::Tensor<keel::f64> &samples,
                             keel::i64 gridDivs, keel::f64 minY, keel::f64 maxY,
                             keel::u32 rgba, keel::f64 lw) {
    cv.strokePolyline(toUiRect(rc), samples.span(), gridDivs, minY, maxY, rgba, lw);
}

template <typename R, typename T>
    requires (!keel::IsSame<T, keel::f64>)
inline void uiStrokePolyline(UiCanvas &cv, const R &rc,
                             const numkit::nk_codegen::rt::Tensor<T> &samples,
                             keel::i64 gridDivs, keel::f64 minY, keel::f64 maxY,
                             keel::u32 rgba, keel::f64 lw) {
    const keel::usize n = samples.numel();
    keel::Array<keel::f64> tmp;
    tmp.reserve(n);
    const T *raw = samples.raw();
    for (keel::usize i = 0u; i < n; ++i) tmp.push_back(keel::as<keel::f64>(raw[i]));
    cv.strokePolyline(toUiRect(rc), tmp.as_ref(), gridDivs, minY, maxY, rgba, lw);
}

template <typename R, typename T>
inline void uiStrokePolyline(UiCanvas &cv, const R &rc,
                             const numkit::nk_codegen::rt::List<T> &samples,
                             keel::i64 gridDivs, keel::f64 minY, keel::f64 maxY,
                             keel::u32 rgba, keel::f64 lw) {
    const keel::usize n = samples.len();
    keel::Array<keel::f64> tmp;
    tmp.reserve(n);
    for (keel::usize i = 0u; i < n; ++i) tmp.push_back(keel::as<keel::f64>(samples.buf->items[i]));
    cv.strokePolyline(toUiRect(rc), tmp.as_ref(), gridDivs, minY, maxY, rgba, lw);
}

} // namespace numkit::nk_ui::rt
