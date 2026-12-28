#include "../src/xeno_loader.cpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
void Stock(Ctx* c, uint64_t) { c->x[5] = 42; }
int StockEntry(Ctx* c, uint64_t a) { Stock(c, a); return c->x[0] == 1; }
void Guest(Ctx*, uint64_t) {}
int main(int argc, char** argv) {
    assert(argc == 6);
    xeno_loader::stockInline = Stock;
    xeno_loader::stockMid = xeno_loader::stockEntry = StockEntry;
    auto& h = xeno_loader::host;
    h = {sizeof(XenoHostApi), XenoPluginAbi, NXRECOMP_ABI_VERSION, sizeof(Ctx), XenoRecomp, 34};
    std::memcpy(h.siteContract, XenoRecompContract, 65); h.callGuest = Guest;
    const auto wide = [](const char* s) { static wchar_t path[32768]; MultiByteToWideChar(CP_UTF8, 0, s, -1, path, 32768); return path; };
    assert(!xeno_loader::Load(L"Z:\\missing\\xeno-combat-tools.dll"));
    assert(!xeno_loader::Load(wide(argv[2])));
    assert(!xeno_loader::Load(wide(argv[4])));
    assert(!xeno_loader::Load(wide(argv[5])));
    const auto pin = std::filesystem::path(std::string(argv[1]) + ".sha256");
    std::ifstream pinInput(pin); const std::string expected((std::istreambuf_iterator<char>(pinInput)), {}); pinInput.close();
    std::ofstream(pin) << std::string(64, '0');
    assert(!xeno_loader::Load(wide(argv[1])));
    assert(!GetModuleHandleW(L"xeno-combat-tools.dll"));
    std::ofstream(pin) << expected;
    Ctx c{}; nx_site_inline(&c, 123); assert(c.x[5] == 42 && !c.x[6]);
    h.target = XenoMonado; assert(!xeno_loader::Load(wide(argv[1])));
    h.target = XenoRecomp; h.siteContract[0] ^= 1; assert(!xeno_loader::Load(wide(argv[1])));
    h.siteContract[0] ^= 1;
    assert(xeno_loader::Load(wide(argv[1])));
    assert(!xeno_loader::Load(wide(argv[1]))); // Restart-only; no unsafe live unload/reload.
    nx_site_inline(&c, 123); assert(c.x[6] == std::strtoul(argv[3], nullptr, 10));
    c.x[0] = 1; c.x[6] = 100; assert(nx_hook_entry(&c, 123) == 1 && c.x[6] == 100);
    c.x[0] = 0; assert(nx_hook_entry(&c, 123) == 0 && c.x[6] == std::strtoul(argv[3], nullptr, 10));
    puts("PASS: DLL startup, stock-first dispatch, handled returns, missing/wrong DLL fallback and restart-only lifecycle");
}
