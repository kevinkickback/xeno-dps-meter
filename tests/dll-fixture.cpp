#include "../src/xeno_mod_api.h"
#include "../src/xeno_hook_contract.h"
#include <cstring>
#ifndef FIXTURE_VALUE
#define FIXTURE_VALUE 1
#endif
namespace {
bool started = false;
void Start() { started = true; }
void Inline(Ctx* c, uint64_t) { c->x[6] = started && c->x[5] == 42 ? FIXTURE_VALUE : 999; }
int Entry(Ctx* c, uint64_t a) { Inline(c, a); return 0; }
#ifdef FIXTURE_BAD_CALLBACK
const XenoModApi api{sizeof(XenoModApi), XenoPluginAbi, reinterpret_cast<void (*)()>(1), Inline, Entry, Entry, "fixture"};
#else
const XenoModApi api{sizeof(XenoModApi), XenoPluginAbi, Start, Inline, Entry, Entry, "fixture"};
#endif
}
extern "C" __declspec(dllexport) const XenoModApi* XenoCombatQueryV1(const XenoHostApi* h) {
#ifdef FIXTURE_BAD_POINTER
    return reinterpret_cast<const XenoModApi*>(1);
#elif defined(FIXTURE_BAD)
    return nullptr;
#else
    if (!h || h->bytes != sizeof(XenoHostApi) || h->abi != XenoPluginAbi || h->ctxBytes != sizeof(Ctx) ||
        h->ctxAbi != NXRECOMP_ABI_VERSION || h->target != XenoRecomp || h->siteCount != 34 ||
        std::memcmp(h->siteContract, XenoRecompContract, 65)) return nullptr;
    return &api;
#endif
}
