#include "../src/xeno_dps.cpp"
#include <cassert>

int main(int argc, char** argv) {
    const auto outputPath = std::filesystem::absolute("dps-all-stats-preview.bmp");
    if (argc == 2) {
        std::filesystem::current_path(argv[1]);
        const auto icons = LoadInstalledComboIcons();
        assert(icons.loaded);
        constexpr auto center = (StatusSize / 2) * StatusSize + StatusSize / 2;
        for (unsigned i = 0; i < icons.ready.size(); ++i) {
            assert(icons.ready[i][center] != icons.cooling[i][center]);
            assert(icons.ready[i] != icons.ready[(i + 1) % icons.ready.size()]);
        }
    }
    Meter demo{};
    demo.started = 1000;
    demo.lastHit = 40300;
    demo.active = true;
    demo.actorCount = 3;
    demo.actors[0] = {100, 55267, 1, 6184, 52, 11};
    demo.actors[1] = {200, 17384, 2, 2129, 34, 3};
    demo.actors[2] = {300, 33690, 7, 4292, 47, 8};

    BarAnimation motion;
    auto order = UpdateBars(demo, motion, 1000);
    assert(order[0] == 0 && order[1] == 2 && order[2] == 1);
    assert(motion.moving && motion.widths[0] > 0 && motion.widths[0] < 1);
    UpdateBars(demo, motion, 2000);
    assert(!motion.moving && motion.widths[0] == 1);
    const auto previousWidth = motion.widths[2];
    demo.actors[0].damage *= 2;
    UpdateBars(demo, motion, 2048);
    assert(motion.moving && motion.widths[2] < previousWidth && motion.widths[2] > previousWidth / 2);
    demo.actors[0].damage = 15000;
    order = UpdateBars(demo, motion, 2100);
    assert(order[0] == 2 && order[2] == 0);
    demo.started = 2100;
    demo.actorCount = 0;
    UpdateBars(demo, motion, 2150);
    assert(!motion.moving && motion.widths[0] == 0 && motion.widths[2] == 0);

    demo.started = 1000;
    demo.ended = demo.lastHit;
    demo.active = false;
    demo.actorCount = 3;
    demo.actors[0].damage = 55267;
    constexpr std::wstring_view enemy = L"Lake Flamii";
    std::copy(enemy.begin(), enemy.end(), demo.enemyName.begin());
    demo.cooldowns[0].character = 1;
    demo.cooldowns[0].combos[0] = {0, 2, 1, ComboState::Ready};
    demo.cooldowns[0].combos[2] = {3.2F, 1, 0, ComboState::Cooling};
    demo.cooldowns[1].character = 7;
    demo.cooldowns[1].combos[1] = {0, 1, 0, ComboState::NeedsSetup};
    const int height = PanelHeight(demo.actorCount, false, false, demo.cooldowns);
    BITMAPINFO info{};
    auto& dib = info.bmiHeader;
    dib.biSize = sizeof(dib);
    dib.biWidth = PanelWidth;
    dib.biHeight = -height;
    dib.biPlanes = 1;
    dib.biBitCount = 32;
    dib.biCompression = BI_RGB;
    dib.biSizeImage = PanelWidth * height * 4;
    HDC dc = CreateCompatibleDC(nullptr);
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    assert(dc && bitmap && pixels);
    auto original = SelectObject(dc, bitmap);
    motion = {};
    UpdateBars(demo, motion, 1000);
    DrawMeter(dc, {0, 0, PanelWidth, height}, demo, motion, 2000, false, false);
    GdiFlush();
    assert(GetPixel(dc, 0, 0) != GetPixel(dc, 12, 2));
    assert(GetPixel(dc, 6, 8) != GetPixel(dc, 6, 25));
    const auto pixel = [&](int x, int y) { return GetPixel(dc, OverlayPixels(x), OverlayPixels(y)); };
    const int bar = RowTop + RowPitch(false) - 5;
    assert(pixel(270, bar) != pixel(270, bar + RowPitch(false)));
    assert(pixel(120, bar + RowPitch(false) * 2) != pixel(230, bar + RowPitch(false) * 2));
    assert(pixel(230, bar + RowPitch(false) * 2) == RGB(76, 63, 54));
    assert(pixel(230, bar + RowPitch(false) * 2 - 3) == RGB(48, 40, 34));
    const int firstCooldown = StatsHeight(demo.actorCount, false) + CooldownHeaderHeight;
    assert(pixel(21, RowTop + 12) == CharacterColor(1));
    assert(pixel(17, RowTop + 7) == PanelBackground);
    bool hasAntialiasedEdge = false;
    for (int y = OverlayPixels(RowTop + 7); y < OverlayPixels(RowTop + 16); ++y) {
        for (int x = OverlayPixels(17); x < OverlayPixels(26); ++x) {
            const auto color = GetPixel(dc, x, y);
            hasAntialiasedEdge |= color != PanelBackground && color != CharacterColor(1);
        }
    }
    assert(hasAntialiasedEdge);
    assert(pixel(21, firstCooldown + CooldownRowHeight / 2) == CharacterColor(1));
    assert(pixel(21, firstCooldown + CooldownRowHeight + CooldownRowHeight / 2) == CharacterColor(7));
    const auto hasText = [&](int left, int top, int right) {
        for (int y = top; y < top + CooldownRowHeight; ++y) {
            for (int x = left; x < right; ++x) {
                if (pixel(x, y) != RGB(48, 40, 34)) return true;
            }
        }
        return false;
    };
    assert(hasText(74, firstCooldown, 92));  // Break icon packs beside Shulk's name.
    assert(hasText(100, firstCooldown, 124));  // Duplicate Break readiness.
    assert(hasText(166, firstCooldown, 207));  // Daze cooldown.
    assert(hasText(77, firstCooldown + CooldownRowHeight, 94)); // Melia's Topple.
    assert(hasText(108, firstCooldown + CooldownRowHeight, 135)); // Needs setup badge.
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(dib);
    file.bfSize = file.bfOffBits + dib.biSizeImage;
    auto* output = _wfopen(outputPath.c_str(), L"wb");
    assert(output);
    std::fwrite(&file, sizeof(file), 1, output);
    std::fwrite(&dib, sizeof(dib), 1, output);
    std::fwrite(pixels, dib.biSizeImage, 1, output);
    std::fclose(output);
    SelectObject(dc, original);
    DeleteObject(bitmap);
    DeleteDC(dc);
    std::puts("PASS: entry, shrink, re-rank, reset, and offscreen GDI render");
}
