// SPDX-License-Identifier: GPL-3.0-or-later
// Linked adapter for the unmodified upstream hook registry. The stock DLL keeps
// its own built-in registry; all lifted callouts are chained through both.
#define nx_site_inline xeno_registry_inline
#define nx_site_midhook xeno_registry_mid
#define nx_hook_entry xeno_registry_entry
#include "third_party/nxrt/hooks.cpp"
#undef nx_site_inline
#undef nx_site_midhook
#undef nx_hook_entry

namespace xeno_hooks {
using InlineDispatch = void (*)(Ctx*, uint64_t);
using SiteDispatch = int (*)(Ctx*, uint64_t);
InlineDispatch stockInline = nullptr;
SiteDispatch stockMid = nullptr, stockEntry = nullptr;

template<typename T> void PutGuest(uint64_t address, T value) {
    WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), &value, sizeof(value), nullptr);
}
void Translate(Ctx* c) { call_indirect(c, 0x710079f600ULL); }
void OnPalette(Ctx* c) {
    MonadoDpsArtRefresh(c, Translate);
    const int slot = MonadoDpsArtShortcut(c);
    if (slot < 0) return;
    const auto palette = c->x[0];
    const int selected = slot == 9 ? 4 : slot;
    if (slot == 9) {
        Ctx bank = *c; bank.x[0] = palette; bank.x[1] = 0;
        call_indirect(&bank, 0x71002d19f0ULL);
        PutGuest<uint32_t>(palette + 0x1cc, 0);
    }
    PutGuest<uint32_t>(palette + 0x1c8, selected);
    Ctx cursor = *c;
    cursor.x[0] = Guest<uint64_t>(Guest<uint64_t>(palette + 0x28) + 8);
    cursor.x[1] = Guest<uint32_t>(NativeArtOrder + selected * 4);
    call_indirect(&cursor, 0x71002ce920ULL);
    if (slot != 9) PutGuest<uint32_t>(palette + 0x50, 1);
}
void OnLayout(Ctx* c) {
    thread_local uint64_t clips[9][4]{};
    if (!c->x[21]) std::fill_n(&clips[0][0], 4, 0);
    MonadoDpsArtLayout(c, clips, Translate);
}
void OnBackdrop(Ctx* c) { MonadoDpsArtBackdrop(c); }
void OnWorld(Ctx* c) { MonadoDpsObserveWorld(c->x[8]); }
void OnCooldown(Ctx* c) { MonadoDpsCompanionCooldowns(c); }
void OnNameBegin(Ctx*) { MonadoDpsReadingEnemyName(true); }
void OnNameEnd(Ctx*) { MonadoDpsReadingEnemyName(false); }
void OnNameText(Ctx* c) { MonadoDpsEnemyName(c); }
void OnEnter(Ctx* c) { MonadoDpsEncounter(c, true); }
void OnLeave(Ctx* c) { MonadoDpsEncounter(c, false); }
void OnResult(Ctx*) { MonadoDpsBattleResult(); }
void OnShopOpen(Ctx*) { MonadoDpsTrialShop(true); }
void OnShopClose(Ctx*) { MonadoDpsTrialShop(false); }
void OnQteOpen(Ctx* c) { MonadoDpsQte(c, true); }
void OnQteClose(Ctx* c) { MonadoDpsQte(c, false); }
void OnModifier(Ctx* c) { MonadoDpsDirectModifier(c); }
void OnQuestOpen(Ctx* c) { MonadoDpsQuestPrompt(c, true); }
void OnQuestClose(Ctx* c) { MonadoDpsQuestPrompt(c, false); }
void OnActionOpen(Ctx* c) { MonadoDpsActionPrompt(c, true); }
void OnActionClose(Ctx* c) { MonadoDpsActionPrompt(c, false); }
void OnQteView(Ctx* c) { MonadoDpsQteView(c); }
void OnController(Ctx* c) { MonadoDpsController(c); }
void OnDirectDamage(Ctx* c) { MonadoDpsDamage(c, true); }
void OnLinkedDamage(Ctx* c) { MonadoDpsDamage(c, false); }

enum class Target { Both, Monado, Recomp };
struct Site { nxrt::HookKind kind; uint64_t address; void (*callback)(Ctx*); Target target; };
#define XENO_SITE(kind, address, callback, target) {nxrt::HookKind::kind, address##ULL, callback, Target::target},
Site sites[]{
#include "xeno_hook_sites.def"
};
#undef XENO_SITE
void Inline(Ctx* c, uint64_t, void* user) { static_cast<Site*>(user)->callback(c); }
int Entry(Ctx* c, uint64_t address, void* user) { Inline(c, address, user); return 0; }
bool Register() {
    for (auto& site : sites) {
        if ((site.target == Target::Monado && xc1dePort) || (site.target == Target::Recomp && !xc1dePort)) continue;
        const auto id = site.kind == nxrt::HookKind::Inline ? nxrt::hook_add_inline(site.address, Inline, &site) :
            nxrt::hook_add_entry(site.address, Entry, &site);
        if (!id) return false;
    }
    return true;
}
} // namespace xeno_hooks

#ifndef XENO_DPS_LOADABLE
// Define the standard generated-code ABI in the EXE, forwarding to the stock
// DLL explicitly. Never resolve through the EXE or recurse into these wrappers.
extern "C" void nx_site_inline(Ctx* c, uint64_t address) {
    xeno_hooks::stockInline(c, address);
    xeno_registry_inline(c, address);
}
extern "C" int nx_site_midhook(Ctx* c, uint64_t address) {
    if (const auto handled = xeno_hooks::stockMid(c, address)) return handled;
    return xeno_registry_mid(c, address);
}
extern "C" int nx_hook_entry(Ctx* c, uint64_t address) {
    if (const auto handled = xeno_hooks::stockEntry(c, address)) return handled;
    return xeno_registry_entry(c, address);
}

bool XenoInstallHooks() {
    const auto runtime = GetModuleHandleW(xc1dePort ? L"xc1de_rt.dll" : L"xc2_rt.dll");
    if (!runtime) return false;
    xeno_hooks::stockInline = reinterpret_cast<xeno_hooks::InlineDispatch>(GetProcAddress(runtime, "nx_site_inline"));
    xeno_hooks::stockMid = reinterpret_cast<xeno_hooks::SiteDispatch>(GetProcAddress(runtime, "nx_site_midhook"));
    xeno_hooks::stockEntry = reinterpret_cast<xeno_hooks::SiteDispatch>(GetProcAddress(runtime, "nx_hook_entry"));
    return xeno_hooks::stockInline && xeno_hooks::stockMid && xeno_hooks::stockEntry && xeno_hooks::Register();
}

#else
bool XenoInstallHooks() { return xeno_hooks::Register(); }
#endif
