#include "../src/xeno_dps.cpp"
#include <cassert>
#include <set>

int main() {
    constexpr int gap = 16;
    constexpr int heading = 26;
    constexpr int width = PanelWidth * 2 + gap;
    const int secondRow = heading + PanelHeight(7, false, false) + gap;
    const int height = secondRow + heading + PanelHeight(6, false, false);
    BITMAPINFO info{};
    auto& dib = info.bmiHeader;
    dib.biSize = sizeof(dib);
    dib.biWidth = width;
    dib.biHeight = -height;
    dib.biPlanes = 1;
    dib.biBitCount = 32;
    dib.biCompression = BI_RGB;
    dib.biSizeImage = width * height * 4;
    const HDC dc = CreateCompatibleDC(nullptr);
    void* pixels = nullptr;
    const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    assert(dc && bitmap && pixels);
    const auto oldBitmap = SelectObject(dc, bitmap);
    Fill(dc, {0, 0, width, height}, RGB(30, 25, 22));
    const auto font = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    const auto oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);

    std::set<COLORREF> colors;
    std::set<Glyph> glyphs;
    const auto drawRoster = [&](int left, int top, const wchar_t* title, std::initializer_list<uint16_t> characters) {
        DrawTextLine(dc, title, {left + 12, top, left + PanelWidth, top + heading}, DT_LEFT, RGB(238, 222, 198));
        Meter demo{};
        demo.started = 1000;
        demo.ended = 21000;
        for (uint16_t character : characters) {
            const auto style = StyleFor(character);
            assert(colors.insert(style.color).second && glyphs.insert(style.glyph).second);
            const auto row = demo.actorCount++;
            demo.actors[row] = {row + 1, 12000 - row * 750, character, 1600 - row * 90, 50, 13 - row};
        }
        BarAnimation bars;
        UpdateBars(demo, bars, 21000);
        const int panelHeight = PanelHeight(demo.actorCount, false, false);
        const HDC panel = CreateCompatibleDC(dc);
        const auto panelBitmap = CreateCompatibleBitmap(dc, PanelWidth, panelHeight);
        assert(panel && panelBitmap);
        const auto oldPanel = SelectObject(panel, panelBitmap);
        const RECT area{0, 0, PanelWidth, panelHeight};
        Fill(panel, area, RGB(30, 25, 22));
        DrawMeter(panel, area, demo, bars, 22000, false, false);
        BitBlt(dc, left, top + heading, PanelWidth, panelHeight, panel, 0, 0, SRCCOPY);
        SelectObject(panel, oldPanel);
        DeleteObject(panelBitmap);
        DeleteDC(panel);
    };
    drawRoster(0, 0, L"Main party", {1, 2, 3, 4, 5, 6, 7});
    drawRoster(PanelWidth + gap, 0, L"Guests and Future Connected", {11, 9, 10, 14, 15, 0});
    drawRoster(0, secondRow, L"Ponspectors", {16, 17, 18, 19, 20, 21});
    drawRoster(PanelWidth + gap, secondRow, L"Ponspectors (continued)", {22, 23, 24, 25, 26, 27});
    assert(colors.size() == 25 && glyphs.size() == 25);
    for (auto [alternate, original] : {std::pair{8, 3}, std::pair{12, 4}, std::pair{13, 4}}) {
        assert(StyleFor(alternate).color == StyleFor(original).color);
        assert(StyleFor(alternate).glyph == StyleFor(original).glyph);
    }

    GdiFlush();
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(dib);
    file.bfSize = file.bfOffBits + dib.biSizeImage;
    auto* output = std::fopen("dps-roster-preview.bmp", "wb");
    assert(output);
    std::fwrite(&file, sizeof(file), 1, output);
    std::fwrite(&dib, sizeof(dib), 1, output);
    std::fwrite(pixels, dib.biSizeImage, 1, output);
    std::fclose(output);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteObject(font);
    DeleteObject(bitmap);
    DeleteDC(dc);
}
