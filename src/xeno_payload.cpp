// SPDX-License-Identifier: GPL-3.0-or-later
#include "xeno_mod_api.h"
#include "xeno_hook_contract.h"
#include <cstring>
namespace { XenoHostApi xenoHost{}; }
extern "C" void call_indirect(Ctx* c, uint64_t address) { xenoHost.callGuest(c, address); }
#if __has_include("xeno_dps_meter.cpp")
#include "xeno_dps_meter.cpp"
#else
#include "xeno_dps.cpp"
#endif
#include "xeno_hooks.h"
#ifndef XENO_PAYLOAD_ID
#define XENO_PAYLOAD_ID "development"
#endif
namespace {
bool payloadStarted = false;
void StartPayload() {
    if (payloadStarted) return;
    if (!xeno_hooks::Register()) {
        MessageBoxW(nullptr, L"The mod hooks could not initialize. Reinstall Xeno Combat Tools.",
                    L"Xeno Combat Tools", MB_OK | MB_ICONERROR);
        ExitProcess(ERROR_BAD_ENVIRONMENT);
    }
    payloadStarted = true;
    Status("hook-system", "native-sites; stock-first");
    MonadoDpsStart();
}
const XenoModApi payloadApi{sizeof(XenoModApi), XenoPluginAbi, StartPayload,
    xeno_registry_inline, xeno_registry_mid, xeno_registry_entry, XENO_PAYLOAD_ID};
}
extern "C" __declspec(dllexport) const XenoModApi* XenoCombatQueryV1(const XenoHostApi* host) {
    if (!host || host->bytes < sizeof(XenoHostApi) || host->abi != XenoPluginAbi ||
        host->ctxAbi != NXRECOMP_ABI_VERSION || host->ctxBytes != sizeof(Ctx) ||
        host->target != (xc1dePort ? XenoRecomp : XenoMonado) || host->siteCount != 34 ||
        std::memcmp(host->siteContract, xc1dePort ? XenoRecompContract : XenoMonadoContract, 65) ||
        !host->callGuest || payloadStarted) return nullptr;
    xenoHost = *host;
    return &payloadApi;
}
