// SPDX-License-Identifier: GPL-3.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cwchar>
#include <cstring>
#include <iterator>
#include <bcrypt.h>
#include "xeno_mod_api.h"
#include "xeno_hook_contract.h"
namespace xeno_loader {
using Inline = void (*)(Ctx*, uint64_t);
using Entry = int (*)(Ctx*, uint64_t);
Inline stockInline = nullptr;
Entry stockMid = nullptr, stockEntry = nullptr;
std::atomic<const XenoModApi*> api{nullptr};
HMODULE payload = nullptr;
XenoHostApi host{};
XenoModApi stableApi{};
bool ImagePointer(HMODULE module, const void* pointer, size_t bytes, bool executable) {
    MEMORY_BASIC_INFORMATION memory{};
    if (!pointer || !VirtualQuery(pointer, &memory, sizeof(memory)) || memory.AllocationBase != module ||
        memory.Type != MEM_IMAGE || memory.State != MEM_COMMIT || (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto at = reinterpret_cast<uintptr_t>(pointer), base = reinterpret_cast<uintptr_t>(memory.BaseAddress);
    if (at < base || at - base > memory.RegionSize || bytes > memory.RegionSize - (at - base)) return false;
    const auto access = memory.Protect & 0xff;
    return executable ? access == PAGE_EXECUTE || access == PAGE_EXECUTE_READ || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY :
        access == PAGE_READONLY || access == PAGE_READWRITE || access == PAGE_WRITECOPY || access == PAGE_EXECUTE_READ || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
}
HANDLE VerifiedFile(const wchar_t* path) {
    // Hold a non-writable/non-deletable file handle across verification and
    // image loading. The checksum is an integrity pin, not publisher identity.
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return file;
    wchar_t pinPath[32768];
    if (std::wcslen(path) + 8 >= std::size(pinPath)) { CloseHandle(file); return INVALID_HANDLE_VALUE; }
    std::swprintf(pinPath, std::size(pinPath), L"%ls.sha256", path);
    HANDLE pin = CreateFileW(pinPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    char expected[68]{}; DWORD count = 0;
    bool good = pin != INVALID_HANDLE_VALUE && ReadFile(pin, expected, sizeof(expected), &count, nullptr) && count >= 64 && count <= 66;
    if (pin != INVALID_HANDLE_VALUE) CloseHandle(pin);
    for (DWORD i = 64; good && i < count; ++i) good = expected[i] == '\r' || expected[i] == '\n';
    LARGE_INTEGER size{};
    good = good && GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= 64 * 1024 * 1024;
    wchar_t system[32768];
    UINT length = GetSystemDirectoryW(system, static_cast<UINT>(std::size(system)));
    HMODULE crypto = nullptr;
    if (good && length && length + 16 < std::size(system)) {
        std::wcscat(system, L"\\bcrypt.dll");
        crypto = LoadLibraryExW(system, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (!crypto) good = false;
#define XENO_CRYPTO(name) auto name##Fn = crypto ? reinterpret_cast<decltype(&name)>(GetProcAddress(crypto, #name)) : nullptr
    XENO_CRYPTO(BCryptOpenAlgorithmProvider); XENO_CRYPTO(BCryptCloseAlgorithmProvider);
    XENO_CRYPTO(BCryptCreateHash); XENO_CRYPTO(BCryptDestroyHash); XENO_CRYPTO(BCryptHashData); XENO_CRYPTO(BCryptFinishHash);
#undef XENO_CRYPTO
    BCRYPT_ALG_HANDLE algorithm = nullptr; BCRYPT_HASH_HANDLE hash = nullptr;
    good = good && BCryptOpenAlgorithmProviderFn && BCryptCloseAlgorithmProviderFn && BCryptCreateHashFn && BCryptDestroyHashFn && BCryptHashDataFn && BCryptFinishHashFn;
    if (good) good = BCryptOpenAlgorithmProviderFn(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0;
    if (good) good = BCryptCreateHashFn(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    unsigned char buffer[16384], digest[32];
    while (good) {
        DWORD bytes = 0;
        if (!ReadFile(file, buffer, sizeof(buffer), &bytes, nullptr)) { good = false; break; }
        if (!bytes) break;
        good = BCryptHashDataFn(hash, buffer, bytes, 0) >= 0;
    }
    if (good) good = BCryptFinishHashFn(hash, digest, sizeof(digest), 0) >= 0;
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned i = 0; good && i < 64; ++i) {
        char value = expected[i]; if (value >= 'A' && value <= 'F') value += 'a' - 'A';
        good = value == hex[(digest[i / 2] >> (i % 2 ? 0 : 4)) & 15];
    }
    if (hash) BCryptDestroyHashFn(hash);
    if (algorithm) BCryptCloseAlgorithmProviderFn(algorithm, 0);
    if (crypto) FreeLibrary(crypto);
    if (!good) { CloseHandle(file); SetLastError(ERROR_CRC); return INVALID_HANDLE_VALUE; }
    return file;
}
void Status(const wchar_t* root, const char* state) {
    wchar_t path[32768];
    if (std::wcslen(root) + 64 >= std::size(path)) return;
    std::swprintf(path, std::size(path), L"%lsxeno-loader-status.tsv", root);
    HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written;
    WriteFile(file, state, static_cast<DWORD>(std::strlen(state)), &written, nullptr);
    CloseHandle(file);
}
bool Load(const wchar_t* fullPath) {
    if (payload) return false; // Modules with live callbacks are never unloaded/reloaded.
    const auto verified = VerifiedFile(fullPath);
    if (verified == INVALID_HANDLE_VALUE) return false;
    HMODULE module = LoadLibraryExW(fullPath, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    CloseHandle(verified);
    if (!module) return false;
    const auto query = reinterpret_cast<XenoQuery>(GetProcAddress(module, "XenoCombatQueryV1"));
    const auto candidate = ImagePointer(module, reinterpret_cast<const void*>(query), 1, true) ? query(&host) : nullptr;
    if (!ImagePointer(module, candidate, sizeof(XenoModApi), false) || candidate->bytes < sizeof(XenoModApi) || candidate->abi != XenoPluginAbi ||
        !ImagePointer(module, reinterpret_cast<const void*>(candidate->start), 1, true) ||
        !ImagePointer(module, reinterpret_cast<const void*>(candidate->inlineSite), 1, true) ||
        !ImagePointer(module, reinterpret_cast<const void*>(candidate->midSite), 1, true) ||
        !ImagePointer(module, reinterpret_cast<const void*>(candidate->entrySite), 1, true)) {
        FreeLibrary(module); // No startup/callbacks have run on an incompatible module.
        return false;
    }
    payload = module;
    stableApi = *candidate;
    api.store(&stableApi, std::memory_order_release);
    stableApi.start();
    return true;
}
}
extern "C" void nx_site_inline(Ctx* c, uint64_t address) {
    xeno_loader::stockInline(c, address);
    if (const auto mod = xeno_loader::api.load(std::memory_order_acquire)) mod->inlineSite(c, address);
}
extern "C" int nx_site_midhook(Ctx* c, uint64_t address) {
    if (const auto handled = xeno_loader::stockMid(c, address)) return handled;
    if (const auto mod = xeno_loader::api.load(std::memory_order_acquire)) return mod->midSite(c, address);
    return 0;
}
extern "C" int nx_hook_entry(Ctx* c, uint64_t address) {
    if (const auto handled = xeno_loader::stockEntry(c, address)) return handled;
    if (const auto mod = xeno_loader::api.load(std::memory_order_acquire)) return mod->entrySite(c, address);
    return 0;
}
void MonadoDpsStart() {
#ifdef XENO_DPS_XC1DE
    constexpr bool recomp = true;
#else
    constexpr bool recomp = false;
#endif
    const auto runtime = GetModuleHandleW(recomp ? L"xc1de_rt.dll" : L"xc2_rt.dll");
    if (!runtime) ExitProcess(ERROR_BAD_ENVIRONMENT);
    using namespace xeno_loader;
    stockInline = reinterpret_cast<Inline>(GetProcAddress(runtime, "nx_site_inline"));
    stockMid = reinterpret_cast<Entry>(GetProcAddress(runtime, "nx_site_midhook"));
    stockEntry = reinterpret_cast<Entry>(GetProcAddress(runtime, "nx_hook_entry"));
    auto guest = reinterpret_cast<void (*)(Ctx*, uint64_t)>(GetProcAddress(runtime, "call_indirect"));
    if (!stockInline || !stockMid || !stockEntry || !guest) ExitProcess(ERROR_BAD_ENVIRONMENT);
    host = {sizeof(XenoHostApi), XenoPluginAbi, NXRECOMP_ABI_VERSION, sizeof(Ctx), recomp ? XenoRecomp : XenoMonado, 34};
    std::memcpy(host.siteContract, recomp ? XenoRecompContract : XenoMonadoContract, 65);
    host.callGuest = guest;
    wchar_t path[32768];
    const auto length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path)) return;
    auto slash = std::wcsrchr(path, L'\\');
    if (!slash || slash - path + 64 >= std::size(path)) return;
    slash[1] = 0;
    wchar_t root[32768];
    std::wcscpy(root, path);
    std::wcscat(path, L"xeno-combat-tools.dll");
    const bool loaded = Load(path);
    Status(root, loaded ? "loader\tDLL loaded; checksum, ABI and hook contract accepted\r\n" :
        "loader\tDLL missing, unverified or incompatible; stock behavior retained\r\n");
}
