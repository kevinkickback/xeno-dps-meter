#define XENO_DPS_NATIVE_HOOKS
#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error "Hook checks require assertions."
#endif
extern "C" void call_indirect(Ctx*, uint64_t) {}
namespace {
int sequence = 0, localCalls = 0;
bool stockHandles = false;
void StockInline(Ctx* c, uint64_t) { assert(sequence == 0); sequence = 1; c->x[5] = 12; }
int StockEntry(Ctx*, uint64_t) { sequence = 1; return stockHandles ? 1 : 0; }
void LocalInline(Ctx* c, uint64_t, void*) { assert(sequence == 1 && c->x[5] == 12); sequence = 2; ++localCalls; }
int LocalEntry(Ctx*, uint64_t, void*) { assert(sequence == 1); sequence = 2; ++localCalls; return 1; }
}
int main(int argc, char** argv) {
    xeno_hooks::stockInline = StockInline;
    xeno_hooks::stockMid = xeno_hooks::stockEntry = StockEntry;
    Ctx c{};
    const auto id = nxrt::hook_add_inline(0x7100000000, LocalInline);
    nx_site_inline(&c, 0x7100000000);
    assert(sequence == 2 && localCalls == 1 && nxrt::hook_calls(id) == 1);
    assert(nxrt::hook_remove(id));
    sequence = 0;
    nx_site_inline(&c, 0x7100000000);
    assert(sequence == 1 && localCalls == 1); // The stock registry survives removing the mod hook.
    nxrt::hook_add_entry(0x7100000000, LocalEntry);
    stockHandles = true;
    assert(nx_hook_entry(&c, 0x7100000000) == 1 && localCalls == 1);
    stockHandles = false;
    assert(nx_hook_entry(&c, 0x7100000000) == 1 && sequence == 2 && localCalls == 2);
    nxrt::hook_add_mid(0x7100000000, LocalEntry);
    stockHandles = true;
    assert(nx_site_midhook(&c, 0x7100000000) == 1 && localCalls == 2);
    stockHandles = false;
    assert(nx_site_midhook(&c, 0x7100000000) == 1 && localCalls == 3);
    nxrt::hooks_clear();
    assert(xeno_hooks::Register());
    size_t count = 0;
    for (const auto& site : xeno_hooks::sites) {
        const bool enabled = site.target == xeno_hooks::Target::Both ||
            (xc1dePort ? site.target == xeno_hooks::Target::Recomp : site.target == xeno_hooks::Target::Monado);
        assert(nxrt::hook_count_at(site.address, site.kind) == (enabled ? 1 : 0));
        count += enabled;
    }
    assert(count == 34 && nxrt::hook_count() == count);
    Ctx prompt{}; prompt.x[0] = 0x7100100000;
    nx_hook_entry(&prompt, 0x71002e8620);
    assert(nativeQteOwner == prompt.x[0]);
    nx_hook_entry(&prompt, 0x71002e8820);
    assert(!nativeQteOwner);
    nxrt::hooks_clear();
    if (argc > 1) {
        assert(!XenoInstallHooks()); // Fail closed when the expected DLL is absent.
        const auto fixture = LoadLibraryA(argv[1]);
        assert(fixture && XenoInstallHooks());
        const auto calls = reinterpret_cast<unsigned (*)(unsigned)>(GetProcAddress(fixture, "fixture_calls"));
        assert(calls);
        nx_site_inline(&c, 0x7100ffffff);
        assert(calls(0) == 1);
        prompt.x[0] = 1;
        assert(nx_hook_entry(&prompt, 0x71002e8620) == 1 && !nativeQteOwner);
        prompt.x[0] = 0x7100100000;
        assert(nx_hook_entry(&prompt, 0x71002e8620) == 0 && nativeQteOwner == prompt.x[0]);
        assert(calls(2) == 2);
        nx_hook_entry(&prompt, 0x71002e8820);
        assert(!nativeQteOwner);
        FreeLibrary(fixture);
    }
    puts("PASS: native hook chains preserve stock ordering/handled returns, removal, target registration and QTE callbacks");
}
