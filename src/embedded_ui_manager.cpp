// src/embedded_ui_manager.cpp
// Cooperative worker-thread runner embedding `.nk` `use("ui")` apps inside an existing `guikit::Context`.
#include <numkit/nk_ui/embedded_ui_manager.hpp>
#include <numkit/nk_ui/guikit_ui_host.hpp>

#include <guikit/display/text.hpp>
#include <keel/atomic.h>
#include <keel/format.h>
#include <keel/fs.h>
#include <keel/sync.h>
#include <keel/thread.h>
#include <numkit/nk_lang/lang.hpp>
#include <numkit/nk_lang/parser.hpp>
#include <numkit/nk_lang/runtime.hpp>
#include <numkit/nk_lang/ui_host.hpp>

namespace numkit::nk_ui {

namespace {

bool containsAlias(keel::ArrayRef<keel::String> aliases, keel::StringRef name) noexcept
{
    for (const auto &a : aliases) {
        if (a.as_ref() == name) return true;
    }
    return false;
}

bool exprCallsUiRun(const nk_lang::Expr *e,
                    keel::ArrayRef<keel::String> uiAliases,
                    keel::ArrayRef<keel::String> runAliases) noexcept;

bool blockCallsUiRun(const nk_lang::Block &blk,
                     keel::ArrayRef<keel::String> uiAliases,
                     keel::ArrayRef<keel::String> runAliases) noexcept;

bool stmtCallsUiRun(const nk_lang::Stmt *s,
                    keel::ArrayRef<keel::String> uiAliases,
                    keel::ArrayRef<keel::String> runAliases) noexcept
{
    if (!s) return false;
    if (exprCallsUiRun(s->expr.get(), uiAliases, runAliases)) return true;
    if (exprCallsUiRun(s->iterExpr.get(), uiAliases, runAliases)) return true;
    for (const auto &ex : s->exprs) {
        if (exprCallsUiRun(ex.get(), uiAliases, runAliases)) return true;
    }
    for (const auto &br : s->ifBranches) {
        if (exprCallsUiRun(br.cond.get(), uiAliases, runAliases)) return true;
        if (blockCallsUiRun(br.body, uiAliases, runAliases)) return true;
    }
    for (const auto &arm : s->matchArms) {
        if (blockCallsUiRun(arm.body, uiAliases, runAliases)) return true;
    }
    if (blockCallsUiRun(s->block, uiAliases, runAliases)) return true;
    if (blockCallsUiRun(s->elseBlock, uiAliases, runAliases)) return true;
    return false;
}

bool blockCallsUiRun(const nk_lang::Block &blk,
                     keel::ArrayRef<keel::String> uiAliases,
                     keel::ArrayRef<keel::String> runAliases) noexcept
{
    for (const auto &st : blk.stmts) {
        if (stmtCallsUiRun(st.get(), uiAliases, runAliases)) return true;
    }
    return exprCallsUiRun(blk.trailingExpr.get(), uiAliases, runAliases);
}

bool exprCallsUiRun(const nk_lang::Expr *e,
                    keel::ArrayRef<keel::String> uiAliases,
                    keel::ArrayRef<keel::String> runAliases) noexcept
{
    if (!e) return false;
    if (e->kind == nk_lang::ExprKind::Call && e->lhs) {
        if (e->lhs->kind == nk_lang::ExprKind::FieldAccess
            && e->lhs->strVal.as_ref() == "run"
            && e->lhs->lhs && e->lhs->lhs->kind == nk_lang::ExprKind::Ident
            && containsAlias(uiAliases, e->lhs->lhs->strVal.as_ref())) {
            return true;
        }
        if (e->lhs->kind == nk_lang::ExprKind::Ident
            && containsAlias(runAliases, e->lhs->strVal.as_ref())) {
            return true;
        }
    }
    if (exprCallsUiRun(e->lhs.get(), uiAliases, runAliases)) return true;
    if (exprCallsUiRun(e->mid.get(), uiAliases, runAliases)) return true;
    if (exprCallsUiRun(e->rhs.get(), uiAliases, runAliases)) return true;
    for (const auto &row : e->argRows) {
        for (const auto &arg : row.args) {
            if (exprCallsUiRun(arg.value.get(), uiAliases, runAliases)) return true;
        }
    }
    for (const auto &sf : e->structFields) {
        if (exprCallsUiRun(sf.value.get(), uiAliases, runAliases)) return true;
    }
    for (const auto &ix : e->indices) {
        if (exprCallsUiRun(ix.get(), uiAliases, runAliases)) return true;
    }
    for (const auto &mr : e->matRows) {
        for (const auto &el : mr.elems) {
            if (exprCallsUiRun(el.get(), uiAliases, runAliases)) return true;
        }
    }
    for (const auto &br : e->ifBranches) {
        if (exprCallsUiRun(br.cond.get(), uiAliases, runAliases)) return true;
        if (blockCallsUiRun(br.body, uiAliases, runAliases)) return true;
    }
    if (blockCallsUiRun(e->elseBody, uiAliases, runAliases)) return true;
    for (const auto &arm : e->matchArms) {
        if (blockCallsUiRun(arm.body, uiAliases, runAliases)) return true;
    }
    return blockCallsUiRun(e->body, uiAliases, runAliases);
}

bool astCallsUiRun(keel::StringRef source, bool requireExplicitUse, keel::StringRef defaultUiAlias) noexcept
{
    const keel::StringRef trimmed = source.trim();
    if (trimmed.empty()) return false;
    try {
        nk_lang::ParseResult pr = nk_lang::parseModule(trimmed);
        if (!pr.ok()) {
            keel::String withSemi = keel::format("{};", trimmed);
            nk_lang::ParseResult pr2 = nk_lang::parseModule(withSemi.as_ref());
            if (!pr2.ok()) return false;
            pr = keel::move(pr2);
        }
        keel::Array<keel::String> uiAliases;
        keel::Array<keel::String> runAliases;
        for (const auto &it : pr.module.items) {
            if (!it || it->kind != nk_lang::StmtKind::Use || it->usePath.as_ref() != "ui") continue;
            if (it->useMemberPath.empty() && !it->name.empty()) {
                uiAliases.push_back(it->name.clone());
            } else if (it->useMemberPath.size() == 1u && it->useMemberPath[0].as_ref() == "run" && !it->name.empty()) {
                runAliases.push_back(it->name.clone());
            }
        }
        if (uiAliases.empty() && runAliases.empty()) {
            if (requireExplicitUse || defaultUiAlias.empty()) return false;
            uiAliases.push_back(keel::String::from(defaultUiAlias));
        }
        for (const auto &it : pr.module.items) {
            if (stmtCallsUiRun(it.get(), uiAliases.as_ref(), runAliases.as_ref())) return true;
        }
    } catch (...) {
        return false;
    }
    return false;
}

} // namespace

struct EmbeddedUiAppManager::Slot
{
    keel::u64 appId = 0u;
    keel::u64 slotPid = 0u;
    keel::FixedString<64> title{};
    keel::FixedString<160> sourcePath{};
    keel::String scriptSource{};
    keel::String virtualPath{};
    keel::Arc<EngineSetupFn> setupFn{};

