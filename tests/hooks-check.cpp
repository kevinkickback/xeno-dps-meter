#include "../src/xeno_dps.cpp"
#include "../src/xeno_hooks.h"
#include <cassert>
#ifdef NDEBUG
#error "Hook checks require assertions."
#endif
extern "C" void call_indirect(Ctx*, uint64_t) {}
namespace {
int localCalls = 0;
void LocalInline(Ctx* c, uint64_t, void*) { c->x[5] = 12; ++localCalls; }
int LocalEntry(Ctx*, uint64_t, void*) { ++localCalls; return 1; }
}
int main() {
    Ctx c{};
    const auto id = nxrt::hook_add_inline(0x7100000000, LocalInline);
    xeno_registry_inline(&c, 0x7100000000);
    assert(c.x[5] == 12 && localCalls == 1 && nxrt::hook_calls(id) == 1);
    assert(nxrt::hook_remove(id));
    xeno_registry_inline(&c, 0x7100000000);
    assert(localCalls == 1);
    nxrt::hook_add_entry(0x7100000000, LocalEntry);
    assert(xeno_registry_entry(&c, 0x7100000000) == 1 && localCalls == 2);
    nxrt::hook_add_mid(0x7100000000, LocalEntry);
    assert(xeno_registry_mid(&c, 0x7100000000) == 1 && localCalls == 3);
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
    xeno_registry_entry(&prompt, 0x71002e8620);
    assert(nativeQteOwner == prompt.x[0]);
    xeno_registry_entry(&prompt, 0x71002e8820);
    assert(!nativeQteOwner);
    nxrt::hooks_clear();
    puts("PASS: payload registry dispatch, removal, target registration and QTE callbacks");
}
