#include "../src/xeno_mod_api.h"
#include "../src/xeno_hook_contract.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cassert>
#include <cstring>
#include <cstdio>
void Guest(Ctx*, uint64_t) {}
int main(int argc, char** argv) {
    assert(argc == 3);
    auto dll = LoadLibraryA(argv[1]); assert(dll);
    auto query = reinterpret_cast<XenoQuery>(GetProcAddress(dll, "XenoCombatQueryV1")); assert(query);
    const bool recomp = !std::strcmp(argv[2], "Recomp");
    XenoHostApi h{sizeof(XenoHostApi), XenoPluginAbi, NXRECOMP_ABI_VERSION, sizeof(Ctx), recomp ? XenoRecomp : XenoMonado, 34};
    std::memcpy(h.siteContract, recomp ? XenoRecompContract : XenoMonadoContract, 65); h.callGuest = Guest;
    assert(!query(nullptr));
    h.ctxBytes = 0; assert(!query(&h)); h.ctxBytes = sizeof(Ctx);
    h.target ^= 3; assert(!query(&h)); h.target ^= 3;
    h.siteContract[0] ^= 1; assert(!query(&h)); h.siteContract[0] ^= 1;
    const auto api = query(&h); assert(api && api->bytes == sizeof(XenoModApi) && api->abi == XenoPluginAbi);
    assert(api->start && api->inlineSite && api->midSite && api->entrySite && std::strlen(api->buildId) == 64);
    // Do not start the game's UI worker in this ABI-only test.
    FreeLibrary(dll);
    puts("PASS: production DLL query validates target, context ABI and compiled hook contract before startup");
}