    GuiKitUiHost uiHost{};
    keel::Mutex mu{};
    keel::CondVar workerCv{};
    keel::CondVar mainCv{};
    bool startedUi = false;
    keel::Atomic<bool> exited{false};
    bool renderRequested = false;
    bool frameDone = false;
    bool stopRequested = false;
    keel::String errorText{};
    guikit::Context *activeUi = nullptr;
    keel::Thread worker{};

    ~Slot() noexcept
    {
        stopAndJoin();
    }

    void stopAndJoin() noexcept
    {
        {
            keel::LockGuard<keel::Mutex> lk(mu);
            stopRequested = true;
            renderRequested = false;
            workerCv.notify_all();
        }
        if (worker.joinable()) {
            worker.join();
        }
    }

    void runEmbeddedLoop(const nk_lang::UiRunOpts &opts, keel::FunctionRef<void()> viewPass)
    {
        {
            keel::LockGuard<keel::Mutex> lk(mu);
            if (!opts.title.empty()) {
                title.assign(opts.title.as_ref());
            }
            startedUi = true;
            mainCv.notify_all();
        }
        keel::i32 framesRendered = 0;
        for (;;) {
            {
                keel::UniqueLock<keel::Mutex> lk(mu);
                while (!renderRequested && !stopRequested) {
                    workerCv.wait(lk);
                }
                if (stopRequested) break;
                renderRequested = false;
            }
            if (activeUi != nullptr) {
                uiHost.renderFrame(*activeUi, viewPass);
            }
            ++framesRendered;
            {
                keel::LockGuard<keel::Mutex> lk(mu);
                frameDone = true;
                mainCv.notify_all();
                if (opts.maxFrames > 0 && framesRendered >= opts.maxFrames) {
                    break;
                }
            }
        }
    }

