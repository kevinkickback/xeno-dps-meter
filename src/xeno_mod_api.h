// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <nxrecomp/ctx.h>
#include <cstddef>
#include <cstdint>
constexpr uint32_t XenoPluginAbi = 1;
constexpr uint32_t XenoMonado = 1, XenoRecomp = 2;
struct XenoHostApi {
    uint32_t bytes, abi, ctxAbi, ctxBytes, target, siteCount;
    char siteContract[65];
    void (*callGuest)(Ctx*, uint64_t);
};
struct XenoModApi {
    uint32_t bytes, abi;
    void (*start)();
    void (*inlineSite)(Ctx*, uint64_t);
    int (*midSite)(Ctx*, uint64_t);
    int (*entrySite)(Ctx*, uint64_t);
    const char* buildId;
};
using XenoQuery = const XenoModApi* (*)(const XenoHostApi*);
static_assert(sizeof(void*) == 8 && sizeof(XenoHostApi) == 104 && sizeof(XenoModApi) == 48);
