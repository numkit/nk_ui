// src/ui_aot_codegen.cpp — IAotModuleCodegen implementation for pluggable `.nk` `use("ui")`.
#include "nk_ui_aot_paths.hpp"

#include <keel/format.h>
#include <numkit/nk_codegen/module_codegen.hpp>
#include <numkit/nk_lang/ast.hpp>
#include <numkit/nk_lang/resolver.hpp>
#include <numkit/nk_ui/aot_host.hpp>

namespace numkit::nk_ui {

namespace {

using nk_codegen::AotEmitApi;
using nk_lang::Block;
using nk_lang::Expr;
using nk_lang::ExprKind;
using nk_lang::SemType;
using nk_lang::SemTypeKind;
using nk_lang::TypeId;
using nk_lang::UnaryOp;

keel::String emitUiBoxOpts(AotEmitApi &api, const Expr *callExpr)
{
    const keel::String gap = api.callArgExpr(callExpr, keel::kInvalidIndex, "gap");
    const keel::String pad = api.callArgExpr(callExpr, keel::kInvalidIndex, "padding");
    const keel::String w   = api.callArgExpr(callExpr, keel::kInvalidIndex, "width");
    const keel::String h   = api.callArgExpr(callExpr, keel::kInvalidIndex, "height");
    const keel::String mh  = api.callArgExpr(callExpr, keel::kInvalidIndex, "maxHeight");
    const keel::String bd  = api.callArgExpr(callExpr, keel::kInvalidIndex, "border");
    return keel::format(
        "numkit::nk_ui::UiBoxOpts{{{}, {}, {}, {}, {}, {}}}",
        gap.empty() ? keel::StringRef("-1.0") : gap.as_ref(),
        pad.empty() ? keel::StringRef("-1.0") : pad.as_ref(),
        w.empty()   ? keel::StringRef("-1.0") : w.as_ref(),
        h.empty()   ? keel::StringRef("-1.0") : h.as_ref(),
        mh.empty()  ? keel::StringRef("-1.0") : mh.as_ref(),
        bd.empty()  ? keel::StringRef("numkit::nk_ui::UiBorder{}")
                    : keel::format("numkit::nk_ui::rt::toUiBorder({})", bd));
}

keel::String emitUiOptStrArg(AotEmitApi &api, const Expr *callExpr, keel::usize pos,
                             keel::StringRef named, keel::StringRef fallback)
{
    const Expr *n = api.callArgNode(callExpr, pos, named);
    if (!n) return keel::String::from(fallback);
    if (n->kind == ExprKind::ShortEnumLit)
        return keel::format("keel::StringRef(\"{}\")", n->strVal);
    return keel::format("numkit::nk_ui::rt::toUiOptStr({})", api.emitExpr(n));
}

class UiAotModuleCodegen final : public nk_codegen::IAotModuleCodegen
{
public:
    keel::StringRef moduleName() const noexcept override { return "ui"; }
    keel::StringRef runtimeHeader() const noexcept override { return "<numkit/nk_ui/rt_aot.hpp>"; }
    keel::StringRef contextParamCppType() const noexcept override { return "numkit::nk_ui::UiHost &"; }

    keel::String wakeBindStmtCpp(keel::StringRef ctxExpr) const override
    {
        return keel::format(
            "nk_rt::setActiveEventWake([](void *_p) noexcept {{ static_cast<numkit::nk_ui::UiHost *>(_p)->wake(); }}, &{});\n"
            "    nk_rt::DeferScope _nk_wake_reset; _nk_wake_reset.push([]() {{ nk_rt::setActiveEventWake(nullptr, nullptr); }});",
            ctxExpr);
    }

    bool requiresEmscriptenForWasm32() const noexcept override { return true; }

    keel::StringRef entryStructMethodForCall(keel::StringRef fnName) const noexcept override
    {
        return (fnName == "run") ? keel::StringRef("view") : keel::StringRef{};
    }

    void collectIncludeDirs(keel::Array<keel::String> &outDirs) const override
    {
        if (!keel::StringRef(NUMKIT_NK_UI_OWN_INCLUDE_DIR).empty())
            outDirs.push_back(keel::String::from(NUMKIT_NK_UI_OWN_INCLUDE_DIR));
    }

