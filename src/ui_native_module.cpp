// src/ui_native_module.cpp
// Sole owner of the pluggable `.nk` `use("ui")` library (VM runtime via public nk_lang SPI).
#include <numkit/nk_ui/ui_host.hpp>

#include <keel/format.h>
#include <numkit/engine/engine.hpp>
#include <numkit/engine/engine_attachment.hpp>
#include <numkit/nk_lang/lang.hpp>
#include <numkit/nk_lang/native_module.hpp>
#include <numkit/nk_lang/sema_types.hpp>
#include <numkit/value/error.hpp>

namespace numkit::nk_ui {

namespace {

constexpr keel::StringRef kUiAttachmentKey = "nk_ui";

struct UiEngineAttachment final : EngineAttachment
{
    UiHost *host = nullptr;
    bool moduleInstalled = false;
};

void onEngineWake(void *ctx) noexcept
{
    auto *att = static_cast<UiEngineAttachment *>(ctx);
    if (att && att->host) att->host->wake();
}

UiEngineAttachment *findAttachment(const Engine &engine) noexcept
{
    return const_cast<UiEngineAttachment *>(
        static_cast<const UiEngineAttachment *>(engine.findAttachment(kUiAttachmentKey)));
}

UiEngineAttachment &ensureAttachment(Engine &engine)
{
    if (auto *ex = findAttachment(engine)) return *ex;
    return static_cast<UiEngineAttachment &>(
        engine.setAttachment(kUiAttachmentKey, keel::make_unique<UiEngineAttachment>()));
}

UiHost &requireHost(Engine &engine)
{
    if (auto *att = findAttachment(engine); att && att->host) return *att->host;
    throw Error("UI host is not available on this Engine", 0, 0, "", "", "nk:ui_unavailable");
}

struct CanvasHandle final : nk_lang::NativeHandleObject
{
    UiCanvas *canvas = nullptr;
    keel::StringRef typeTag() const noexcept override { return "ui.Canvas"; }
};

Value makeUiRectValue(const UiRect &r)
{
    nk_lang::NativeFieldValue fields[6]{
        {"x", Value::scalar(r.x)},
        {"y", Value::scalar(r.y)},
        {"w", Value::scalar(r.w)},
        {"h", Value::scalar(r.h)},
        {"width", Value::scalar(r.w)},
        {"height", Value::scalar(r.h)},
    };
    return nk_lang::makeNativeStruct("ui.Rect", keel::ArrayRef<nk_lang::NativeFieldValue>(fields, 6u));
}

UiRect extractRect(const nk_lang::NativeCallContext &ctx, const Value &v)
{
    UiRect r{};
    Value fv;
    if (ctx.tryReadStructField(v, "x", fv)) r.x = ctx.readF64Value(fv);
    if (ctx.tryReadStructField(v, "y", fv)) r.y = ctx.readF64Value(fv);
    if (ctx.tryReadStructField(v, "w", fv)) r.w = ctx.readF64Value(fv);
    else if (ctx.tryReadStructField(v, "width", fv)) r.w = ctx.readF64Value(fv);
    if (ctx.tryReadStructField(v, "h", fv)) r.h = ctx.readF64Value(fv);
    else if (ctx.tryReadStructField(v, "height", fv)) r.h = ctx.readF64Value(fv);
    return r;
}

UiBoxOpts parseBoxOpts(const nk_lang::NativeCallContext &ctx, keel::usize maxIdx)
{
    UiBoxOpts opts{};
    const auto args = ctx.args();
    const auto names = ctx.argNames();
    const keel::usize n = keel::min(args.size(), maxIdx);
    for (keel::usize i = 0u; i < n; ++i) {
        const keel::StringRef nm = (i < names.size()) ? names[i].as_ref() : keel::StringRef{};
        if (nm == "gap") opts.gap = ctx.readF64Value(args[i]);
        else if (nm == "padding") opts.padding = ctx.readF64Value(args[i]);
        else if (nm == "width") opts.width = ctx.readF64Value(args[i]);
        else if (nm == "height") opts.height = ctx.readF64Value(args[i]);
        else if (nm == "maxHeight") opts.maxHeight = ctx.readF64Value(args[i]);
        else if (nm == "border") {
            Value fv;
            opts.border.set = true;
            if (ctx.tryReadStructField(args[i], "width", fv)) opts.border.width = ctx.readF64Value(fv);
            if (ctx.tryReadStructField(args[i], "radius", fv)) opts.border.radius = ctx.readF64Value(fv);
        }
    }
    return opts;
}

Value castScalarLike(const Value &orig, keel::f64 nv)
{
    switch (orig.type()) {
    case ValueType::SINGLE: return Value::singleScalar(keel::as<keel::f32>(nv));
    case ValueType::INT8:   return Value::intScalar(keel::as<keel::i8>(nv));
    case ValueType::INT16:  return Value::intScalar(keel::as<keel::i16>(nv));
    case ValueType::INT32:  return Value::intScalar(keel::as<keel::i32>(nv));
    case ValueType::INT64:  return Value::intScalar(keel::as<keel::i64>(nv));
    case ValueType::UINT8:  return Value::intScalar(keel::as<keel::u8>(nv));
    case ValueType::UINT16: return Value::intScalar(keel::as<keel::u16>(nv));
    case ValueType::UINT32: return Value::intScalar(keel::as<keel::u32>(nv));
    case ValueType::UINT64: return Value::intScalar(keel::as<keel::u64>(nv));
    default:                return Value::scalar(nv);
    }
}

keel::String validateUiRunArgs(const nk_lang::TypePool &types, keel::ArrayRef<nk_lang::TypeId> bound)
{
    if (bound.empty() || bound[0] == nk_lang::kTypeInvalid) return {};
    const auto &a0 = types.get(bound[0]);
    if (a0.kind == nk_lang::SemTypeKind::Any || a0.kind == nk_lang::SemTypeKind::Invalid
        || a0.kind == nk_lang::SemTypeKind::Fn) {
        return {};
    }
    if (a0.kind == nk_lang::SemTypeKind::Ref) {
        const auto &inner = types.get(a0.elemType);
        if (inner.kind == nk_lang::SemTypeKind::Fn || inner.kind == nk_lang::SemTypeKind::Any)
            return {};
        if (inner.kind == nk_lang::SemTypeKind::Struct) {
            const auto &si = types.structInfo(inner.defIdx);
            for (const auto &m : si.methods) {
                if (m.name == "view") return {};
            }
        }
    }
    return keel::String::from("ui.run expects '&app' where struct defines 'view(self: ref)' or a callable");
}

nk_lang::NativeFnParam makeParam(keel::StringRef name, keel::StringRef ty,
                                 bool optional = false, bool allowShortEnum = false)
{
    return nk_lang::NativeFnParam{keel::String::from(name), keel::String::from(ty), optional, allowShortEnum};
}

nk_lang::NativeOpaqueTypeDef buildCanvasTypeDef()
{
    nk_lang::NativeOpaqueTypeDef cv;
    cv.name = keel::String::from("Canvas");
    {
        nk_lang::NativeFnDef m;
        m.name = keel::String::from("fillRect");
        m.params.push_back(makeParam("rect", "any"));
        m.params.push_back(makeParam("color", "u64", true));
        m.returnTypeText = keel::String::from("void");
        m.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            auto *ch = static_cast<CanvasHandle *>(nk_lang::tryNativeHandle(ctx.selfValue(), "ui.Canvas"));
            if (!ch || !ch->canvas)
                throw Error("ui.Canvas handle expired outside its draw callback scope", 0, 0, "", "", "nk:expired_ui_canvas");
            const auto args = ctx.args();
            const UiRect r = extractRect(ctx, args[0]);
            const Value *c = ctx.posOrNamedArg(1u, "color");
            ch->canvas->fillRect(r, c ? keel::as<keel::u32>(ctx.readU64Value(*c)) : 0xFFFFFFFFu);
            return Value::none();
        };
        cv.methods.push_back(keel::move(m));
    }
    {
        nk_lang::NativeFnDef m;
        m.name = keel::String::from("fillRoundedRect");
        m.params.push_back(makeParam("rect", "any"));
        m.params.push_back(makeParam("radius", "f64", true));
        m.params.push_back(makeParam("color", "u64", true));
        m.returnTypeText = keel::String::from("void");
        m.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            auto *ch = static_cast<CanvasHandle *>(nk_lang::tryNativeHandle(ctx.selfValue(), "ui.Canvas"));
            if (!ch || !ch->canvas)
                throw Error("ui.Canvas handle expired outside its draw callback scope", 0, 0, "", "", "nk:expired_ui_canvas");
            const UiRect r = extractRect(ctx, ctx.args()[0]);
            const Value *rad = ctx.posOrNamedArg(1u, "radius");
            const Value *col = ctx.posOrNamedArg(2u, "color");
            ch->canvas->fillRoundedRect(r, rad ? ctx.readF64Value(*rad) : 4.0,
                                        col ? keel::as<keel::u32>(ctx.readU64Value(*col)) : 0x111827FFu);
            return Value::none();
        };
        cv.methods.push_back(keel::move(m));
    }
    {
        nk_lang::NativeFnDef m;
        m.name = keel::String::from("strokePolyline");
        m.params.push_back(makeParam("rect", "any"));
        m.params.push_back(makeParam("data", "any"));
        m.params.push_back(makeParam("gridDivs", "i64", true));
        m.params.push_back(makeParam("minY", "f64", true));
        m.params.push_back(makeParam("maxY", "f64", true));
        m.params.push_back(makeParam("color", "u64", true));
        m.params.push_back(makeParam("lineWidth", "f64", true));
        m.returnTypeText = keel::String::from("void");
        m.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            auto *ch = static_cast<CanvasHandle *>(nk_lang::tryNativeHandle(ctx.selfValue(), "ui.Canvas"));
            if (!ch || !ch->canvas)
                throw Error("ui.Canvas handle expired outside its draw callback scope", 0, 0, "", "", "nk:expired_ui_canvas");
            const UiRect r = extractRect(ctx, ctx.args()[0]);
            const Value &data = ctx.args()[1];
            const Value *gd = ctx.posOrNamedArg(2u, "gridDivs");
            const Value *mn = ctx.posOrNamedArg(3u, "minY");
            const Value *mx = ctx.posOrNamedArg(4u, "maxY");
            const Value *cl = ctx.posOrNamedArg(5u, "color");
            const Value *lw = ctx.posOrNamedArg(6u, "lineWidth");
            const keel::i64 gdv = gd ? ctx.readI64Value(*gd) : 0;
            const keel::f64 minY = mn ? ctx.readF64Value(*mn) : -1.0;
            const keel::f64 maxY = mx ? ctx.readF64Value(*mx) : 1.0;
            const keel::u32 rgba = cl ? keel::as<keel::u32>(ctx.readU64Value(*cl)) : 0x38BDF8FFu;
            const keel::f64 lineW = lw ? ctx.readF64Value(*lw) : 1.5;
            if (data.type() == ValueType::DOUBLE && !data.isObject() && data.rawData() != nullptr) {
                ch->canvas->strokePolyline(r, keel::ArrayRef<keel::f64>(data.data<keel::f64>(), data.numel()),
                                           gdv, minY, maxY, rgba, lineW);
            } else {
                const keel::usize n = ctx.sequenceLength(data);
                keel::Array<keel::f64> tmp;
                tmp.reserve(n);
                for (keel::usize k = 0u; k < n; ++k) tmp.push_back(ctx.readF64Value(ctx.getElement(data, k)));
                ch->canvas->strokePolyline(r, tmp.as_ref(), gdv, minY, maxY, rgba, lineW);
            }
            return Value::none();
        };
        cv.methods.push_back(keel::move(m));
    }
    {
        nk_lang::NativeFnDef m;
        m.name = keel::String::from("drawText");
        m.params.push_back(makeParam("rect", "any"));
        m.params.push_back(makeParam("text", "str"));
        m.params.push_back(makeParam("color", "u64", true));
        m.params.push_back(makeParam("fontSize", "f64", true));
        m.params.push_back(makeParam("align", "any", true, true));
        m.returnTypeText = keel::String::from("void");
        m.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            auto *ch = static_cast<CanvasHandle *>(nk_lang::tryNativeHandle(ctx.selfValue(), "ui.Canvas"));
            if (!ch || !ch->canvas)
                throw Error("ui.Canvas handle expired outside its draw callback scope", 0, 0, "", "", "nk:expired_ui_canvas");
            const UiRect r = extractRect(ctx, ctx.args()[0]);
            const keel::String txt = ctx.args()[1].toString();
            const Value *cl = ctx.posOrNamedArg(2u, "color");
            const Value *fs = ctx.posOrNamedArg(3u, "fontSize");
            const Value *al = ctx.posOrNamedArg(4u, "align");
            const keel::String align = al ? ctx.extractOptName(*al) : keel::String::from("left");
            ch->canvas->drawText(r, txt.as_ref(),
                                 cl ? keel::as<keel::u32>(ctx.readU64Value(*cl)) : 0xE5E7EBFFu,
                                 fs ? ctx.readF64Value(*fs) : 13.0, align.as_ref());
            return Value::none();
        };
        cv.methods.push_back(keel::move(m));
    }
    return cv;
}

