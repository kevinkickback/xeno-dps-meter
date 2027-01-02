// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error "Overlay tests require assertions."
#endif

int main() {
    using namespace xeno_overlay;
    Settings settings;
    for (const bool editing : {false, true}) {
        unlocked = editing;
        assert(HudProc(nullptr, WM_NCHITTEST, 0, 0) == HTTRANSPARENT);
        assert(HudProc(nullptr, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE);
    }
    unlocked = false;
    assert(MeterRenderFactor(333) == 3 && MeterRenderFactor(499) == 2);
    assert(MeterRenderFactor(998) == 1 && MeterRenderFactor(1) == 4 && MeterRenderFactor(0) == 1);
    for (const int h : {720, 1080, 1440, 2160}) {
        const auto g = Calculate({0, 0, h * 16 / 9, h}, LayoutWidth, 157, settings);
        assert(g.width == int(std::lround(416 * 1.2 * h / 1080.0)));
        assert(g.position.x >= 0 && g.position.y >= 0);
        assert(g.position.x + g.width <= g.viewport.right);
        assert(g.position.y + g.height <= g.viewport.bottom);
    }
    const auto normal = Calculate({0, 0, 1920, 1080}, LayoutWidth, 157, settings);
    assert(normal.width == 499 && normal.height == 188 && normal.position.x == 16);
    assert(normal.position.y + normal.height == 1064);
    const auto wide = Viewport({0, 0, 3440, 1440}, true);
    assert(wide.left == 440 && wide.right == 3000 && wide.bottom == 1440);
    const auto tall = Viewport({0, 0, 1920, 1200}, true);
    assert(tall.top == 60 && tall.bottom == 1140);
    assert(Viewport({0, 0, 3440, 1440}, false).left == 0);
    assert(Calculate({}, LayoutWidth, 157, settings).width == 0);
    for (const int zoom : {60, 100, 160}) for (const int h : {1, 180, 720, 2160}) {
        settings.zoom = zoom;
        const auto g = Calculate({0, 0, h, h}, LayoutWidth, 1200, settings);
        assert(g.width > 0 && g.width <= h && g.height > 0 && g.height <= h);
    }
    settings = {100, 10000, 10000, true};
    auto g = Calculate(wide, LayoutWidth, 157, settings);
    assert(g.position.x + g.width == wide.right && g.position.y + g.height == wide.bottom);
    Place(settings, g, {wide.left + 123, 234});
    auto placed = Calculate(wide, LayoutWidth, 157, settings);
    assert(std::abs(placed.position.x - (wide.left + 123)) <= 1 && std::abs(placed.position.y - 234) <= 1);
    const auto saved = settings;
    auto collapsed = Calculate({0, 0, 1, 1}, LayoutWidth, 157, settings);
    Place(settings, collapsed, {0, 0});
    assert(settings.u == saved.u && settings.v == saved.v);

    const auto path = std::filesystem::temp_directory_path() / ("xeno-layout-" + std::to_string(GetCurrentProcessId()) + ".ini");
    std::wcsncpy(settingsFile, path.c_str(), std::size(settingsFile) - 1);
    std::ofstream(path) << "[Overlay]\nX=700\nY=91\nDpsMeter=0\n[Controls]\nQuickArts=0\n";
    panelPosition = {700, 91};
    LoadLayout();
    assert(!layoutMigrated);
    MigrateLayout({}, {}, 157);
    assert(!layoutMigrated); // No migration while minimized.
    MigrateLayout({0, 0, 1920, 1080}, {0, 0, 1920, 1080}, 157);
    assert(layoutMigrated && overlayLayout.custom);
    auto migrated = Calculate({0, 0, 1920, 1080}, LayoutWidth, 157, overlayLayout);
    assert(std::abs(migrated.position.x - 529) <= 1 && std::abs(migrated.position.y - 91) <= 1);
    overlayLayout.zoom = 145;
    assert(SaveLayout());
    const auto expectedU = overlayLayout.u;
    LoadLayout();
    assert(layoutMigrated && overlayLayout.zoom == 145 && overlayLayout.u == expectedU);
    MigrateLayout({0, 0, 3840, 2160}, {0, 0, 3840, 2160}, 157);
    assert(overlayLayout.u == expectedU);
    assert(GetPrivateProfileIntW(L"Overlay", L"X", 0, settingsFile) == 700);
    assert(GetPrivateProfileIntW(L"Overlay", L"DpsMeter", 1, settingsFile) == 0);
    assert(GetPrivateProfileIntW(L"Controls", L"QuickArts", 1, settingsFile) == 0);
    std::ofstream(path) << "[Overlay]\nLayoutVersion=1\nPositionU=99999\nPositionV=5\nCustomPosition=1\nScalePercent=999\n";
    LoadLayout();
    assert(!layoutMigrated && overlayLayout.zoom == 160);
    panelPosition = {DefaultX, DefaultY};
    MigrateLayout({0, 0, 1920, 1080}, {0, 0, 1920, 1080}, 157);
    assert(!overlayLayout.custom);
    settingsFile[0] = 0;
    std::filesystem::remove(path);

    Meter data{};
    data.started = 1000; data.lastHit = 2000; data.active = true;
    assert(ElapsedSeconds(data, 3000) == 2 && ElapsedSeconds(data, 5000) == 4);
    assert(ElapsedSeconds(data, 500) == 0);
    data.active = false; data.ended = 1250;
    assert(ElapsedSeconds(data, 10000) == .25); // Preserve subsecond durations.
    data.ended = data.started;
    assert(ElapsedSeconds(data, 10000) == 0);
    meter = {}; Start(1000); meter.lastHit = 2000; Finish(4000); Finish(8000);
    assert(meter.ended == 4000 && ElapsedSeconds(meter, 9000) == 3);
    meter = {}; Start(1000); meter.lastHit = 2000; Finish(meter.lastHit);
    assert(ElapsedSeconds(meter, 9000) == 1);
    features = DamageFeature;
    const auto endEvent = GetTickCount64();
    meter = {}; Start(endEvent - 2000); meter.lastHit = endEvent - 1500;
    MonadoDpsBattleResult();
    assert(!meter.active && meter.ended >= endEvent && meter.ended > meter.lastHit);
    const auto ended = meter.ended;
    MonadoDpsBattleResult(); assert(meter.ended == ended);
    ControllerShortcuts pad;
    pad.moving = true;
    assert(!(pad.Update(1ULL << 7, 1000) & (1ULL << 7)) && pad.zoom == 5);
    pad.Update(1ULL << 7, 1001); assert(pad.zoom == 5);
    pad.Update(0, 1100); pad.Update(1ULL << 6, 1200); assert(pad.zoom == 0);
    std::puts("PASS: overlay scaling, viewport anchors, migration, zoom and elapsed timing");
}
