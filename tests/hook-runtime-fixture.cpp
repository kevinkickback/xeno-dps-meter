// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only DLL: no game code, data or initialization.
#include <nxrecomp/ctx.h>
namespace { unsigned calls[3]{}; }
extern "C" __declspec(dllexport) void nx_site_inline(Ctx*, uint64_t) { ++calls[0]; }
extern "C" __declspec(dllexport) int nx_site_midhook(Ctx* c, uint64_t) { ++calls[1]; return c->x[0] == 1; }
extern "C" __declspec(dllexport) int nx_hook_entry(Ctx* c, uint64_t) { ++calls[2]; return c->x[0] == 1; }
extern "C" __declspec(dllexport) unsigned fixture_calls(unsigned index) { return calls[index]; }
