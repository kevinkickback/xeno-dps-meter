#define XENO_DPS_XC1DE
#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error "Glyph checks require -UNDEBUG."
#endif
int main() {
    wchar_t controlPath[MAX_PATH]{}, nativePath[MAX_PATH]{}, nativeStyle[48]{};
    GetFullPathNameW(L"controls.ini", MAX_PATH, controlPath, nullptr);
    GetFullPathNameW(L"nxrt.ini", MAX_PATH, nativePath, nullptr);
    GetPrivateProfileStringW(L"prompts", L"style", L"auto", nativeStyle, 48, nativePath);
    if (_wcsicmp(nativeStyle, L"auto") != 0)
        assert(LoadArtHintSettings(controlPath).style == ControllerPromptStyle(nativeStyle));

    for (const auto style : {ArtPromptStyle::Switch, ArtPromptStyle::Xbox, ArtPromptStyle::PlayStation}) {
        ArtHintSettings faces; faces.style = style;
        faces.labels = style == ArtPromptStyle::PlayStation ? std::array<std::wstring,4>{L"△",L"□",L"○",L"×"} :
            std::array<std::wstring,4>{L"X",L"Y",L"A",L"B"};
        ArtHintSettings directions; directions.style = style; directions.labels = {L"←",L"↑",L"↓",L"→"};
        const auto dpad = LoadArtGlyphs(directions, true);
        const auto faceGlyphs=LoadArtGlyphs(faces);
        for(const int side:{22,44}) {
            const auto visible=[&](const ArtGlyph& glyph,bool backing) {
                int left=side,top=side,right=-1,bottom=-1;
                for(int y=0;y<side;++y) for(int x=0;x<side;++x)
                    if((RenderArtGlyphPixel(glyph,x,y,side,backing)>>24)>128) {
                        left=(std::min)(left,x);right=(std::max)(right,x);
                        top=(std::min)(top,y);bottom=(std::max)(bottom,y);
                    }
                return SIZE{right-left+1,bottom-top+1};
            };
            for(int i=0;i<4;++i) {
                const auto face=visible(faceGlyphs[i],ArtGlyphNeedsBacking(PadRight,style));
                const auto direction=visible(dpad[i],true);
                // At 720p, area filtering can round each edge by a pixel.
                const int tolerance=side==22?2:1;
                assert(std::abs(face.cx-direction.cx)<=tolerance && std::abs(face.cy-direction.cy)<=tolerance);
            }
        }
        for (const auto& glyph : dpad) for (const int side : {22, 44}) {
            size_t dark = 0;
            for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
                const auto raw = RenderArtGlyphPixel(glyph, x, y, side, false);
                const auto backed = RenderArtGlyphPixel(glyph, x, y, side, true);
                if ((raw >> 24) == 255) assert(backed == raw); // Preserve opaque native artwork.
                const auto alpha = backed >> 24;
                assert((backed & 255) <= alpha && ((backed >> 8) & 255) <= alpha && ((backed >> 16) & 255) <= alpha);
                dark += alpha > 200 && (backed & 255) < 90 && ((backed >> 8) & 255) < 90 && ((backed >> 16) & 255) < 90;
            }
            assert(dark > size_t(side * side / 4)); // A white Art cannot wash out the transparent glyph interior.
            assert(RenderArtGlyphPixel(glyph, 0, 0, side, true) == RenderArtGlyphPixel(glyph, 0, 0, side, false));
        }
        // Identify the largest bright connected dot, independent of shadow padding.
        for (int i = 0; i < 4; ++i) {
            const auto& g = dpad[i];
            std::vector<bool> seen(g.pixels.size());
            size_t largest = 0, second = 0; double cx = 0, cy = 0;
            const auto bright = [&](int n) { const auto p=g.pixels[n]; return (p>>24)>200 &&
                ((p>>16)&255)+((p>>8)&255)+(p&255)>600; };
            for (int start=0;start<int(g.pixels.size());++start) {
                if (seen[start] || !bright(start)) continue;
                std::vector<int> work{start}; seen[start]=true; size_t count=0; double xsum=0,ysum=0;
                while (!work.empty()) {
                    const auto n=work.back();work.pop_back();const int x=n%g.side,y=n/g.side;
                    ++count;xsum+=x;ysum+=y;
                    for (const POINT delta : {POINT{-1,0},POINT{1,0},POINT{0,-1},POINT{0,1}}) {
                        const int xx=x+delta.x,yy=y+delta.y;
                        if(xx<0||yy<0||xx>=g.side||yy>=g.side)continue;
                        const int next=yy*g.side+xx;
                        if(!seen[next]&&bright(next)){seen[next]=true;work.push_back(next);}
                    }
                }
                if(count>largest){second=largest;largest=count;cx=xsum/count;cy=ysum/count;}
                else second=(std::max)(second,count);
            }
            assert(largest > 20 && second*10 < largest*9); // Reject combined-direction glyphs.
            const double mid=(g.side-1)/2.0;
            assert(i==0 ? cx<mid-g.side/6 : i==1 ? cy<mid-g.side/6 :
                i==2 ? cy>mid+g.side/6 : cx>mid+g.side/6);
        }
        for (const auto& glyphs : {LoadArtGlyphs(faces), LoadArtGlyphs(directions, true)}) {
            for (const auto& glyph : glyphs) {
                assert(glyph.side > 16 && glyph.side <= 96 && glyph.pixels.size() == size_t(glyph.side * glyph.side));
                size_t opaque = 0, transparent = 0;
                for (auto pixel : glyph.pixels) { opaque += (pixel >> 24) > 128; transparent += (pixel >> 24) == 0; }
                assert(opaque > glyph.pixels.size() / 10 && transparent > 0);
            }
            for (size_t i=0;i<4;++i) for(size_t j=i+1;j<4;++j) assert(glyphs[i].pixels != glyphs[j].pixels);
        }
    }
    assert(!HasArtGlyphs(ReadArtAtlas(L"missing-local-atlas.wilay", {24,22,23,25})));
    std::puts("PASS: installed native face and D-pad glyphs decode, trim, retain transparency and remain distinct for all controller styles");
}
