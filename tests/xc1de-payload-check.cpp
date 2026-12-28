#define XENO_DPS_XC1DE
#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error "Control tests require -UNDEBUG."
#endif

int main() {
    const auto prefs=std::filesystem::current_path()/L"recomp-feature-prefs-test.ini";
    std::wcsncpy(settingsFile,prefs.c_str(),std::size(settingsFile)-1);
    for(unsigned mask=0;mask<8;++mask) {
        std::ofstream(prefs)<<"[Overlay]\nDpsMeter="<<bool(mask&DamageFeature)
            <<"\nComboArtsCooldowns="<<bool(mask&CooldownFeature)
            <<"\n[Controls]\nQuickArts="<<bool(mask&QuickArtsFeature)<<"\n";
        quickArtsRequested=GetPrivateProfileIntW(L"Controls",L"QuickArts",1,settingsFile)==1;
        assert(ProfileFeatures()==mask);
    }
    std::ofstream(prefs)<<"[Overlay]\nX=42\n";
    quickArtsRequested=true;
    assert(ProfileFeatures()==(PanelFeatures|QuickArtsFeature)); // Existing files default on.
    settingsFile[0]=0;
    std::filesystem::remove(prefs);
    constexpr uint64_t base = 0x7210000000ULL;
    if (!VirtualAlloc(reinterpret_cast<void*>(base), 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
        std::fprintf(stderr, "Unable to reserve synthetic guest memory (%lu)\n", GetLastError());
        return 1;
    }
    const auto put = []<class T>(uint64_t address, T value) { *reinterpret_cast<T*>(address) = value; };
    Ctx context{};
    const auto frame = base + 0x4000;
    context.x[29] = frame;
    SetFeatures(ProfileFeatures());

    const auto emit = [&](bool direct, int32_t postedDamage, uint32_t postedFlags) {
        const auto stack = frame - (direct ? 0x130 : 0x3bb0);
        const auto source = frame - (direct ? 0x10 : 0x80);
        const auto target = frame - (direct ? 0x20 : 0x70);
        const auto payload = stack + (direct ? 0x10 : 0x50);
        context.x[31] = stack;
        put(source, base + 0x7000);
        put(source + 8, uint32_t{2});
        put(target, base + 0x7100);
        put(target + 8, uint32_t{4});
        put(payload + 0x20, postedDamage);
        put(payload + 0x2c, postedFlags);
        context.v[0].s32[0] = 1;
        context.x[8] = postedFlags ^ CriticalHitFlag;
        MonadoDpsDamage(&context, direct);
    };

    emit(true, 240, CriticalHitFlag);
    emit(false, 115, 0);
    emit(false, 0, CriticalHitFlag);
    const auto sample = Snapshot();
    assert(sample.actorCount == 1);
    assert(sample.actors[0].damage == 355 && sample.actors[0].highestHit == 240);
    assert(sample.actors[0].hits == 2 && sample.actors[0].criticalHits == 1);
    std::puts("PASS: XC1DE counts finalized direct and linked damage, with native critical flags");
    VirtualFree(reinterpret_cast<void*>(base), 0, MEM_RELEASE);
}