    keel::String mapOpaqueHandleCppType(keel::StringRef handleTag) const override
    {
        if (handleTag == "ui.Canvas") return keel::String::from("numkit::nk_ui::UiCanvas &");
        if (handleTag == "ui.Rect") return keel::String::from("numkit::nk_ui::UiRect");
        return {};
    }

    bool emitHandleFieldAccess(keel::StringRef handleTag, keel::StringRef recvCpp,
                               keel::StringRef fieldName, keel::String &outCpp) const override
    {
        if (handleTag == "ui.Rect") {
            if (fieldName == "width") { outCpp = keel::format("({}).w", recvCpp); return true; }
            if (fieldName == "height") { outCpp = keel::format("({}).h", recvCpp); return true; }
        }
        return false;
    }

    bool emitModuleCall(AotEmitApi &api, keel::StringRef member,
                        const Expr *callExpr, const Block *trailBlk,
                        keel::String &outExpr) const override
    {
        const keel::StringRef ui = api.moduleContextExpr();
        const keel::String site = keel::format("numkit::nk_ui::rt::nextUiSiteId({}ULL)", api.siteHash(member));

        if (member == "wake") { outExpr = keel::format("{}.wake()", ui); return true; }
        if (member == "toast") {
            outExpr = keel::format("{}.toast({}, {})", ui, api.callArgExpr(callExpr, 0u, "message"),
                                   emitUiOptStrArg(api, callExpr, 1u, "variant", "keel::StringRef(\"Info\")"));
            return true;
        }
        if (member == "Card" || member == "Row" || member == "Column" || member == "ScrollArea") {
            const keel::StringRef meth = (member == "Card") ? keel::StringRef("card")
                                       : (member == "Row") ? keel::StringRef("row")
                                       : (member == "Column") ? keel::StringRef("column")
                                                              : keel::StringRef("scrollArea");
            outExpr = keel::format("{}.{}({}, {}, {})", ui, meth, site,
                                   emitUiBoxOpts(api, callExpr), api.emitTrailingOrLastFnArg(callExpr, trailBlk));
            return true;
        }
        if (member == "SplitView") {
            const keel::String ratio = api.callArgExpr(callExpr, 0u, "ratio");
            const keel::String vert = api.callArgExpr(callExpr, 1u, "vertical");
            outExpr = keel::format("{}.splitView({}, keel::as<keel::f64>({}), {}, {})", ui, site,
                                   ratio.empty() ? keel::StringRef("0.5") : ratio.as_ref(),
                                   vert.empty() ? keel::StringRef("false") : vert.as_ref(),
                                   api.emitTrailingOrLastFnArg(callExpr, trailBlk));
            return true;
        }
        if (member == "TabBar") {
            outExpr = keel::format("{}.tabBar({}, {})", ui, site, api.emitTrailingOrLastFnArg(callExpr, trailBlk));
            return true;
        }
        if (member == "Tab") {
            const keel::String title = api.callArgExpr(callExpr, 0u, "title");
            outExpr = keel::format("{}.tab({}, {}, {})", ui, site,
                                   title.empty() ? keel::StringRef("keel::StringRef{}") : title.as_ref(),
                                   api.emitTrailingOrLastFnArg(callExpr, trailBlk));
            return true;
        }
        if (member == "Modal") {
            const keel::String title = api.callArgExpr(callExpr, 0u, "title");
            const Expr *oc = api.callArgNode(callExpr, keel::kInvalidIndex, "onClose");
            outExpr = keel::format("{}.modal({}, {}, {}, {})", ui, site,
                                   title.empty() ? keel::StringRef("keel::StringRef{}") : title.as_ref(),
                                   api.emitVoidCallback(oc), api.emitTrailingOrLastFnArg(callExpr, trailBlk));
            return true;
        }
        if (member == "Heading") {
            const keel::String lvl = api.callArgExpr(callExpr, 1u, "level");
            outExpr = keel::format("{}.heading({}, {}, keel::as<keel::i64>({}))", ui, site,
                                   api.callArgExpr(callExpr, 0u, "text"),
                                   lvl.empty() ? keel::StringRef("3") : lvl.as_ref());
            return true;
        }
        if (member == "Label") {
            outExpr = keel::format("{}.label({}, {})", ui, site, api.callArgExpr(callExpr, 0u, "text"));
            return true;
        }
        if (member == "Button") {
            outExpr = keel::format("{}.button({}, {}, {}, {})", ui, site,
                                   api.callArgExpr(callExpr, 0u, "label"),
                                   emitUiOptStrArg(api, callExpr, 1u, "icon", "keel::StringRef{}"),
                                   emitUiOptStrArg(api, callExpr, 2u, "variant", "keel::StringRef{}"));
            return true;
        }
        if (member == "Slider") {
            const keel::String fmt = api.callArgExpr(callExpr, 3u, "format");
            outExpr = keel::format(
                "numkit::nk_ui::rt::uiSlider({}, {}, {}, keel::as<keel::f64>({}), keel::as<keel::f64>({}), {})",
                ui, site, api.emitUnwrapBorrowArg(callExpr, 0u, "value"),
                api.callArgExpr(callExpr, 1u, "min"), api.callArgExpr(callExpr, 2u, "max"),
                fmt.empty() ? keel::StringRef("keel::StringRef{}") : fmt.as_ref());
            return true;
        }
        if (member == "StepSlider") {
            const keel::String step = api.callArgExpr(callExpr, 3u, "step");
            const keel::String fmt = api.callArgExpr(callExpr, 4u, "format");
            outExpr = keel::format(
                "numkit::nk_ui::rt::uiStepSlider({}, {}, {}, keel::as<keel::f64>({}), keel::as<keel::f64>({}), keel::as<keel::f64>({}), {})",
                ui, site, api.emitUnwrapBorrowArg(callExpr, 0u, "value"),
                api.callArgExpr(callExpr, 1u, "min"), api.callArgExpr(callExpr, 2u, "max"),
                step.empty() ? keel::StringRef("1.0") : step.as_ref(),
                fmt.empty() ? keel::StringRef("keel::StringRef{}") : fmt.as_ref());
            return true;
        }
        if (member == "Switch" || member == "Checkbox") {
            const keel::String lbl = api.callArgExpr(callExpr, 1u, "label");
            const keel::StringRef fn = (member == "Switch") ? keel::StringRef("uiSwitch") : keel::StringRef("uiCheckbox");
            outExpr = keel::format("numkit::nk_ui::rt::{}({}, {}, {}, {})", fn, ui, site,
                                   api.emitUnwrapBorrowArg(callExpr, 0u, "value"),
                                   lbl.empty() ? keel::StringRef("keel::StringRef{}") : lbl.as_ref());
            return true;
        }
        if (member == "InputField") {
            const keel::String ph = api.callArgExpr(callExpr, 1u, "placeholder");
            outExpr = keel::format("numkit::nk_ui::rt::uiInputField({}, {}, {}, {})", ui, site,
                                   api.emitUnwrapBorrowArg(callExpr, 0u, "value"),
                                   ph.empty() ? keel::StringRef("keel::StringRef{}") : ph.as_ref());
            return true;
        }
        if (member == "Select") {
            const keel::String ph = api.callArgExpr(callExpr, 2u, "placeholder");
            outExpr = keel::format("numkit::nk_ui::rt::uiSelect({}, {}, {}, {}, {})", ui, site,
                                   api.emitUnwrapBorrowArg(callExpr, 0u, "value"),
                                   api.callArgExpr(callExpr, 1u, "items"),
                                   ph.empty() ? keel::StringRef("keel::StringRef{}") : ph.as_ref());
            return true;
        }
        if (member == "CanvasWidget") {
            const Expr *hNode = api.callArgNode(callExpr, 0u, "height");
            const Expr *wNode = api.callArgNode(callExpr, 1u, "width");
            const keel::String h = (hNode && !api.isFnLikeExpr(hNode)) ? api.emitExpr(hNode) : keel::String{};
            const keel::String w = (wNode && !api.isFnLikeExpr(wNode)) ? api.emitExpr(wNode) : keel::String{};
            const Expr *drawFn = api.callArgNode(callExpr, 2u, "draw");
            if (!drawFn && callExpr && !callExpr->argRows.empty()) {
                for (const auto &a : callExpr->argRows[0].args) {
                    if (a.name.empty() && api.isFnLikeExpr(a.value.get())) { drawFn = a.value.get(); break; }
                }
            }
            keel::String drawLam = keel::String::from(
                "[&](numkit::nk_ui::UiCanvas &_cv, const numkit::nk_ui::UiRect &_rc) { keel::unused(_cv, _rc); }");
            if (drawFn && drawFn->kind == ExprKind::FnLit) {
                const TypeId fnTy = api.exprType(drawFn);
                const auto &types = api.program().types;
                const SemType *ft = (fnTy != nk_lang::kTypeInvalid && fnTy < types.typeCount()
                                     && types.get(fnTy).kind == SemTypeKind::Fn)
                    ? &types.get(fnTy) : nullptr;
                TypeId pTys[2] = {
                    (ft && ft->fnParams.size() >= 1u) ? ft->fnParams[0].type : nk_lang::kTypeAny,
                    (ft && ft->fnParams.size() >= 2u) ? ft->fnParams[1].type : nk_lang::kTypeAny,
                };
                keel::StringRef pNames[2] = {"_cv", "_rc"};
                const keel::String body = api.emitFnLitWithParams(
                    *drawFn, keel::ArrayRef<keel::StringRef>(pNames, 2u), keel::ArrayRef<TypeId>(pTys, 2u));
                drawLam = keel::format(
                    "[&](numkit::nk_ui::UiCanvas &_cv, const numkit::nk_ui::UiRect &_rc) {{\n{}}}", body);
            } else if (drawFn) {
                drawLam = keel::format(
                    "[&](numkit::nk_ui::UiCanvas &_cv, const numkit::nk_ui::UiRect &_rc) {{ ({})(_cv, _rc); }}",
                    api.emitExpr(drawFn));
            }
            outExpr = keel::format("{}.canvasWidget({}, keel::as<keel::f64>({}), keel::as<keel::f64>({}), {})",
                                   ui, site,
                                   w.empty() ? keel::StringRef("-1.0") : w.as_ref(),
                                   h.empty() ? keel::StringRef("180.0") : h.as_ref(),
                                   drawLam);
            return true;
        }
        if (member == "run") {
            const Expr *appArg = api.callArgNode(callExpr, 0u, "app");
            const keel::String title = api.callArgExpr(callExpr, 1u, "title");
            const keel::String width = api.callArgExpr(callExpr, 2u, "width");
            const keel::String height = api.callArgExpr(callExpr, 3u, "height");
            const keel::String maxF = api.callArgExpr(callExpr, 4u, "maxFrames");
            const Expr *inner = (appArg && appArg->kind == ExprKind::Unary && appArg->unaryOp == UnaryOp::Borrow)
                ? appArg->lhs.get() : appArg;
            keel::String viewPass = keel::String::from("numkit::nk_ui::rt::resetUiSiteCounters();");
            keel::String viewFn = inner ? api.findStructMethodCppName(api.exprType(inner), "view") : keel::String{};
            if (!viewFn.empty()) {
                keel::format_into(viewPass, " {}({}, {});", viewFn, ui, api.emitExpr(inner));
            } else if (inner && inner->kind == ExprKind::FnLit) {
                viewPass = keel::format("numkit::nk_ui::rt::resetUiSiteCounters(); ({})();",
                                        api.emitTrailingBlock(inner->body));
            } else if (inner) {
                keel::format_into(viewPass, " ({})();", api.emitExpr(inner));
            }
            outExpr = keel::format(
                "{}.run(numkit::nk_ui::UiRunOpts{{{}, keel::as<keel::i32>({}), keel::as<keel::i32>({}), keel::as<keel::i32>({})}}, [&]() {{ {} }})",
                ui,
                title.empty() ? keel::StringRef("keel::String::from(\"NumKit App\")") : title.as_ref(),
                width.empty() ? keel::StringRef("960") : width.as_ref(),
                height.empty() ? keel::StringRef("640") : height.as_ref(),
                maxF.empty() ? keel::StringRef("0") : maxF.as_ref(),
                viewPass);
            return true;
        }
        return false;
    }

