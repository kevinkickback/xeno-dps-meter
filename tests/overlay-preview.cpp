// SPDX-License-Identifier: GPL-3.0-or-later
// Render real GDI meter layouts offscreen, without starting either game.
#include "../src/xeno_dps.cpp"
#include <cassert>

int main() {
    Meter demo{};
    demo.started = 1000; demo.lastHit = 2000; demo.ended = 40300;
    demo.actorCount = 3;
    demo.actors[0] = {100, 55267, 1, 6184, 52, 11};
    demo.actors[1] = {200, 17384, 2, 2129, 34, 3};
    demo.actors[2] = {300, 33690, 7, 4292, 47, 8};
    std::wcscpy(demo.enemyName.data(), L"Lake Flamii");
    demo.cooldowns[0].character = 1;
    demo.cooldowns[0].combos[0] = {0, 1, 1, ComboState::Ready};
    demo.cooldowns[1].character = 7;
    demo.cooldowns[1].combos[1] = {0, 1, 0, ComboState::NeedsSetup};
    struct Preview { int height, zoom; bool dense, editing, damage; };
    constexpr Preview cases[]{{720,100,false,false,true},{1080,100,false,false,true},
        {1440,100,false,false,true},{2160,100,false,false,true},
        {1080,60,true,true,true},{1080,160,false,true,false}};
    unsigned index = 0;
    for (const auto c : cases) {
        demo.showDamage = c.damage;
        const auto g = xeno_overlay::Calculate({0,0,c.height*16/9,c.height}, LayoutWidth,
            LayoutHeight(3,c.dense,c.editing,demo.cooldowns,c.damage), {c.zoom});
        BITMAPINFO info{};
        auto& header = info.bmiHeader;
        header.biSize = sizeof(header); header.biWidth = g.width; header.biHeight = -g.height;
        header.biPlanes = 1; header.biBitCount = 32; header.biSizeImage = g.width * g.height * 4;
        const auto dc = CreateCompatibleDC(nullptr);
        void* pixels = nullptr;
        const auto bitmap = CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        assert(dc && bitmap && pixels);
        const auto old = SelectObject(dc,bitmap);
        const auto fontReport = [&](int factor) {
            const auto saved = SaveDC(dc);
            SetMapMode(dc, MM_ANISOTROPIC);
            SetWindowExtEx(dc, LayoutWidth, 100, nullptr);
            SetViewportExtEx(dc, g.width * factor, int(std::lround(100.0 * g.width * factor / LayoutWidth)), nullptr);
            const auto font = CreateFontW(-15,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            SelectObject(dc,font);
            wchar_t face[64]{}; TEXTMETRICW metrics{};
            GetTextFaceW(dc,64,face); GetTextMetricsW(dc,&metrics);
            std::printf("font viewport=%d zoom=%d render=%dx face=%ls TrueType=%d\n",
                c.height,c.zoom,factor,face,!!(metrics.tmPitchAndFamily&TMPF_TRUETYPE));
            RestoreDC(dc,saved); DeleteObject(font);
        };
        fontReport(1); fontReport(MeterRenderFactor(g.width));
        BarAnimation bars{};
        UpdateBars(demo,bars,1000); UpdateBars(demo,bars,3000);
        DrawMeter(dc,{0,0,g.width,g.height},demo,bars,40300,c.dense,c.editing);
        GdiFlush();
        if (c.damage) {
            // The old 16-pixel dot buffer silently dropped markers at 4K.
            const int logicalCenterY = (RowTop + RowTop + RowPitch(c.dense) - 8 - 9) / 2 + 4;
            const int px = MulDiv(21, g.width, LayoutWidth);
            const int py = MulDiv(logicalCenterY, g.height,
                LayoutHeight(3,c.dense,c.editing,demo.cooldowns,c.damage));
            assert(GetPixel(dc,px,py) == CharacterColor(1));
        }
        BITMAPFILEHEADER file{};
        file.bfType = 0x4d42; file.bfOffBits = sizeof(file)+sizeof(header);
        file.bfSize = file.bfOffBits+header.biSizeImage;
        const auto path = "overlay-preview-"+std::to_string(++index)+".bmp";
        const auto save = [&](const std::string& name) {
            const auto output = std::fopen(name.c_str(),"wb");
            assert(output);
            assert(std::fwrite(&file,sizeof(file),1,output)==1);
            assert(std::fwrite(&header,sizeof(header),1,output)==1);
            assert(std::fwrite(pixels,header.biSizeImage,1,output)==1);
            std::fclose(output);
        };
        save(path);
        PaintMeter(dc,{0,0,g.width,g.height},demo,bars,40300,c.dense,c.editing);
        GdiFlush();
        save("overlay-smooth-"+std::to_string(index)+".bmp");
        if (index == 1) {
            LARGE_INTEGER frequency{}, start{}, finish{};
            QueryPerformanceFrequency(&frequency); QueryPerformanceCounter(&start);
            for (int frame = 0; frame < 30; ++frame)
                PaintMeter(dc,{0,0,g.width,g.height},demo,bars,40300,c.dense,c.editing);
            GdiFlush(); QueryPerformanceCounter(&finish);
            std::printf("720p supersampled paint: %.2f ms/frame (30 offscreen frames)\n",
                1000.0 * (finish.QuadPart-start.QuadPart) / frequency.QuadPart / 30);
        }
        SelectObject(dc,old); DeleteObject(bitmap); DeleteDC(dc);
    }
    std::puts("PASS: six offscreen GDI previews across resolutions, zoom, compact and cooldown-only modes");
}
