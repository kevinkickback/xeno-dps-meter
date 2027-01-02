#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error "Control tests require -UNDEBUG."
#endif

template<typename T> void Put(uint64_t address, T value) {
    *reinterpret_cast<T*>(address) = value;
}

void QuickArtsForTest(bool enabled) {
    quickArtsRequested = enabled;
    if (enabled) features.fetch_or(QuickArtsFeature);
    else features.fetch_and(~QuickArtsFeature);
}

int main() {
    assert(!ProfileFeatures());
    profileMods = std::filesystem::temp_directory_path() /
        ("monado-dps-profile-check-" + std::to_string(GetCurrentProcessId()));
    assert(std::filesystem::create_directory(profileMods));
    const auto cheatDir = profileMods / DpsPackage / L"cheats";
    std::filesystem::create_directories(cheatDir);
    const auto selector = profileMods / L".cheats_enabled.tsv";
    const auto disabledMods = profileMods / L".disabled.txt";
    const auto cheatFile = cheatDir / L"BB7B2F62784F5FAA.txt";
    std::ofstream(selector) << "Other Mod\tDPS Meter\n";
    assert(!ProfileFeatures());
    std::ofstream(cheatFile) << "[DPS Meter]\n40000000 00000000 00000000\n";
    assert(!ProfileFeatures());
    std::ofstream(selector, std::ios::binary) << "\xef\xbb\xbf" "Xeno Combat Tools\tDPS Meter\r\n";
    assert(ProfileFeatures() == DamageFeature);
    std::ofstream(selector) << "Xeno Combat Tools\tShow AI Art Cooldown\n";
    assert(!ProfileFeatures()); // Older labels are migrated by the installer.
    std::ofstream(selector) << "Xeno Combat Tools\tCombo Arts Cooldowns\n";
    assert(ProfileFeatures() == CooldownFeature);
    std::ofstream(selector, std::ios::app) << "Xeno Combat Tools\tDPS Meter\n";
    assert(ProfileFeatures() == (DamageFeature | CooldownFeature));
    std::ofstream(selector) << "Xeno Combat Tools\tQuick Arts\n";
    QuickArtsForTest(false);
    assert(ProfileMasterFeatures() == QuickArtsFeature && ProfileFeatures() == 0);
    const auto quickConfig = std::filesystem::temp_directory_path() /
        ("xeno-quick-arts-" + std::to_string(GetCurrentProcessId()) + ".ini");
    const auto savedSettings = std::wstring(settingsFile);
    std::wcsncpy(settingsFile, quickConfig.c_str(), std::size(settingsFile) - 1);
    std::ofstream(quickConfig) << "[Overlay]\nX=123\n[Controls]\nQuickArts=0\n";
    quickArtsMasterEnabled = false;
    assert(!ToggleQuickArts() && !quickArtsRequested);
    quickArtsMasterEnabled = true;
    assert(ToggleQuickArts() && quickArtsRequested && ProfileFeatures() == QuickArtsFeature);
    assert(GetPrivateProfileIntW(L"Controls", L"QuickArts", 0, settingsFile) == 1);
    assert(ToggleQuickArts() && !quickArtsRequested && features == 0);
    assert(ToggleQuickArts() && quickArtsRequested && features == QuickArtsFeature); // Resume with every effective feature off.
    assert(GetPrivateProfileIntW(L"Overlay", L"X", 0, settingsFile) == 123);
    std::wcsncpy(settingsFile, savedSettings.c_str(), std::size(settingsFile) - 1);
    std::filesystem::remove(quickConfig);
    QuickArtsForTest(true);
    std::ofstream(selector, std::ios::app) << "Xeno Combat Tools\tDPS Meter\n";
    assert(ProfileFeatures() == (QuickArtsFeature | DamageFeature));
    std::ofstream(disabledMods) << "Xeno Combat Tools\n";
    assert(!ProfileFeatures());
    std::filesystem::remove(disabledMods);
    assert(ProfileFeatures());
    std::filesystem::remove(selector);
    assert(!ProfileFeatures());
    std::filesystem::remove(cheatFile);
    std::filesystem::remove(cheatDir);
    std::filesystem::remove(cheatDir.parent_path());
    std::filesystem::remove(profileMods);
    profileMods.clear();
    standalone = true;
    assert(ProfileFeatures());
    QuickArtsForTest(true);
    assert((ProfileFeatures() & QuickArtsFeature) != 0); // The direct switch enables shortcuts in recomp.
    QuickArtsForTest(false);
    SetFeatures(DamageFeature | CooldownFeature);

    constexpr uint64_t palette = 0x123;
    constexpr auto a = ArtFaceButtons[3];
    constexpr auto y = ArtFaceButtons[0];
    constexpr auto zl = 1ULL << 8;
    constexpr uint64_t zr = 1ULL << 9;
    // Direct mode uses the same spatial order on both diamonds, skips Talent,
    // and generates one request per press without a hold delay or scroll replay.
    for (int i = 0; i < 8; ++i) {
        ArtShortcutInput direct;
        const auto button = i < 4 ? ArtDirectionButtons[i] : ArtFaceButtons[i - 4];
        const int expectedSlot = i < 4 ? i : i + 1;
        direct.Update(0, 1, palette, 100);
        assert(direct.Update(button, 2, palette, 101) == 0);
        assert(direct.request == expectedSlot && direct.requestPalette == palette && direct.requestedAt == 101);
        direct.request = -1;
        assert(direct.Update(button, 2, palette, 102) == 0);
        assert(direct.Update(button, 3, palette, 400) == 0 && direct.request == -1);
        assert(direct.Update(0, 4, palette, 401) == 0);
        direct.Update(button, 5, palette, 402);
        assert(direct.request == expectedSlot);
        direct.Update(button, 6, 0, 403);
        assert(direct.request == -1);
        assert(direct.Update(button, 7, 0, 404) == 0); // No native confirm after losing the palette.
        assert(direct.Update(0, 8, 0, 405) == 0);
        assert(direct.Update(button, 9, 0, 406) == button); // Exploration input is native.
        direct.Update(button, 10, palette, 407);
        assert(direct.request == -1); // Entering combat while holding a button cannot cast.
    }
    for (const auto modifier : {zl, zr, PadSticks}) {
        ArtShortcutInput direct;
        direct.Update(0, 1, palette, 100);
        assert(direct.Update(modifier | a | PadUp, 2, palette, 101) == (modifier | a | PadUp));
        assert(direct.request == -1 && !direct.armed);
        assert(direct.Update(a, 3, palette, 102) == 0 && direct.request == -1);
        direct.Update(0, 4, palette, 103);
        direct.Update(a, 5, palette, 104);
        assert(direct.request == 8);
        direct.Update(a, 6, palette + 1, 105);
        assert(direct.request == -1); // A different palette cannot inherit a request.
    }
    for (const auto chord : {PadLeft | PadUp, a | y, a | PadDown}) {
        ArtShortcutInput direct;
        direct.Update(0, 1, palette, 100);
        assert(direct.Update(chord, 2, palette, 101) == 0 && direct.request == -1);
        const auto remaining = chord & (chord - 1);
        assert(direct.Update(remaining, 3, palette, 102) == 0 && direct.request == -1);
    }

    {
        ArtShortcutInput direct;
        direct.Update(0, 1, palette, 100);
        assert(direct.Update(PadB, 2, palette, 110) == 0 && direct.request == 7);
        assert(direct.Update(PadB, 3, palette, 120, false, true) == PadB);
        assert(direct.request == -1 && direct.armed);
        assert(direct.Update(PadB | y, 4, palette, 130, false, true) == PadB && direct.request == 5);
        direct.request = -1;
        direct.Update(PadB, 5, palette, 140, false, true);
        direct.Update(PadB, 6, palette, 150);
        assert(direct.request == -1); // No cast from B held across prompt closure.
        direct.Update(0, 7, palette, 160);
        direct.Update(PadDown, 8, palette, 170, false, true);
        assert(direct.request == 2); // Direct D-pad Down is not the B shortcut.
        direct.Update(0, 9, palette, 180);
        direct.Update(PadB, 10, palette, 190);
        assert(direct.request == 7);
        assert(direct.Update(PadB | y | PadDown, 11, palette, 200, true) == (PadB | y | PadDown));
        assert(direct.request == -1 && !direct.armed && !direct.suppressed);
    }

    for (const auto first : {zl, zr}) {
        ArtShortcutInput direct;
        direct.Update(0, 1, palette, 100);
        assert(direct.Update(first, 2, palette, 110) == first);
        assert(direct.Update(ArtTriggers, 3, palette, 120) == 0);
        assert(direct.centerBypass && direct.request == 9 && !direct.armed);
        direct.request = -1; // Native focus consumed once, without confirm.
        assert(direct.Update(ArtTriggers | PadUp, 4, palette, 130) == PadUp);
        assert(direct.request == -1);
        assert(direct.Update(ArtTriggers | a, 5, palette, 140) == a);
        assert(direct.Update(first | a, 6, palette, 150) == a);
        assert(direct.centerBypass); // Releasing one trigger cannot open stock RT commands.
        direct.Update(a, 7, palette, 160);
        assert(!direct.centerBypass && direct.request == -1);
        direct.Update(0, 8, palette, 170);
        direct.Update(a, 9, palette, 180);
        assert(direct.request == 8);
    }

    const auto promptFile = std::filesystem::temp_directory_path() /
        ("xeno-art-prompts-" + std::to_string(GetCurrentProcessId()) + ".ini");
    const auto nativePromptFile = std::filesystem::temp_directory_path() /
        ("xeno-native-prompts-" + std::to_string(GetCurrentProcessId()) + ".ini");
    std::ofstream(promptFile) << "[pad]\nlabel_abxy=0\n";
    std::ofstream(nativePromptFile) << "[prompts]\nstyle=xbox\n";
    assert(LoadArtHintSettings(promptFile.c_str(), false, nativePromptFile.c_str()).style == ArtPromptStyle::Xbox);
    assert((LoadArtHintSettings(promptFile.c_str(), false, nativePromptFile.c_str()).labels ==
        std::array<std::wstring,4>{L"X",L"Y",L"A",L"B"}));
    std::filesystem::remove(nativePromptFile);
    std::ofstream(promptFile) << "[prompts]\nstyle=xbox\n";
    assert((LoadArtHintSettings(promptFile.c_str()).labels == std::array<std::wstring, 4>{L"X", L"Y", L"A", L"B"}));
    assert((LoadArtHintSettings(promptFile.c_str(), true).labels == std::array<std::wstring, 4>{L"←", L"↑", L"↓", L"→"}));
    std::ofstream(promptFile) << "[prompts]\nstyle=xbox\n[padmap]\ndpad_left=up\ndpad_up=left\n";
    assert((LoadArtHintSettings(promptFile.c_str(), true).labels == std::array<std::wstring, 4>{L"↑", L"←", L"↓", L"→"}));
    std::ofstream(promptFile) << "[prompts]\nstyle=switch\n";
    assert((LoadArtHintSettings(promptFile.c_str()).labels == std::array<std::wstring, 4>{L"Y", L"X", L"B", L"A"}));
    std::ofstream(promptFile) << "[prompts]\nstyle=xbox\n[pad]\nlabel_abxy=1\n[padmap]\nwest=a\nsouth=x\n";
    assert((LoadArtHintSettings(promptFile.c_str()).labels == std::array<std::wstring, 4>{L"Y", L"A", L"B", L"X"}));
    std::filesystem::remove(promptFile);

    // The eight prompts share the screenshot's slot centers and skip the Talent Art.
    constexpr int leftCenters[]{736, 864, 992, 1120};
    constexpr int rightCenters[]{1440, 1568, 1696, 1824};
    for (int i = 0; i < 4; ++i) {
        const auto l = ArtBadgeRect({0, 0, 2560, 1440}, PadLeft, i, true, false);
        const auto r = ArtBadgeRect({0, 0, 2560, 1440}, PadRight, i, true, false);
        const auto wide = ArtBadgeRect({0, 0, 3440, 1440}, PadRight, i, true, false);
        assert((l.left + l.right) / 2 == leftCenters[i] && (r.left + r.right) / 2 == rightCenters[i]);
        assert((l.top + l.bottom) / 2 == 1136 && wide.left - r.left == 440);
    }

    constexpr POINT leftDiamond[]{{832, 1168}, {928, 1072}, {928, 1264}, {1024, 1168}};
    constexpr POINT rightDiamond[]{{1536, 1168}, {1632, 1072}, {1632, 1264}, {1728, 1168}};
    for (int i = 0; i < 4; ++i) {
        const auto l = ArtBadgeRect({0, 0, 2560, 1440}, PadLeft, i, true, true);
        const auto r = ArtBadgeRect({0, 0, 2560, 1440}, PadRight, i, true, true);
        assert((l.left + l.right) / 2 == leftDiamond[i].x && (l.top + l.bottom) / 2 == leftDiamond[i].y);
        assert((r.left + r.right) / 2 == rightDiamond[i].x && (r.top + r.bottom) / 2 == rightDiamond[i].y);
    }
    assert(ArtSlotPosition(4, true).x == 0 && ArtSlotPosition(4, true).y == 0);

    const RECT view{0, 0, 2560, 1440};
    const int height = PanelHeight(3, false, false);
    const POINT place = PanelOffset({DefaultX, DefaultY}, view, height);
    assert(place.x == 16 && place.y + height == view.bottom - 16);
    const int tallerHeight = PanelHeight(3, false, true);
    const POINT taller = PanelOffset({DefaultX, DefaultY}, view, tallerHeight);
    assert(taller.x == place.x && taller.y + tallerHeight == place.y + height);
    const POINT clipped = PanelOffset({DefaultX, DefaultY}, {0, 320, 180}, height);
    assert(clipped.x == 0 && clipped.y == 0);
    const POINT custom = PanelOffset({700, 91}, view, PanelHeight(3, false, true));
    assert(custom.x + PanelWidth == 700 + SavedPositionWidth && custom.y == 91);
    const POINT configured = PanelOffset({187, 1128}, view, height);
    assert(configured.x == 16 && configured.y == 1128);
    assert(PanelWidth == 499 && PanelHeight(3, false, false) == 188);

    ControllerShortcuts pad;
    {
        constexpr auto select = 1ULL << 11, r3 = 1ULL << 5;
        QuickArtsShortcut quick;
        assert(quick.Update(select, 1, true) == 0 && quick.pending && !quick.fired);
        assert(quick.Update(select, 2, true) == 0 && !quick.fired);
        assert(quick.Update(QuickPadChord, 3, true) == 0 && quick.fired);
        assert(quick.Update(QuickPadChord, 3, true) == 0 && !quick.fired);
        assert(quick.Update(QuickPadChord, 4, true) == 0 && !quick.fired);
        assert(quick.Update(r3, 5, true) == 0 && !quick.fired);
        assert(quick.Update(0, 6, true) == 0);
        assert(quick.Update(select, 7, true) == 0);
        assert(quick.Update(0, 8, true) == select); // Ordinary Select remains a tap, on release.
        assert(quick.Update(0, 8, true) == select && !quick.fired); // Same sampling number returns the same pulse.
        assert(quick.Update(0, 9, true) == 0);
        assert(quick.Update(r3, 10, true) == r3); // R3 alone remains native.
        assert(quick.Update(0, 11, true) == 0);
        assert(quick.Update(PadSticks, 12, true) == PadSticks && !quick.fired);
        assert(quick.Update(0, 13, true) == 0);
        assert(quick.Update(select, 14, true) == 0);
        assert(quick.Update(select | (1ULL << 10), 15, true) == (select | (1ULL << 10))); // Native menu combo is not stolen.
        assert(quick.Update(0, 16, true) == 0);
        assert(quick.Update(select, 17, true) == 0);
        assert(quick.Update(QuickPadChord, 18, false) == QuickPadChord && !quick.fired); // Master off/context handoff.
        assert(quick.Update(0, 19, true) == 0);
    }
    {
        const auto conflict = std::filesystem::temp_directory_path() /
            ("xeno-shortcut-bindings-" + std::to_string(GetCurrentProcessId()) + ".ini");
        std::ofstream(conflict) << "[fps]\nkey=F10\n[gfx]\noverlay_key=F1\noverlay_pad=minus+plus\n";
        assert(QuickKeyboardAvailable(conflict.c_str(), conflict.c_str()));
        assert(QuickControllerAvailable(conflict.c_str(), conflict.c_str()));
        std::ofstream(conflict) << "[fps]\nkey=F2\n";
        assert(!QuickKeyboardAvailable(conflict.c_str(), conflict.c_str()));
        std::ofstream(conflict) << "[bindings.all]\nF2=btn_a\n";
        assert(!QuickKeyboardAvailable(conflict.c_str(), conflict.c_str()));
        std::ofstream(conflict) << "[gfx]\noverlay_pad=minus+rstick\n";
        assert(!QuickControllerAvailable(conflict.c_str(), conflict.c_str()));
        std::ofstream(conflict) << "[gfx]\noverlay_pad=minus\n";
        assert(!QuickControllerAvailable(conflict.c_str(), conflict.c_str()));
        std::filesystem::remove(conflict);
    }
    constexpr uint64_t otherButton = 1ULL << 0; // Face button; shoulders resize while editing.
    assert(pad.Update(PadSticks | otherButton, 1000) == otherButton);
    assert(pad.Update(PadSticks >> 1 & PadSticks, 1080) == 0);
    assert(pad.toggleVisibility && !pad.moving);
    pad.toggleVisibility = false;
    assert(!pad.Update(0, 1090) && !pad.toggleVisibility);
    pad.Update(PadSticks, 1200);
    pad.Update(PadSticks, 1849);
    assert(!pad.moving);
    pad.Update(PadSticks, 1850);
    assert(pad.moving && !pad.toggleVisibility);
    assert(pad.Update(PadRight | PadUp | otherButton, 1870) == otherButton);
    assert(pad.nudge.x == 16 && pad.nudge.y == -16);
    pad.Update(PadRight | PadUp, 2109);
    assert(pad.nudge.x == 16);
    pad.Update(PadRight | PadUp, 2110);
    assert(pad.nudge.x == 32);
    assert(pad.Update(PadB | PadRight, 2130) == 0 && !pad.moving);
    assert(pad.Update(PadB | PadRight, 2150) == 0);
    assert(pad.Update(0, 2160) == 0);
    assert(pad.Update(PadB | PadRight, 2200) == (PadB | PadRight));
    constexpr uint64_t base = 0x7210000000ULL;
    constexpr uint64_t global = 0x7100bd0000ULL;
    for (const auto address : {base, global, uint64_t{0x7100a00000ULL}}) {
        if (!VirtualAlloc(reinterpret_cast<void*>(address), 0x30000,
                          MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
            std::fprintf(stderr, "Unable to reserve synthetic guest memory (%lu)\n", GetLastError());
            return 1;
        }
    }
    Ctx context{};
    observedWorld = base + 0x1000;
    lastDamageWorld = base + 0x1000;
    {
        Ctx padContext{};
        padContext.x[29] = base + 0x100;
        padContext.x[31] = base + 0x200;
        Put<uint32_t>(base + 0xfc, 0);
        Put<uint32_t>(base + 0x220, 1);
        Put<uint64_t>(base + 0x208, PadSticks | otherButton);
        MonadoDpsController(&padContext);
        assert(Guest<uint64_t>(base + 0x208) == (PadSticks | otherButton));
        TakeControllerInput(true, false, GetTickCount64());
        MonadoDpsController(&padContext);
        assert(Guest<uint64_t>(base + 0x208) == otherButton);
        Put<uint64_t>(base + 0x208, 0);
        MonadoDpsController(&padContext);
        bool shown = true;
        for (bool expected : {false, true}) {
            Put<uint64_t>(base + 0x208, PadSticks);
            MonadoDpsController(&padContext);
            Put<uint64_t>(base + 0x208, 0);
            MonadoDpsController(&padContext);
            const auto input = TakeControllerInput(true, false, GetTickCount64());
            assert(input.toggleVisibility && !input.moving);
            shown = !shown;
            assert(shown == expected);
        }
        TakeControllerInput(false, false, GetTickCount64());
        const auto savedFeatures = features.load();
        features = 0;
        quickArtsMasterEnabled = true;
        controllerAllowed = true;
        Put<uint64_t>(base + 0x200, 1);
        Put<uint64_t>(base + 0x208, 1ULL << 11);
        MonadoDpsController(&padContext);
        assert(Guest<uint64_t>(base + 0x208) == 0);
        Put<uint64_t>(base + 0x200, 2);
        Put<uint64_t>(base + 0x208, QuickPadChord);
        MonadoDpsController(&padContext);
        assert(Guest<uint64_t>(base + 0x208) == 0 && quickToggleRequests.exchange(0) == 1);
        Put<uint64_t>(base + 0x200, 3);
        Put<uint64_t>(base + 0x208, 0);
        MonadoDpsController(&padContext);
        TakeControllerInput(false, false, GetTickCount64());
        features = savedFeatures;
    }
    const auto frame = base + 0x4000;
    context.x[29] = frame;
    context.x[31] = frame - 0x130;
    context.x[19] = base;
    context.x[21] = base + 0xc00;
    const auto actor = base + 0x1800;
    const auto target = base + 0x1900;
    Put(base + 8, base + 0x100);
    Put(base + 0x100, base + 0x200);
    Put(base + 0x200 + 0x678, base + 0x1000);
    observedWorld = 0;
    lastDamageWorld = 0;
    Put(base + 0x1000 + 0x1130, base + 0x2300);
    Put<uint64_t>(0x7100BD34C0ULL, base + 0xb00);
    Put<int32_t>(base + 0xb00, 3);
    Put(base + 0x2300 + 24, base + 0x2500);
    Put<uint32_t>(base + 0x2500 + 0x78, 8);
    Put<uint32_t>(base + 0x2500 + 0x8c, 0xff);
    Put(base + 0x2500 + 0x58, base + 0x2600);
    Put(base + 0x2600 + 48, actor);
    Put<uint32_t>(base + 0x2600 + 56, 3);
    Put<uint32_t>(base + 0xc10, 0x303);
    Put<uint32_t>(actor + 0x30, 2);
    Put<uint16_t>(actor + 0xaa, 1);
    Put<uint16_t>(actor + 0xac, 2);
    Put(frame - 0x10, actor);
    Put<uint32_t>(frame - 0x08, 2);
    Put(frame - 0x20, target);
    Put<uint32_t>(frame - 0x18, 4);
    context.v[0].s32[0] = 150;

    MonadoDpsDamage(&context, true);
    context.x[8] = 0x100;
    context.v[0].s32[0] = 250;
    MonadoDpsDamage(&context, true);
    context.v[0].s32[0] = 900;
    context.x[20] = 1;
    MonadoDpsDamage(&context, true);
    context.x[20] = 0;
    context.v[0].s32[0] = 0;
    MonadoDpsDamage(&context, true);
    auto result = Snapshot();
    assert(result.active && result.actorCount == 1 && result.actors[0].damage == 400);
    assert(result.actors[0].highestHit == 250 && result.actors[0].hits == 2 && result.actors[0].criticalHits == 1);
    assert(std::wcscmp(CharacterName(result.actors[0].character), L"Reyn") == 0);

    MonadoDpsBattleResult();
    result = Snapshot();
    assert(!result.active && result.ended >= result.lastHit && result.actors[0].damage == 400);
    assert(result.actors[0].highestHit == 250 && result.actors[0].hits == 2 && result.actors[0].criticalHits == 1);

    context.x[31] = frame - 0x3bb0;
    Put(frame - 0x80, actor);
    Put<uint32_t>(frame - 0x78, 2);
    Put(frame - 0x70, target);
    Put<uint32_t>(frame - 0x68, 4);
    Put<uint32_t>(frame - 0x50, 0x303);
    Put<uint16_t>(actor + 0xac, 5);
    context.v[0].s32[0] = 100;
    // The raw linked flags also carry unrelated bit 15.
    context.x[8] = 0x8000;
    MonadoDpsDamage(&context, false);
    assert(Snapshot().actors[0].criticalHits == 0);
    context.v[0].s32[0] = 50;
    Put<uint32_t>(context.x[31] + 0x34, 0x100);
    MonadoDpsDamage(&context, false);
    result = Snapshot();
    assert(result.active && result.actorCount == 1 && result.actors[0].damage == 150);
    assert(result.actors[0].highestHit == 100 && result.actors[0].hits == 2 && result.actors[0].criticalHits == 1);
    assert(std::wcscmp(CharacterName(result.actors[0].character), L"Sharla") == 0);

    Ctx encounter{};
    encounter.x[1] = base + 0xd00;
    encounter.x[2] = base + 0xd10;
    Put<uint32_t>(base + 0xd08, 1);
    Put<uint32_t>(base + 0xd18, 2);
    MonadoDpsEncounter(&encounter, true);

    const auto ally = base + 0x1a00;
    Put<uint32_t>(ally + 0x30, 2);
    Put<uint16_t>(ally + 0xac, 1);
    Put(base + 0x2600 + 64, ally);
    Put<uint32_t>(base + 0x2600 + 72, 4);
    Put<uint32_t>(frame - 0x50, 4);
    Put(frame - 0x80, ally);
    meter.lastHit = GetTickCount64() - QuietMs;
    result = Snapshot();
    assert(result.active && result.participantCount == 1 && result.actors[0].damage == 150);
    MonadoDpsDamage(&context, false);
    result = Snapshot();
    assert(result.active && result.actorCount == 2 && result.actors[0].damage == 150);

    // A revived member's first hit can arrive before the new actor resolves.
    const auto revived = base + 0x1b00;
    Put<uint32_t>(revived + 0x30, 2);
    Put<uint16_t>(revived + 0xac, 5);
    Put<uint32_t>(frame - 0x50, 0x303);
    Put(frame - 0x80, revived);
    Put<uint32_t>(base + 0x2600 + 56, 0);
    context.v[0].s32[0] = 125;
    MonadoDpsDamage(&context, false);
    result = Snapshot();
    assert(result.actorCount == 3 && result.actors[2].character == 0 && result.actors[2].damage == 125);

    Put(base + 0x2600 + 48, revived);
    Put<uint32_t>(base + 0x2600 + 56, 3);
    context.v[0].s32[0] = 50;
    MonadoDpsDamage(&context, false);
    result = Snapshot();
    assert(result.actorCount == 2 && result.actors[0].character == 5 && result.actors[0].damage == 325);
    assert(result.actors[0].highestHit == 125 && result.actors[0].hits == 4 && result.actors[0].criticalHits == 3);
    MonadoDpsEncounter(&encounter, false);
    assert(!Snapshot().active && Snapshot().actors[0].damage == 325);

    // Damage-only encounters still time out when the engage event is missed.
    MonadoDpsDamage(&context, false);
    meter.lastHit = GetTickCount64() - QuietMs;
    result = Snapshot();
    assert(!result.active && result.participantCount == 0 && result.actors[0].damage == 50);

    lastDamageWorld.store(0);
    assert(ReadHudState(true) == HudState::Waiting);
    MonadoDpsObserveWorld(base + 0x1000);
    const auto flags = base + 0x1000 + 0x210;
    assert(ReadHudState(true) == HudState::Waiting);
    lastDamageWorld.store(base + 0x1000);
    assert(ReadHudState(true) == HudState::Gameplay);
    lastDamageWorld.store(0);
    Put(base + 0x2500 + 0xc0, base + 0x2700);
    Put(base + 0x2700 + 0x10, actor);
    assert(ReadHudState(true) == HudState::Gameplay);

    // Native modal ownership applies even with event hiding disabled.
    Put<uint64_t>(0x7100BD34E0ULL, base + 0xb40);
    Put<int32_t>(base + 0xb40, 11);
    Put<uint64_t>(base + 0x2300 + 11 * 8, base + 0x1e000);
    Put<uint64_t>(base + 0x1e040, base + 0x1f000);
    for (const unsigned group : {0U, 17U}) {
        const auto ownership = base + 0x1f010 + group * 4;
        Put<uint32_t>(ownership, 1);
        assert(ReadHudState(true) == HudState::Menu);
        assert(ReadHudState(false) == HudState::Menu);
        assert(!ArtHintBank(GetTickCount64()));
        Put<uint32_t>(ownership, 0);
        assert(ReadHudState(true) == HudState::Gameplay);
    }
    Put<uint64_t>(base + 0x1e040, 0);

    {
        Ctx prompt{}; prompt.x[0] = base + 0x17000;
        Put<uint64_t>(prompt.x[0] + 0xe0, base + 0x19000);
        MonadoDpsQte(&prompt, true);
        assert((NativeTimingCircle() || NativeAllyInteraction()));
        Ctx other{}; other.x[0] = base + 0x18000;
        MonadoDpsQte(&other, false);
        assert((NativeTimingCircle() || NativeAllyInteraction())); // An old object's teardown cannot release another active QTE.
        Ctx view{}; view.x[0] = prompt.x[0] + 0x48; view.x[1] = 0;
        MonadoDpsQteView(&view);
        assert(!(NativeTimingCircle() || NativeAllyInteraction())); // Normal completion goes through the native visibility setter.
        // A visible/opening view without a registered listener owns no input.
        Put<uint64_t>(prompt.x[0] + 0xe0, prompt.x[0] + 0xd8);
        view.x[1] = 1;
        MonadoDpsQteView(&view);
        assert(nativeQteOwner == prompt.x[0] && !NativeTimingCircle());
        // Registration begins ownership; timeout or any judged press ends it,
        // while the same view and owner remain through result playback.
        for (const unsigned outcome : {0U, 1U, 2U}) {
            Put<uint64_t>(prompt.x[0] + 0xe0, base + 0x19000);
            assert(NativeTimingCircle());
            Put<uint32_t>(prompt.x[0] + 0xc8, outcome);
            assert(NativeTimingCircle()); // Result code alone is not authoritative.
            Put<uint64_t>(prompt.x[0] + 0xe0, prompt.x[0] + 0xd8);
            assert(!NativeTimingCircle() && nativeQteOwner == prompt.x[0]);
        }
        view.x[1] = 0; MonadoDpsQteView(&view);
        const auto actionView = base + 0x18000;
        Put<uint64_t>(prompt.x[0] + 0x150, actionView);
        Put<uint64_t>(prompt.x[0] + 0xc0, base + 0x19000);
        Put<uint64_t>(actionView + 8, base + 0x1a000);
        MonadoDpsActionPrompt(&prompt, true);
        assert(!NativeAllyInteraction()); // Publishing an owner is insufficient.
        Put<uint32_t>(prompt.x[0] + 0x164, 1);
        Put<uint32_t>(prompt.x[0] + 0x158, 5);
        Put<uint32_t>(actionView + 0x10, 2);
        Put<uint32_t>(actionView + 0x20, 3);
        Put<uint32_t>(actionView + 0x38, 4);
        assert(!NativeAllyInteraction()); // Visible left/right prompts are not B.
        Put<uint32_t>(prompt.x[0] + 0x158, 2);
        for (uint32_t command = 1; command <= 10; ++command) {
            Put<uint32_t>(prompt.x[0] + 0x170, command);
            Put<uint32_t>(actionView + 0x50, command);
            assert(NativeAllyInteraction()); // The native input owner and visible B slot agree.
        }
        Put<uint32_t>(actionView + 0x10, 0);
        assert(!NativeAllyInteraction()); // Hidden HUD cannot reserve B even with a lingering command.
        Put<uint32_t>(actionView + 0x10, 2);
        Put<uint32_t>(actionView + 0x50, 0);
        assert(!NativeAllyInteraction()); // No actual B prompt, even beside a target.
        Put<uint32_t>(actionView + 0x50, 10);
        Put<uint32_t>(prompt.x[0] + 0x164, 0);
        assert(!NativeAllyInteraction()); // Owner cleared before animation finishes.
        Put<uint32_t>(prompt.x[0] + 0x164, 1);
        Put<uint64_t>(prompt.x[0] + 0xc0, 0);
        assert(!NativeAllyInteraction()); // A target/callback must still own the action.
        Put<uint64_t>(prompt.x[0] + 0xc0, base + 0x19000);
        MonadoDpsActionPrompt(&other, false);
        assert(NativeAllyInteraction()); // An old owner's teardown cannot clear the new prompt.
        MonadoDpsActionPrompt(&prompt, false);
        assert(!NativeAllyInteraction());
        assert(!(NativeTimingCircle() || NativeAllyInteraction()));
    }

    {
        constexpr uint32_t order[]{7, 5, 3, 1, 0, 2, 4, 6, 8};
        for (size_t slot = 0; slot < std::size(order); ++slot)
            Put(NativeArtOrder + slot * sizeof(uint32_t), order[slot]);
        constexpr int dxByNativeSlot[]{0, -72, 72, -48, 48, 48, -48, 72, -72};
        constexpr int dyByNativeSlot[]{0, 0, 0, 72, -72, -72, 72, 0, 0};
        const auto clipBase = base + 0x19000;
        struct Move {
            uint64_t clip;
            float x;
            float y;
        };
        static std::vector<Move> moves;
        const auto translate = +[](Ctx* c) { moves.push_back({c->x[0], c->v[0].f[0], c->v[1].f[0]}); };
        const auto constructPalette = [&](bool missingCursor) {
            uint64_t clips[9][4]{};
            Ctx args{};
            args.x[23] = base + 0x18800;
            for (int slot = 0; slot < 9; ++slot) {
                args.x[21] = slot * 0x120;
                for (int part = 0; part < 4; ++part) {
                    const auto clip = clipBase + (slot * 4 + part) * 0x200;
                    args.x[part + 1] = clip;
                    Put<uint64_t>(clip + 0x118, (missingCursor && slot == 8 && part == 3) ? 0 : clip + 0x180);
                }
                MonadoDpsArtLayout(&args, clips, translate);
                assert(args.x[0] == 0); // The stock constructor receives its original registers.
                if (slot < 8) assert(moves.empty());
            }
        };
        constructPalette(false);
        assert(moves.empty() && !diamondArtsApplied);
        QuickArtsForTest(true);
        constructPalette(true);
        assert(moves.empty() && !diamondArtsApplied);
        constructPalette(false);
        assert(moves.size() == 32 && diamondArtsApplied);
        for (size_t i = 0; i < moves.size(); ++i) {
            const auto slot = order[i / 4 < 4 ? i / 4 : i / 4 + 1];
            assert(slot);
            assert(moves[i].clip == clipBase + (slot * 4 + i % 4) * 0x200);
            assert(moves[i].x == dxByNativeSlot[slot] && moves[i].y == dyByNativeSlot[slot]);
        }
        // Monado's one live profile toggle owns both layout and direct controls.
        const auto priorFeatures = features.load();
        standalone = false;
        const auto livePalette = base + 0x10000;
        const auto wrapper = base + 0x11000;
        const auto view = base + 0x12000;
        Put(livePalette + 0x28, wrapper);
        Put(wrapper + 8, view);
        Put(view + 0xfe8, artLayout.owner);
        Ctx refresh{}; refresh.x[0] = livePalette;
        features = 0;
        moves.clear();
        MonadoDpsArtRefresh(&refresh, translate);
        assert(moves.size() == 32 && !diamondArtsApplied);
        for (const auto& move : moves) assert(move.x == 0 && move.y == 0);
        MonadoDpsArtRefresh(&refresh, translate);
        assert(moves.size() == 32); // No repeated writes while disabled.
        features = QuickArtsFeature;
        QuickArtsForTest(true); // The master and unified local setting both enable Quick Arts.
        moves.clear();
        MonadoDpsArtRefresh(&refresh, translate);
        assert(moves.size() == 32 && diamondArtsApplied);
        assert(refresh.x[0] == livePalette);
        features = 0;
        Put<uint64_t>(view + 0xfe8, artLayout.owner + 8);
        moves.clear();
        MonadoDpsArtRefresh(&refresh, translate);
        assert(moves.empty()); // Never touch clips belonging to another view.
        constructPalette(false); // Constructing with the profile toggle off stays stock.
        assert(moves.empty() && !diamondArtsApplied);
        Put(view + 0xfe8, artLayout.owner);
        features = QuickArtsFeature;
        MonadoDpsArtRefresh(&refresh, translate);
        assert(moves.size() == 32 && diamondArtsApplied);
        features = priorFeatures;
        standalone = true;
        QuickArtsForTest(false);
        diamondArtsApplied = false;
    }

    {
        const auto frame = base + 0x20000;
        const auto records = base + 0x20100;
        const auto cache = base + 0x20300;
        const auto timeline = base + 0x22000;
        constexpr std::array stockX{272, 208, 144, 80, -80, -144, -208, -272};
        constexpr std::array diamondX{224, 176, 176, 128, -128, -176, -176, -224};
        constexpr std::array diamondY{0, 48, -48, 0, 0, 48, -48, 0};
        Ctx context{};
        context.x[20] = frame;
        context.x[22] = cache;
        Put<uint32_t>(frame, 43);
        Put<uint64_t>(frame + 0x18, timeline);
        for (size_t i = 0; i < stockX.size(); ++i) {
            const auto record = records + i * 4 * 8;
            Put<uint32_t>(record, 0x201);
            Put<uint16_t>(record + 4, 0xffff);
            Put<uint16_t>(record + 6, static_cast<uint16_t>(70 + i));
        }

        QuickArtsForTest(true);
        for (const auto firstPosition : {0xa700U, 0xa7d4U}) {
            const float normalization = firstPosition == 0xa7d4 ? 1920.0f : 1280.0f;
            for (size_t i = 0; i < stockX.size(); ++i) {
                const auto entry = timeline + (70 + i) * 0x40;
                const auto position = firstPosition + static_cast<uint32_t>(i * 0x40);
                Put<uint32_t>(entry + 8, position);
                Put<uint32_t>(entry + 12, position + 32);
            }

            // Only the eight parent translations change in the native loop.
            for (size_t track = 0; track < 43; ++track) {
                const auto slot = track / 4;
                const bool backdrop = track < 32 && track % 4 == 0;
                const float x = backdrop ? stockX[slot] / normalization : 0.1f;
                const float y = 4.0f / normalization;
                context.x[23] = track;
                context.x[24] = records + track * 8;
                Put(cache + 0x34, x);
                Put(cache + 0x38, y);
                Put(cache + 0x3c, 1.0f);
                MonadoDpsArtBackdrop(&context);
                const float expectedX = backdrop ? diamondX[slot] / normalization : x;
                const float expectedY = y + (backdrop ? diamondY[slot] / normalization : 0);
                assert(std::abs(Guest<float>(cache + 0x34) - expectedX) < 0.000001f);
                assert(std::abs(Guest<float>(cache + 0x38) - expectedY) < 0.000001f);
                assert(Guest<float>(cache + 0x3c) == 1.0f);
            }
        }
        context.x[23] = 0;
        context.x[24] = records;
        Put(cache + 0x34, 0.2125f);
        Put<uint32_t>(timeline + 70 * 0x40 + 8, 0);
        MonadoDpsArtBackdrop(&context);
        assert(Guest<float>(cache + 0x34) == 0.2125f); // A different timeline is ignored.
        QuickArtsForTest(false);
        Put<uint32_t>(timeline + 70 * 0x40 + 8, 0xa700);
        MonadoDpsArtBackdrop(&context);
        assert(Guest<float>(cache + 0x34) == 0.2125f);
    }

    {
        const auto savedMeter = meter;
        meter = {};
        const auto previousFeatures = features.exchange(QuickArtsFeature);
        assert(!lastDamageWorld.load());
        controllerAllowed.store(true);
        Ctx battlePalette{};
        battlePalette.x[0] = base + 0x12000;
        const auto ui = battlePalette.x[0];
        const auto executablePalette = [&] { const auto live = LiveDirectPalette(); return live && OrdinaryArtPalette(live) ? live : 0; };
        Put<uint32_t>(ui + 0x54, 1);
        Put(ui + 0x28, base + 0x13000);
        Put(base + 0x13008, base + 0x14000);
        Put(base + 0x14fe8, base + 0x15000);
        Put<uint32_t>(ui + 0x1c8, 4);
        Put<uint32_t>(0x7100a0b378ULL, 7);
        Put<uint16_t>(ui + 0xc8 + 7 * 0x10, 16);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1);
        assert(!executablePalette()); // Target selected, Engage still available.
        Put<uint32_t>(ui + 0x1c4, 1);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1);
        assert(executablePalette() == ui); // Regular battle palette opens before the first hit.
        Ctx controllerSample{};
        controllerSample.x[29] = base + 0x16000;
        controllerSample.x[31] = base + 0x16100;
        Put<uint32_t>(base + 0x16120, 1);
        QuickArtsForTest(true);
        Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
        Put<uint64_t>(base + 0x16108, PadLeft); MonadoDpsController(&controllerSample);
        assert(Guest<uint64_t>(base + 0x16108) == 0);
        assert(MonadoDpsArtShortcut(&battlePalette) == 0);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1);

        // Re-reading a held controller sample must not refresh a queued press's
        // lifetime; blocked palettes must not fire an old request later.
        artInputs[0].request = 0;
        artInputs[0].requestPalette = ui;
        artInputs[0].requestedAt = GetTickCount64() - ArtSampleTimeout - 1;
        artInputs[0].sampledAt = GetTickCount64();
        assert(MonadoDpsArtShortcut(&battlePalette) == -1);

        QuickArtsForTest(true);
        artInputs[0] = {};
        Put<uint64_t>(base + 0x16108, 0);
        MonadoDpsController(&controllerSample);
        Put<uint64_t>(base + 0x16108, PadLeft);
        MonadoDpsController(&controllerSample);
        assert(Guest<uint64_t>(base + 0x16108) == 0);
        assert(ArtHintBank(GetTickCount64()) == ArtBankDirections);
        assert(MonadoDpsArtShortcut(&battlePalette) == 0);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1);
        // Native slot 8 maps to the rightmost face button; empty and system
        // command slots still cannot be activated through a shortcut.
        Put<uint32_t>(NativeArtOrder + 8 * 4, 8);
        for (const uint16_t id : {uint16_t{0}, uint16_t{0x8000}, uint16_t{16}}) {
            Put<uint16_t>(ui + 0xc8 + 8 * 0x10, id);
            Put<uint64_t>(base + 0x16108, 0);
            MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, a);
            MonadoDpsController(&controllerSample);
            assert(MonadoDpsArtShortcut(&battlePalette) == (id == 16 ? 8 : -1));
        }
        {
            Ctx prompt{}; prompt.x[0] = base + 0x17000;
            const auto view = base + 0x18000;
            Put<uint64_t>(prompt.x[0] + 0x150, view);
            Put<uint64_t>(prompt.x[0] + 0xc0, base + 0x19000);
            Put<uint32_t>(prompt.x[0] + 0x164, 1);
            Put<uint32_t>(prompt.x[0] + 0x158, 2);
            Put<uint32_t>(prompt.x[0] + 0x170, 3);
            Put<uint64_t>(view + 8, base + 0x1a000);
            Put<uint32_t>(view + 0x10, 2);
            Put<uint32_t>(view + 0x50, 3);
            MonadoDpsActionPrompt(&prompt, true);
            const auto queue = [&](int slot) {
                artInputs[0].request = slot;
                artInputs[0].requestPalette = ui;
                artInputs[0].requestedAt = GetTickCount64();
                return MonadoDpsArtShortcut(&battlePalette);
            };
            Put<uint32_t>(NativeArtOrder + 2 * 4, 3);
            Put<uint16_t>(ui + 0xc8 + 3 * 0x10, 16);
            assert(queue(7) == -1 && queue(2) == 2 && queue(8) == 8);
            artInputs[0] = {};
            Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, PadB); MonadoDpsController(&controllerSample);
            assert(Guest<uint64_t>(base + 0x16108) == PadB && artInputs[0].request == -1);
            assert(ArtHintBank(GetTickCount64()) == ArtBankDirections);
            Put<uint32_t>(view + 0x10, 0);
            Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, PadB); MonadoDpsController(&controllerSample);
            assert(Guest<uint64_t>(base + 0x16108) == 0 && artInputs[0].request == 7);
            Put<uint64_t>(prompt.x[0] + 0xe0, base + 0x19000);
            MonadoDpsQte(&prompt, true);
            assert(queue(8) == -1 && !ArtHintBank(GetTickCount64()));
            Put<uint64_t>(base + 0x16108, PadB | y); MonadoDpsController(&controllerSample);
            assert(Guest<uint64_t>(base + 0x16108) == (PadB | y) && !artInputs[0].armed);
            // End input immediately, without hiding the circle or clearing
            // its published owner (the successful result animation is live).
            Put<uint64_t>(prompt.x[0] + 0xe0, prompt.x[0] + 0xd8);
            assert(!NativeTimingCircle() && nativeQteOwner == prompt.x[0]);
            MonadoDpsArtShortcut(&battlePalette);
            Put<uint64_t>(base + 0x16108, PadB | y);
            MonadoDpsController(&controllerSample);
            assert(artInputs[0].request == -1); // Held QTE press cannot cast an art.
            Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, PadLeft); MonadoDpsController(&controllerSample);
            assert(artInputs[0].request == 0 && ArtHintBank(GetTickCount64()) == ArtBankDirections);
            assert(MonadoDpsArtShortcut(&battlePalette) == 0);
            // Reusing this model for a second prompt must reacquire ownership.
            Put<uint64_t>(prompt.x[0] + 0xe0, base + 0x19000);
            Put<uint64_t>(base + 0x16108, PadB); MonadoDpsController(&controllerSample);
            assert(NativeTimingCircle() && Guest<uint64_t>(base + 0x16108) == PadB);
            MonadoDpsQte(&prompt, false);
            MonadoDpsActionPrompt(&prompt, false);
        }
        {
            // Prompt opens while the overlay still reports gameplay and a
            // two-trigger center request is queued. Return raw buttons and
            // discard that request immediately, then require a fresh press.
            Put<uint64_t>(base + 0x1e040, base + 0x1f000);
            for (const unsigned group : {0U, 17U}) {
                artInputs[0] = {};
                artInputs[0].centerBypass = true;
                artInputs[0].request = 9;
                artInputs[0].requestPalette = ui;
                artInputs[0].requestedAt = GetTickCount64();
                Put<uint32_t>(base + 0x1f010 + group * 4, 1);
                Put<uint64_t>(base + 0x16108, PadB | ArtTriggers);
                MonadoDpsController(&controllerSample);
                assert(Guest<uint64_t>(base + 0x16108) == (PadB | ArtTriggers));
                assert(!artInputs[0].armed && !artInputs[0].centerBypass && artInputs[0].request == -1);
                assert(MonadoDpsArtShortcut(&battlePalette) == -1);
                // Menus receive each ordinary button without the LT+RT bypass.
                const auto quickPreference = quickArtsRequested.load();
                for (const auto nativeButton : {ArtFaceButtons[0], ArtFaceButtons[1],
                        ArtFaceButtons[2], ArtFaceButtons[3], PadLeft, PadUp, PadDown, PadRight}) {
                    Put<uint64_t>(base + 0x16108, 0);
                    MonadoDpsController(&controllerSample);
                    Put<uint64_t>(base + 0x16108, nativeButton);
                    MonadoDpsController(&controllerSample);
                    assert(Guest<uint64_t>(base + 0x16108) == nativeButton);
                    assert(artInputs[0].request == -1 && !artInputs[0].centerBypass);
                }
                assert(quickArtsRequested == quickPreference);
                Put<uint32_t>(base + 0x1f010 + group * 4, 0);
                MonadoDpsArtShortcut(&battlePalette);
                Put<uint64_t>(base + 0x16108, PadB);
                MonadoDpsController(&controllerSample);
                assert(artInputs[0].request == -1);
                Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
                Put<uint64_t>(base + 0x16108, PadLeft); MonadoDpsController(&controllerSample);
                assert(artInputs[0].request == 0);
                assert(MonadoDpsArtShortcut(&battlePalette) == 0); // Automatic resume, no toggle/chord.
            }
            Put<uint64_t>(base + 0x1e040, 0);
            // Engage focus is set before the palette transitions out of phase 0.
            Put<uint64_t>(0x7100BD33E8ULL, base + 0xb30);
            Put<int32_t>(base + 0xb30, 10);
            Put<uint64_t>(base + 0x2300 + 10 * 8, base + 0x1c000);
            Put<uint64_t>(base + 0x1c040, base + 0x1d008);
            Put<uint32_t>(ui + 0x1c4, 0);
            Put<uint32_t>(base + 0x1d7d0, 0);
            assert(!NativeBattleFocus() && !OrdinaryArtPalette(ui));
            Put<uint32_t>(base + 0x1d7d0, 1);
            assert(NativeBattleFocus() && OrdinaryArtPalette(ui));
            artInputs[0] = {};
            MonadoDpsArtShortcut(&battlePalette);
            Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, PadLeft); MonadoDpsController(&controllerSample);
            assert(artInputs[0].request == 0 && ArtHintBank(GetTickCount64()) == ArtBankDirections);
            assert(MonadoDpsArtShortcut(&battlePalette) == 0); // Native validation reached before approach/auto-attack.
            Put<uint32_t>(base + 0x1d7d0, 0);
            assert(!OrdinaryArtPalette(ui) && !ArtHintBank(GetTickCount64()));
            // Engaged/approaching, before any damage event: a selected center
            // subcommand must not prevent ordinary Arts or their prompts.
            Put<uint32_t>(ui + 0x1c4, 2);
            Put<uint32_t>(ui + 0x1cc, 2);
            assert(OrdinaryArtPalette(ui));
            artInputs[0] = {};
            MonadoDpsArtShortcut(&battlePalette);
            Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, PadLeft); MonadoDpsController(&controllerSample);
            assert(artInputs[0].request == 0 && ArtHintBank(GetTickCount64()) == ArtBankDirections);
            assert(MonadoDpsArtShortcut(&battlePalette) == 0);
            // RT can open the native party bank before LT joins the chord.
            Put<uint32_t>(ui + 0x54, 0x41);
            MonadoDpsArtShortcut(&battlePalette);
            assert(!executablePalette() && LiveDirectPalette() == ui);
            Put<uint64_t>(base + 0x16108, zr); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, ArtTriggers); MonadoDpsController(&controllerSample);
            assert(Guest<uint64_t>(base + 0x16108) == 0 && artInputs[0].request == 9);
            assert(MonadoDpsArtShortcut(&battlePalette) == 9);
            Put<uint32_t>(ui + 0x54, 1);
            Put<uint32_t>(ui + 0x1cc, 0);
            Put<uint32_t>(ui + 0x1c4, 1);
            for (const uint32_t modifierFlags : {5U, 0x41U}) {
                artInputs[0] = {};
                Put<uint32_t>(ui + 0x54, modifierFlags);
                MonadoDpsArtShortcut(&battlePalette);
                const auto trigger = modifierFlags == 5 ? zl : zr;
                Put<uint64_t>(base + 0x16108, trigger); MonadoDpsController(&controllerSample);
                Ctx modifier{}; modifier.x[0] = ui; modifier.x[1] = 1;
                MonadoDpsDirectModifier(&modifier);
                assert(modifier.x[1] == 1); // Single-trigger stock camera/party remains native.
                Put<uint64_t>(base + 0x16108, ArtTriggers); MonadoDpsController(&controllerSample);
                assert(Guest<uint64_t>(base + 0x16108) == 0 && artInputs[0].request == 9);
                assert(artInputs[0].centerBypass); // Live routing ignores lock and stale render age.
                modifier.x[1] = 1; MonadoDpsDirectModifier(&modifier);
                assert(modifier.x[1] == 0); // Chord owns both native modifier setters.
                if (modifierFlags == 5) {
                    artInputs[0].requestedAt -= 300; // Focus-only navigation survives camera close animation.
                    assert(MonadoDpsArtShortcut(&battlePalette) == -1 && artInputs[0].request == 9);
                    Put<uint32_t>(ui + 0x54, 1); // Native camera setter unlocks before focus executes.
                }
                assert(MonadoDpsArtShortcut(&battlePalette) == 9 && artInputs[0].request == -1);
                Put<uint64_t>(base + 0x16108, trigger | PadUp); MonadoDpsController(&controllerSample);
                assert(Guest<uint64_t>(base + 0x16108) == PadUp);
                modifier.x[1] = 1; MonadoDpsDirectModifier(&modifier);
                assert(modifier.x[1] == 0); // Staggered release cannot reopen a stock modifier menu.
                Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
                modifier.x[1] = 1; MonadoDpsDirectModifier(&modifier);
                assert(modifier.x[1] == 1);
                Put<uint32_t>(ui + 0x54, 1);
            }
            // The setter can publish ownership before the next palette update.
            artInputs[0] = {}; artCapturePalette = 0;
            artInputs[0].previous = ArtTriggers; artInputs[0].sampledAt = GetTickCount64();
            Ctx early{}; early.x[0] = ui; early.x[1] = 1;
            MonadoDpsDirectModifier(&early);
            assert(early.x[1] == 0 && artInputs[0].request == 9 && LiveDirectPalette() == ui);
            assert(MonadoDpsArtShortcut(&battlePalette) == 9);
            artInputs[0] = {};
            // Quest result appears while a shortcut is still held/captured.
            artInputs[0] = {};
            MonadoDpsArtShortcut(&battlePalette);
            Put<uint64_t>(base + 0x16108, 0); MonadoDpsController(&controllerSample);
            Put<uint64_t>(base + 0x16108, a); MonadoDpsController(&controllerSample);
            assert(artInputs[0].request == 8 && artInputs[0].suppressed == a);
            Ctx quest{}; quest.x[0] = base + 0x1b000;
            Put<uint64_t>(quest.x[0] + 8, base + 0x1c000);
            MonadoDpsQuestPrompt(&quest, true);
            assert(!NativeQuestPrompt()); // Constructed/populated but not showing.
            Put<uint8_t>(quest.x[0] + 0x19, 1);
            assert(NativeQuestPrompt() && ReadHudState(true) == HudState::Menu);
            assert(ReadHudState(false) == HudState::Menu && !ArtHintBank(GetTickCount64()));
            Put<uint64_t>(base + 0x16108, a); MonadoDpsController(&controllerSample);
            assert(Guest<uint64_t>(base + 0x16108) == a && artInputs[0].request == -1);
            assert(MonadoDpsArtShortcut(&battlePalette) == -1 && !executablePalette());
            Put<uint8_t>(quest.x[0] + 0x19, 0);
            Put<uint8_t>(quest.x[0] + 0x1b, 1);
            assert(NativeQuestPrompt()); // Closing animation still owns input.
            Put<uint8_t>(quest.x[0] + 0x1b, 0);
            assert(!NativeQuestPrompt() && ReadHudState(true) == HudState::Gameplay);
            MonadoDpsArtShortcut(&battlePalette);
            Put<uint64_t>(base + 0x16108, a); MonadoDpsController(&controllerSample);
            assert(artInputs[0].request == -1); // No delayed Art when the quest closes.
            MonadoDpsQuestPrompt(&quest, false);
        }
        TakeControllerInput(false, false, GetTickCount64());
        assert(!executablePalette() && !artInputs[0].previousPalette && artInputs[0].request == -1);
        controllerAllowed.store(true);
        QuickArtsForTest(false);
        artInputs[0] = {};
        artInputs[0].suppressed = PadLeft | y;
        Put<uint64_t>(base + 0x1000 + 0x150, 0x2000);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1 && !executablePalette());
        Put<uint64_t>(base + 0x1000 + 0x150, 0);
        Put<uint32_t>(ui + 0x54, 0x41);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1 && !executablePalette());
        Put<uint32_t>(ui + 0x54, 1);
        Put<uint32_t>(ui + 0x1c4, 0);
        assert(MonadoDpsArtShortcut(&battlePalette) == -1 && !executablePalette());
        features.store(0);
        Put<uint64_t>(base + 0x16108, PadLeft | y);
        MonadoDpsController(&controllerSample);
        assert(Guest<uint64_t>(base + 0x16108) == 0); // Turning off preserves suppression until release.
        MonadoDpsController(&controllerSample);
        Put<uint64_t>(base + 0x16108, PadLeft);
        MonadoDpsController(&controllerSample);
        assert(Guest<uint64_t>(base + 0x16108) == PadLeft);
        controllerAllowed.store(false);
        features.store(previousFeatures);
        meter = savedMeter;
    }

    Put<uint64_t>(flags, 1ULL << 35);
    assert(ReadHudState(true) == HudState::Menu);
    assert(ReadHudState(false) == HudState::Menu);
    Put<uint64_t>(flags, 0);
    const auto inputFlags = base + 0x1000 + 0x204;
    for (unsigned bit : {3, 4, 5, 23}) {
        Put<uint32_t>(inputFlags, 1U << bit);
        assert(ReadHudState(true) == HudState::Gameplay);
    }
    Put<uint32_t>(inputFlags, 0);

    for (unsigned bit : {17, 18, 23, 25}) {
        Put<uint64_t>(flags, 1ULL << bit);
        assert(ReadHudState(true) == HudState::Event);
        assert(ReadHudState(false) == HudState::Gameplay);
    }
    Put<uint64_t>(flags, 1ULL << 19);
    assert(ReadHudState(true) == HudState::Gameplay);

    Put<uint64_t>(0x7100bd34a0ULL, base + 0xb08);
    Put<int32_t>(base + 0xb08, 4);
    Put(base + 0x2300 + 32, base + 0x5000);
    const auto runner = base + 0x6000;
    Put(base + 0x5000 + 0x60, runner);
    Put<int32_t>(runner + 0x250, 1);
    Put(runner + 0x70, runner + 0x70);
    Put(runner + 0x50, base + 0x7008);
    Put(base + 0x7008, runner + 0x50);
    Put(base + 0x7000, base + 0x7100);
    Put(base + 0x7110, 0x71005c4df0ULL);
    assert(ReadHudState(true) == HudState::Gameplay);
    Put(runner + 0x70, base + 0x7008);
    Put(base + 0x7008, runner + 0x70);
    for (auto getter : {0x71005c4df0ULL, 0x71005b9220ULL, 0x71005b8710ULL,
                        0x71005b2f40ULL, 0x71005be6e0ULL, 0x71005c80d0ULL, 0x71005c8110ULL}) {
        Put(base + 0x7110, getter);
        assert(ReadHudState(true) == HudState::Waiting);
    }
    Put(base + 0x7110, 0x71005b3cc0ULL);
    assert(ReadHudState(true) == HudState::Menu);
    Put(runner + 0x88, base + 0x7000);
    assert(ReadHudState(true) == HudState::Gameplay);
    Put(runner + 0x70, runner + 0x70);
    assert(ReadHudState(true) == HudState::Gameplay);
    MonadoDpsTrialShop(true);
    assert(ReadHudState(true) == HudState::Menu);
    assert(ReadHudState(false) == HudState::Menu);
    MonadoDpsTrialShop(true);
    MonadoDpsTrialShop(false);
    assert(ReadHudState(true) == HudState::Menu);
    MonadoDpsTrialShop(false);
    assert(ReadHudState(true) == HudState::Gameplay);
    assert(Snapshot().actors[0].damage == 50);

    // The loading panel can outlive the active loading sequence.
    const auto transitionFlags = base + 0x1000 + 0x7c0 + 0x7e0;
    Put<uint32_t>(transitionFlags, 1u << 6);
    assert(ReadHudState(false) == HudState::Waiting);
    Put<uint32_t>(transitionFlags, 1u << 7);
    assert(ReadHudState(true) == HudState::Gameplay);
    Put<uint32_t>(transitionFlags, 0);

    Put<uint64_t>(0x7100bd34e0ULL, base + 0xb10);
    Put<int32_t>(base + 0xb10, 6);
    Put(base + 0x2300 + 48, base + 0x7200);
    Put(base + 0x7240, base + 0x7300);
    Put<float>(base + 0x7370, 1.0F);
    assert(ReadHudState(false) == HudState::Waiting);
    Put<float>(base + 0x7370, 0.5F);
    assert(ReadHudState(true) == HudState::Gameplay);
    Put<float>(base + 0x7370, 0.0F);

    // The native hook reads the equipped bank for the current AI party
    // slot, and discards samples from a previous formation or world.
    constexpr uint64_t formationAddress = base + 0x9000;
    constexpr uint64_t owner = base + 0x8000;
    constexpr uint64_t battle = owner + 0x60;
    constexpr uint64_t world = base + 0x1000;
    Put<uint64_t>(0x7100bd0c30ULL, base + 0xb08);
    Put<int32_t>(base + 0xb08, 5);
    Put(base + 0x2300 + 40, formationAddress - 0x1545e0);
    Put(formationAddress, std::array<uint16_t, 3>{1, 2, 4});
    Put<uint64_t>(formationAddress + 0x18, 3);
    Put<uint64_t>(owner, 0x7100baf8e0ULL);
    Put(owner + 8, base + 0x9500);
    Put(base + 0x9508, base + 0x9600);
    Put(base + 0x9638, base + 0x100);
    Put<uint64_t>(battle, 0x7100baf240ULL);
    Put<uint32_t>(battle + 8, 2);
    Put<int32_t>(battle + 0x0c, 1);
    std::array<EquippedArt, 9> arts{};
    arts[0].id = arts[1].id = arts[2].id = arts[3].id = arts[4].id = arts[5].id = 21;
    for (auto& art : arts) {
        art.total = 20;
        art.equipped = 1;
        art.reaction = 16;
    }
    arts[1].remaining = 6.25F;
    arts[2].remaining = 4.5F;
    arts[3].equipped = 0;
    arts[4].flags = 4; // Live Wild Down (Art 21) uses rate-adjusted recast.
    arts[4].remaining = 2.25F;
    arts[5].reaction = 15;
    Put(battle + 0x190 + 0x480, arts);
    Ctx cooldownContext{};
    cooldownContext.x[20] = owner;
    MonadoDpsObserveWorld(world);
    MonadoDpsCompanionCooldowns(&cooldownContext);
    const auto cooldowns = Snapshot().cooldowns;
    assert(cooldowns[0].character == 2 && cooldowns[1].character == 0);
    assert(cooldowns[0].combos[0].equipped == 0);
    assert((cooldowns[0].combos[1] == ComboCooldown{2.25F, 3, 0, ComboState::Cooling}));
    assert((cooldowns[0].combos[2] == ComboCooldown{0, 1, 1, ComboState::Ready}));
    std::array<EquippedArt, 9> shulk{};
    shulk[0] = EquippedArt{.id = 2, .reaction = 18, .equipped = 1, .flags = 12};
    shulk[1] = EquippedArt{.id = 18, .remaining = 0, .total = 30, .reaction = 18, .equipped = 1, .flags = 4};
    assert((SummarizeComboArts(shulk, false)[0] == ComboCooldown{0, 1, 1, ComboState::Ready}));
    shulk[2] = EquippedArt{.id = 15, .remaining = 2, .total = 15, .reaction = 18, .equipped = 1};
    const auto duplicate = SummarizeComboArts(shulk, false)[0];
    wchar_t label[48]{};
    FormatComboLabel(label, duplicate);
    assert(std::wstring_view(label) == L"1/2 ready");
    FormatComboLabel(label, cooldowns[0].combos[2]);
    assert(!*label); // A single ready Art gets an icon only.
    std::array<EquippedArt, 9> dunban{};
    dunban[1] = EquippedArt{.id = 46, .total = 8, .equipped = 1};
    dunban[2] = EquippedArt{.id = 50, .remaining = 6, .total = 20, .reaction = 16, .equipped = 1};
    dunban[3] = EquippedArt{.id = 59, .total = 120, .equipped = 1};
    const auto dunbanCombos = SummarizeComboArts(dunban, false);
    assert(dunbanCombos[0].state == ComboState::NeedsSetup);
    assert((dunbanCombos[1] == ComboCooldown{6, 2, 0, ComboState::Cooling}));
    assert(SummarizeComboArts(dunban, true)[0].state == ComboState::Ready);
    std::array<EquippedArt, 9> riki{};
    riki[1] = EquippedArt{.id = 86, .total = 60, .reaction = 227, .equipped = 1};
    const auto rolyPoly = SummarizeComboArts(riki, false)[1];
    assert((rolyPoly == ComboCooldown{0, 1, 0, ComboState::Chance}));
    FormatComboLabel(label, rolyPoly);
    assert(std::wstring_view(label) == L"Chance");
    riki[1].remaining = 3;
    assert(SummarizeComboArts(riki, false)[1].state == ComboState::Cooling);
    const int oneCooldownRow = CooldownHeaderHeight + CooldownRowHeight + 5;
    assert(PanelHeight(3, false, true, cooldowns) == OverlayPixels(
        StatsHeight(3, false) + FooterHeight + oneCooldownRow));
    std::array<char, 192> enemyText{"Little Vang"};
    Put(base + 0xa000, enemyText);
    Ctx enemyContext{};
    enemyContext.x[0] = base + 0xa000;
    meter = {};
    MonadoDpsEnemyName(&enemyContext);
    assert(!selectedEnemyName[0]);
    MonadoDpsReadingEnemyName(true);
    MonadoDpsEnemyName(&enemyContext);
    MonadoDpsReadingEnemyName(false);
    assert(!Snapshot().enemyName[0]);
    Start(GetTickCount64());
    assert(std::wstring_view{Snapshot().enemyName.data()} == L"Little Vang");
    Finish(GetTickCount64());
    enemyText = {"Lake Flamii"};
    Put(base + 0xa000, enemyText);
    MonadoDpsReadingEnemyName(true);
    MonadoDpsEnemyName(&enemyContext);
    MonadoDpsReadingEnemyName(false);
    assert(std::wstring_view{Snapshot().enemyName.data()} == L"Little Vang");
    Start(GetTickCount64());
    assert(std::wstring_view{Snapshot().enemyName.data()} == L"Lake Flamii");
    SetFeatures(CooldownFeature);
    assert(!Snapshot().showDamage && Snapshot().cooldowns[0].character == 2);
    assert(PanelHeight(0, false, false, cooldowns, false) == OverlayPixels(HeaderHeight + oneCooldownRow));
    SetFeatures(DamageFeature);
    assert(Snapshot().showDamage && !Snapshot().cooldowns[0].character);
    SetFeatures(DamageFeature | CooldownFeature);
    MonadoDpsCompanionCooldowns(&cooldownContext);
    Put(formationAddress, std::array<uint16_t, 3>{2, 1, 4});
    MonadoDpsCompanionCooldowns(&cooldownContext);
    assert(!Snapshot().cooldowns[0].character);
    assert(latestCooldowns[0].character == 2);
    Put(formationAddress, std::array<uint16_t, 3>{1, 2, 4});
    latestCooldowns[0].sampledAt = GetTickCount64() - 501;
    assert(Snapshot().cooldowns[0].combos == cooldowns[0].combos);
    Put(formationAddress, std::array<uint16_t, 3>{1, 7, 4});
    Put<uint32_t>(battle + 8, 7);
    std::array<EquippedArt, 9> melia{};
    melia[1] = EquippedArt{.id = 107, .total = 25, .reaction = 4, .equipped = 1};
    melia[2] = EquippedArt{.id = 115, .total = 40, .equipped = 1};
    Put(battle + 0x190 + 0x480, melia);
    MonadoDpsCompanionCooldowns(&cooldownContext);
    auto topple = Snapshot().cooldowns[0].combos[1];
    assert((topple == ComboCooldown{0, 1, 0, ComboState::NeedsSetup}));
    FormatComboLabel(label, topple);
    assert(std::wstring_view(label) == L"Needs setup");
    constexpr uint64_t meliaStatusWord = formationAddress + 6 * 0x3488 + 0x1f8 + 6 * 4;
    Put<uint32_t>(meliaStatusWord, 2);
    latestCooldowns[0].sampledAt = GetTickCount64() - 100;
    MonadoDpsCompanionCooldowns(&cooldownContext);
    assert((Snapshot().cooldowns[0].combos[1] == ComboCooldown{0, 1, 1, ComboState::Ready}));
    Put<uint32_t>(meliaStatusWord, 0);
    latestCooldowns[0].sampledAt = GetTickCount64() - 100;
    MonadoDpsCompanionCooldowns(&cooldownContext);
    assert(Snapshot().cooldowns[0].combos[1].state == ComboState::NeedsSetup);
    MonadoDpsObserveWorld(world + 0x10000);
    assert(!Snapshot().cooldowns[0].character);
    std::puts("PASS: direct Arts input, mapped prompts, diamond layout, placement, visibility, damage stats, and companion recast snapshots");
}