    void renderFrameSync(guikit::Context &ui)
    {
        keel::UniqueLock<keel::Mutex> lk(mu);
        if (exited.load(keel::MemoryOrder::Acquire) || !startedUi || stopRequested) return;
        activeUi = &ui;
        frameDone = false;
        renderRequested = true;
        workerCv.notify_one();
        while (!frameDone && !exited.load(keel::MemoryOrder::Acquire) && !stopRequested) {
            mainCv.wait(lk);
        }
        activeUi = nullptr;
    }
};

EmbeddedUiAppManager::EmbeddedUiAppManager(EngineSetupFn setupFn, keel::u64 pidBase)
    : setupFn_(setupFn ? keel::make_arc<EngineSetupFn>(keel::move(setupFn)) : keel::Arc<EngineSetupFn>{}),
      pidBase_(pidBase)
{}

EmbeddedUiAppManager::~EmbeddedUiAppManager() noexcept
{
    closeAll();
}

bool EmbeddedUiAppManager::scriptCallsUiRun(keel::StringRef source) noexcept
{
    return astCallsUiRun(source, true, {});
}

bool EmbeddedUiAppManager::snippetCallsUiRun(keel::StringRef source, keel::StringRef defaultUiAlias) noexcept
{
    return astCallsUiRun(source, false, defaultUiAlias);
}

bool EmbeddedUiAppManager::launchSource(keel::StringRef source,
                                        keel::StringRef virtualPath,
                                        keel::StringRef displayPath,
                                        keel::String &outMsg,
                                        keel::u64 &outAppId)
{
    outMsg.clear();
    outAppId = 0u;
    auto slot = keel::make_unique<Slot>();
    slot->appId = nextAppId_++;
    slot->slotPid = pidBase_ + slot->appId;
    slot->sourcePath.assign(displayPath);
    const keel::StringRef stem = keel::path_stem(displayPath);
    slot->title.assign(stem.empty() ? keel::StringRef("NumKit App") : stem);
    slot->scriptSource = keel::String::from(source);
    slot->virtualPath = keel::String::from(virtualPath.empty() ? displayPath : virtualPath);
    slot->setupFn = setupFn_;
    Slot *raw = slot.get();
    slot->uiHost.setEmbeddedRunHandler([raw](const nk_lang::UiRunOpts &opts, keel::FunctionRef<void()> viewPass) {
        raw->runEmbeddedLoop(opts, viewPass);
    });

    keel::Arc<EngineSetupFn> setup = slot->setupFn;
    auto thrRes = keel::Thread::spawn([raw, setup]() {
        Engine appEngine{};
        nk_lang::install(appEngine);
        if (setup && *setup) (*setup)(appEngine);
        nk_lang::setUiHost(appEngine, &raw->uiHost);

        nk_lang::ExecOptions eopts{};
        eopts.entryVirtualPath = raw->virtualPath.clone();
        const auto res = nk_lang::evalSourceSafe(appEngine, raw->scriptSource.as_ref(), eopts);
        nk_lang::setUiHost(appEngine, nullptr);

        keel::LockGuard<keel::Mutex> lk(raw->mu);
        if (!res.ok) {
            raw->errorText.assign(res.errorMessage.as_ref());
        }
        raw->exited.store(true, keel::MemoryOrder::Release);
        raw->mainCv.notify_all();
    }, raw->title.as_ref());
    if (thrRes.is_err()) {
        outMsg.assign("Failed to spawn UI script thread");
        return false;
    }
    slot->worker = keel::move(thrRes.value());

    {
        keel::UniqueLock<keel::Mutex> lk(raw->mu);
        while (!raw->startedUi && !raw->exited.load(keel::MemoryOrder::Acquire)) {
            raw->mainCv.wait(lk);
        }
        if (raw->exited.load(keel::MemoryOrder::Acquire) && !raw->startedUi) {
            outMsg = raw->errorText.empty()
                ? keel::String::from("UI script exited before opening window")
                : raw->errorText.clone();
            if (slot->worker.joinable()) slot->worker.join();
            return false;
        }
    }

    outAppId = raw->appId;
    char mb[128]{};
    keel::FixedString<64> titleCopy{};
    {
        keel::LockGuard<keel::Mutex> lk(raw->mu);
        titleCopy = raw->title;
    }
    outMsg.assign(keel::format_buf(mb, "Opened UI app '{}' [slot {}]", titleCopy.as_ref(), raw->appId));
    slots_.push_back(keel::move(slot));
    return true;
}

keel::usize EmbeddedUiAppManager::listRunningApps(keel::MutArrayRef<EmbeddedUiAppInfo> out) const
{
    keel::usize n = 0u;
    for (keel::usize i = 0u; i < slots_.size() && n < out.size(); ++i) {
        const auto &s = slots_[i];
        if (!s || s->exited.load(keel::MemoryOrder::Acquire)) continue;
        EmbeddedUiAppInfo &dst = out[n++];
        dst.appId = s->appId;
        dst.slotPid = s->slotPid;
        dst.sourcePath = s->sourcePath;
        keel::LockGuard<keel::Mutex> lk(s->mu);
        dst.title = s->title;
    }
    return n;
}

void EmbeddedUiAppManager::renderApp(keel::u64 appId, guikit::Context &ui)
{
    for (keel::usize i = 0u; i < slots_.size(); ++i) {
        auto &s = slots_[i];
        if (s && s->appId == appId) {
            if (!s->exited.load(keel::MemoryOrder::Acquire)) {
                s->renderFrameSync(ui);
            } else {
                keel::String errCopy;
                {
                    keel::LockGuard<keel::Mutex> lk(s->mu);
                    errCopy = s->errorText.clone();
                }
                if (!errCopy.empty()) {
                    guikit::Text(ui, errCopy.as_ref(), guikit::TextOptions{.variant = guikit::UiVariant::Danger});
                }
            }
            return;
        }
    }
}

void EmbeddedUiAppManager::closeApp(keel::u64 appId)
{
    for (keel::usize i = 0u; i < slots_.size(); ++i) {
        auto &s = slots_[i];
        if (s && s->appId == appId) {
            s->stopAndJoin();
            slots_.erase(i);
            return;
        }
    }
}

void EmbeddedUiAppManager::closeAll() noexcept
{
    for (keel::usize i = 0u; i < slots_.size(); ++i) {
        if (slots_[i]) slots_[i]->stopAndJoin();
    }
    slots_.clear();
}

} // namespace numkit::nk_ui