    bool emitHandleMethodCall(AotEmitApi &api, keel::StringRef handleTag,
                              keel::StringRef recvCpp, keel::StringRef methodName,
                              const Expr *callExpr, keel::String &outExpr) const override
    {
        if (handleTag != "ui.Canvas") return false;
        if (methodName == "fillRect") {
            const keel::String col = api.callArgExpr(callExpr, 1u, "color");
            outExpr = keel::format("{}.fillRect(numkit::nk_ui::rt::toUiRect({}), keel::as<keel::u32>({}))",
                                   recvCpp, api.callArgExpr(callExpr, 0u),
                                   col.empty() ? keel::StringRef("0xFFFFFFFFu") : col.as_ref());
            return true;
        }
        if (methodName == "fillRoundedRect") {
            const keel::String rad = api.callArgExpr(callExpr, 1u, "radius");
            const keel::String col = api.callArgExpr(callExpr, 2u, "color");
            outExpr = keel::format("{}.fillRoundedRect(numkit::nk_ui::rt::toUiRect({}), keel::as<keel::f64>({}), keel::as<keel::u32>({}))",
                                   recvCpp, api.callArgExpr(callExpr, 0u),
                                   rad.empty() ? keel::StringRef("4.0") : rad.as_ref(),
                                   col.empty() ? keel::StringRef("0x111827FFu") : col.as_ref());
            return true;
        }
        if (methodName == "strokePolyline") {
            const keel::String gd = api.callArgExpr(callExpr, 2u, "gridDivs");
            const keel::String minY = api.callArgExpr(callExpr, 3u, "minY");
            const keel::String maxY = api.callArgExpr(callExpr, 4u, "maxY");
            const keel::String col = api.callArgExpr(callExpr, 5u, "color");
            const keel::String lw = api.callArgExpr(callExpr, 6u, "lineWidth");
            outExpr = keel::format(
                "numkit::nk_ui::rt::uiStrokePolyline({}, {}, {}, keel::as<keel::i64>({}), keel::as<keel::f64>({}), keel::as<keel::f64>({}), keel::as<keel::u32>({}), keel::as<keel::f64>({}))",
                recvCpp, api.callArgExpr(callExpr, 0u), api.callArgExpr(callExpr, 1u),
                gd.empty() ? keel::StringRef("0") : gd.as_ref(),
                minY.empty() ? keel::StringRef("-1.0") : minY.as_ref(),
                maxY.empty() ? keel::StringRef("1.0") : maxY.as_ref(),
                col.empty() ? keel::StringRef("0x38BDF8FFu") : col.as_ref(),
                lw.empty() ? keel::StringRef("1.5") : lw.as_ref());
            return true;
        }
        if (methodName == "drawText") {
            const keel::String col = api.callArgExpr(callExpr, 2u, "color");
            const keel::String fs = api.callArgExpr(callExpr, 3u, "fontSize");
            outExpr = keel::format(
                "{}.drawText(numkit::nk_ui::rt::toUiRect({}), {}, keel::as<keel::u32>({}), keel::as<keel::f64>({}), {})",
                recvCpp, api.callArgExpr(callExpr, 0u), api.callArgExpr(callExpr, 1u),
                col.empty() ? keel::StringRef("0xE5E7EBFFu") : col.as_ref(),
                fs.empty() ? keel::StringRef("13.0") : fs.as_ref(),
                emitUiOptStrArg(api, callExpr, 4u, "align", "keel::StringRef(\"left\")"));
            return true;
        }
        return false;
    }
};

} // namespace

const nk_codegen::IAotModuleCodegen &uiAotModuleCodegen() noexcept
{
    static const UiAotModuleCodegen kCodegen;
    return kCodegen;
}

} // namespace numkit::nk_ui