nk_lang::NativeOpaqueTypeDef buildRectTypeDef()
{
    nk_lang::NativeOpaqueTypeDef rc;
    rc.name = keel::String::from("Rect");
    static constexpr keel::StringRef kFields[] = {"x", "y", "w", "h", "width", "height"};
    for (keel::StringRef nm : kFields)
        rc.fields.push_back({keel::String::from(nm), keel::String::from("f64")});
    return rc;
}

nk_lang::NativeModuleDef buildUiModuleDef()
{
    nk_lang::NativeModuleBuilder b("ui");
    b.opaqueType(buildCanvasTypeDef());
    b.opaqueType(buildRectTypeDef());

    auto addBox = [&](keel::StringRef name, bool hasBorder) {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from(name);
        f.params.push_back(makeParam("gap", "f64", true));
        f.params.push_back(makeParam("padding", "f64", true));
        if (hasBorder) f.params.push_back(makeParam("border", "any", true));
        if (name == "ScrollArea") {
            f.params.push_back(makeParam("height", "f64", true));
            f.params.push_back(makeParam("maxHeight", "f64", true));
        }
        f.returnTypeText = keel::String::from("void");
        f.acceptsTrailingBlock = true;
        f.acceptsOpenNamedOpts = true;
        f.contextCallback = [name = keel::String::from(name)](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *tb = ctx.trailingBlock();
            const keel::usize maxOpt = tb ? (ctx.argCount() - 1u) : ctx.argCount();
            const UiBoxOpts bo = parseBoxOpts(ctx, maxOpt);
            auto body = [&]() { if (tb) keel::discard(ctx.invokeClosure(*tb)); };
            if (name == "Card") host.card(ctx.callSiteId(), bo, body);
            else if (name == "Row") host.row(ctx.callSiteId(), bo, body);
            else if (name == "Column") host.column(ctx.callSiteId(), bo, body);
            else host.scrollArea(ctx.callSiteId(), bo, body);
            return Value::none();
        };
        b.fnDef(keel::move(f));
    };
    addBox("Card", true);
    addBox("Row", false);
    addBox("Column", false);
    addBox("ScrollArea", false);

    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("SplitView");
        f.params.push_back(makeParam("ratio", "f64", true));
        f.params.push_back(makeParam("vertical", "bool", true));
        f.returnTypeText = keel::String::from("void");
        f.acceptsTrailingBlock = true;
        f.acceptsOpenNamedOpts = true;
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *tb = ctx.trailingBlock();
            const Value *rV = ctx.findNamedArg("ratio");
            const Value *vV = ctx.findNamedArg("vertical");
            host.splitView(ctx.callSiteId(), rV ? ctx.readF64Value(*rV) : 0.5,
                           vV ? vV->toBool() : false,
                           [&]() { if (tb) keel::discard(ctx.invokeClosure(*tb)); });
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("TabBar");
        f.returnTypeText = keel::String::from("void");
        f.acceptsTrailingBlock = true;
        f.acceptsOpenNamedOpts = true;
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *tb = ctx.trailingBlock();
            host.tabBar(ctx.callSiteId(), [&]() { if (tb) keel::discard(ctx.invokeClosure(*tb)); });
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("Tab");
        f.params.push_back(makeParam("title", "str"));
        f.returnTypeText = keel::String::from("void");
        f.acceptsTrailingBlock = true;
        f.acceptsOpenNamedOpts = true;
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *tb = ctx.trailingBlock();
            const Value *tV = ctx.posOrNamedArg(0u, "title");
            const keel::String title = tV ? tV->toString() : keel::String{};
            host.tab(ctx.callSiteId(), title.as_ref(),
                     [&]() { if (tb) keel::discard(ctx.invokeClosure(*tb)); });
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("Modal");
        f.params.push_back(makeParam("title", "str", true));
        f.params.push_back(makeParam("onClose", "any", true));
        f.returnTypeText = keel::String::from("void");
        f.acceptsTrailingBlock = true;
        f.acceptsOpenNamedOpts = true;
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *tb = ctx.trailingBlock();
            const Value *tV = ctx.posOrNamedArg(0u, "title");
            const Value *oc = ctx.findNamedArg("onClose");
            const keel::String title = tV ? tV->toString() : keel::String{};
            host.modal(ctx.callSiteId(), title.as_ref(),
                       [&]() { if (oc) keel::discard(ctx.invokeClosure(*oc)); },
                       [&]() { if (tb) keel::discard(ctx.invokeClosure(*tb)); });
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("Heading");
        f.params.push_back(makeParam("text", "str"));
        f.params.push_back(makeParam("level", "i64", true));
        f.returnTypeText = keel::String::from("void");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *lv = ctx.findNamedArg("level");
            host.heading(ctx.callSiteId(), ctx.args()[0].toString().as_ref(), lv ? ctx.readI64Value(*lv) : 3);
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("Label");
        f.params.push_back(makeParam("text", "str"));
        f.returnTypeText = keel::String::from("void");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            requireHost(ctx.engine()).label(ctx.callSiteId(), ctx.args()[0].toString().as_ref());
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("Button");
        f.params.push_back(makeParam("label", "str"));
        f.params.push_back(makeParam("icon", "any", true, true));
        f.params.push_back(makeParam("variant", "any", true, true));
        f.returnTypeText = keel::String::from("bool");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *ic = ctx.posOrNamedArg(1u, "icon");
            const Value *vr = ctx.posOrNamedArg(2u, "variant");
            const keel::String lbl = ctx.args()[0].toString();
            const keel::String icon = ic ? ctx.extractOptName(*ic) : keel::String{};
            const keel::String var = vr ? ctx.extractOptName(*vr) : keel::String{};
            return Value::logicalScalar(host.button(ctx.callSiteId(), lbl.as_ref(), icon.as_ref(), var.as_ref()));
        };
        b.fnDef(keel::move(f));
    }
    auto addSlider = [&](keel::StringRef name, bool hasStep) {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from(name);
        f.params.push_back(makeParam("value", "ref<any>"));
        f.params.push_back(makeParam("min", "f64"));
        f.params.push_back(makeParam("max", "f64"));
        if (hasStep) f.params.push_back(makeParam("step", "f64", true));
        f.params.push_back(makeParam("format", "str", true));
        f.returnTypeText = keel::String::from("bool");
        f.contextCallback = [hasStep](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value refVal = ctx.args()[0];
            const Value orig = ctx.readBorrow(refVal);
            keel::f64 cur = ctx.readF64Value(orig);
            const keel::f64 mn = ctx.readF64Value(ctx.args()[1]);
            const keel::f64 mx = ctx.readF64Value(ctx.args()[2]);
            const Value *stepV = hasStep ? ctx.posOrNamedArg(3u, "step") : nullptr;
            const Value *fmtV = ctx.findNamedArg("format");
            if (!fmtV && !hasStep && ctx.argCount() >= 4u) fmtV = &ctx.args()[3];
            const keel::String fmt = fmtV ? fmtV->toString() : keel::String{};
            const bool ch = hasStep
                ? host.stepSlider(ctx.callSiteId(), cur, mn, mx, stepV ? ctx.readF64Value(*stepV) : 1.0, fmt.as_ref())
                : host.slider(ctx.callSiteId(), cur, mn, mx, fmt.as_ref());
            if (ch) ctx.writeBorrow(refVal, castScalarLike(orig, cur));
            return Value::logicalScalar(ch);
        };
        b.fnDef(keel::move(f));
    };
    addSlider("Slider", false);
    addSlider("StepSlider", true);

    auto addBoolCtrl = [&](keel::StringRef name, bool isSwitch) {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from(name);
        f.params.push_back(makeParam("value", "ref<any>"));
        f.params.push_back(makeParam("label", "str", true));
        f.returnTypeText = keel::String::from("bool");
        f.contextCallback = [isSwitch](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value refVal = ctx.args()[0];
            bool cur = ctx.readBorrow(refVal).toBool();
            const Value *lv = ctx.posOrNamedArg(1u, "label");
            const keel::String lbl = lv ? lv->toString() : keel::String{};
            const bool ch = isSwitch
                ? host.toggleSwitch(ctx.callSiteId(), cur, lbl.as_ref())
                : host.checkbox(ctx.callSiteId(), cur, lbl.as_ref());
            if (ch) ctx.writeBorrow(refVal, Value::logicalScalar(cur));
            return Value::logicalScalar(ch);
        };
        b.fnDef(keel::move(f));
    };
    addBoolCtrl("Switch", true);
    addBoolCtrl("Checkbox", false);

    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("InputField");
        f.params.push_back(makeParam("value", "ref<any>"));
        f.params.push_back(makeParam("placeholder", "str", true));
        f.returnTypeText = keel::String::from("bool");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value refVal = ctx.args()[0];
            keel::String cur = ctx.readBorrow(refVal).toString();
            const Value *pv = ctx.posOrNamedArg(1u, "placeholder");
            const keel::String ph = pv ? pv->toString() : keel::String{};
            const bool ch = host.inputField(ctx.callSiteId(), cur, ph.as_ref());
            if (ch) ctx.writeBorrow(refVal, ctx.makeStringValue(cur.as_ref()));
            return Value::logicalScalar(ch);
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("Select");
        f.params.push_back(makeParam("value", "ref<any>"));
        f.params.push_back(makeParam("items", "any"));
        f.params.push_back(makeParam("placeholder", "str", true));
        f.returnTypeText = keel::String::from("bool");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value refVal = ctx.args()[0];
            const Value orig = ctx.readBorrow(refVal);
            const Value &seq = ctx.args()[1];
            keel::Array<keel::String> items;
            const keel::usize n = ctx.sequenceLength(seq);
            for (keel::usize k = 0u; k < n; ++k) items.push_back(ctx.getElement(seq, k).toString());
            const Value *pv = ctx.posOrNamedArg(2u, "placeholder");
            const keel::String ph = pv ? pv->toString() : keel::String{};
            keel::i64 idx1 = 1;
            if (orig.isText() && !orig.isRankedMatrix()) {
                const keel::String os = orig.toString();
                for (keel::usize k = 0u; k < items.size(); ++k) {
                    if (items[k] == os) idx1 = keel::as<keel::i64>(k + 1u);
                }
            } else {
                idx1 = ctx.readI64Value(orig);
            }
            const bool ch = host.select(ctx.callSiteId(), idx1, items.as_ref(), ph.as_ref());
            if (ch) {
                if (orig.isText() && !orig.isRankedMatrix() && idx1 >= 1 && keel::as<keel::usize>(idx1) <= items.size())
                    ctx.writeBorrow(refVal, ctx.makeStringValue(items[keel::as<keel::usize>(idx1 - 1)].as_ref()));
                else
                    ctx.writeBorrow(refVal, castScalarLike(orig, keel::as<keel::f64>(idx1)));
            }
            return Value::logicalScalar(ch);
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("CanvasWidget");
        f.params.push_back(makeParam("height", "f64", true));
        f.params.push_back(makeParam("width", "f64", true));
        f.params.push_back(makeParam("draw", "fn(ui.Canvas, ui.Rect) void", true));
        f.returnTypeText = keel::String::from("void");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const Value *wV = ctx.findNamedArg("width");
            const Value *hV = ctx.findNamedArg("height");
            const Value *drawV = ctx.findNamedArg("draw");
            if (!drawV) {
                for (const auto &a : ctx.args()) {
                    if (ctx.isCallableValue(a)) { drawV = &a; break; }
                }
            }
            const keel::f64 w = wV ? ctx.readF64Value(*wV) : -1.0;
            const keel::f64 h = hV ? ctx.readF64Value(*hV) : 180.0;
            host.canvasWidget(ctx.callSiteId(), w, h, [&](UiCanvas &canvas, const UiRect &rect) {
                if (!drawV) return;
                auto handle = keel::make_arc<CanvasHandle>();
                handle->canvas = &canvas;
                struct PoisonGuard {
                    keel::Arc<CanvasHandle> h;
                    ~PoisonGuard() noexcept { if (h) h->canvas = nullptr; }
                } guard{handle};
                Value cbArgs[2] = {nk_lang::makeNativeHandle("ui.Canvas", handle), makeUiRectValue(rect)};
                keel::discard(ctx.invokeClosure(*drawV, keel::ArrayRef<Value>(cbArgs, 2u)));
            });
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("run");
        f.params.push_back(makeParam("app", "any"));
        f.params.push_back(makeParam("title", "str", true));
        f.params.push_back(makeParam("width", "i64", true));
        f.params.push_back(makeParam("height", "i64", true));
        f.params.push_back(makeParam("maxFrames", "i64", true));
        f.returnTypeText = keel::String::from("void");
        f.argCheck = &validateUiRunArgs;
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            UiRunOpts ro;
            ro.title = keel::String::from("NumKit App");
            if (const Value *tv = ctx.findNamedArg("title")) ro.title = tv->toString();
            if (const Value *wv = ctx.findNamedArg("width")) ro.width = keel::as<keel::i32>(ctx.readI64Value(*wv));
            if (const Value *hv = ctx.findNamedArg("height")) ro.height = keel::as<keel::i32>(ctx.readI64Value(*hv));
            if (const Value *mv = ctx.findNamedArg("maxFrames")) ro.maxFrames = keel::as<keel::i32>(ctx.readI64Value(*mv));
            const Value appArg = ctx.args()[0];
            if (ctx.hasStructMethod(appArg, "view")) {
                host.run(ro, [&]() {
                    ctx.resetCallSiteCounters();
                    keel::discard(ctx.invokeStructMethod(appArg, "view"));
                });
            } else {
                host.run(ro, [&]() {
                    ctx.resetCallSiteCounters();
                    keel::discard(ctx.invokeClosure(appArg));
                });
            }
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("wake");
        f.returnTypeText = keel::String::from("void");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            requireHost(ctx.engine()).wake();
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    {
        nk_lang::NativeFnDef f;
        f.name = keel::String::from("toast");
        f.params.push_back(makeParam("message", "str"));
        f.params.push_back(makeParam("variant", "any", true, true));
        f.returnTypeText = keel::String::from("void");
        f.contextCallback = [](nk_lang::NativeCallContext &ctx) -> Value {
            UiHost &host = requireHost(ctx.engine());
            const keel::String msg = ctx.args()[0].toString();
            const Value *vr = ctx.posOrNamedArg(1u, "variant");
            const keel::String var = vr ? ctx.extractOptName(*vr) : keel::String::from("Info");
            host.toast(msg.as_ref(), var.empty() ? keel::StringRef("Info") : var.as_ref());
            return Value::none();
        };
        b.fnDef(keel::move(f));
    }
    return b.build();
}

} // namespace

void install(Engine &engine, UiHost *host)
{
    nk_lang::ensureInstalled(engine);
    auto &att = ensureAttachment(engine);
    if (!att.moduleInstalled) {
        nk_lang::registerNativeModule(engine, buildUiModuleDef());
        att.moduleInstalled = true;
    }
    if (host != nullptr) {
        att.host = host;
        nk_lang::setEventWakeHook(engine, &onEngineWake, &att);
    }
}

void setUiHost(Engine &engine, UiHost *host) noexcept
{
    if (host != nullptr) {
        install(engine, host);
        return;
    }
    if (auto *att = findAttachment(engine)) {
        att->host = nullptr;
        nk_lang::setEventWakeHook(engine, nullptr, nullptr);
    }
}

UiHost *getUiHost(const Engine &engine) noexcept
{
    const auto *att = findAttachment(engine);
    return att ? att->host : nullptr;
}

} // namespace numkit::nk_ui
