#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error Assertions must be enabled
#endif
int main() {
    ArtHintSettings stock;
    stock.labels = {L"Y",L"X",L"B",L"A"};
    assert(ArtGlyphNeedsBacking(PadRight, stock.style));
    for (const auto& glyph : LoadArtGlyphs(stock)) {
        assert(glyph.side > 16);
        for (const int side : {22,44}) {
            size_t letterCutouts=0;
            for (int y=0;y<side;++y) for (int x=0;x<side;++x) {
                const auto raw=RenderArtGlyphPixel(glyph,x,y,side,false);
                const auto backed=RenderArtGlyphPixel(glyph,x,y,side,true);
                if ((raw>>24)==255) assert(raw==backed);
                const float dx=x+.5f-side*.5f,dy=y+.5f-side*.5f;
                // Transparent letter strokes at the center must become dark,
                // opaque strokes even when the underlying Art is white.
                if (dx*dx+dy*dy < side*side*.06f && (raw>>24)<32) {
                    assert((backed>>24)>220 && (backed&255)<90 && ((backed>>16)&255)<90);
                    ++letterCutouts;
                }
            }
            assert(letterCutouts > size_t(side*side/100));
        }
    }
    ArtHintSettings xbox; xbox.style = ArtPromptStyle::Xbox;
    assert(!ArtGlyphNeedsBacking(PadRight,xbox.style));
    assert(ArtGlyphNeedsBacking(PadLeft,xbox.style));
    xbox.labels = {L"Y", L"X", L"B", L"A"};
    auto ps = xbox; ps.style = ArtPromptStyle::PlayStation;
    ps.labels = {L"△", L"□", L"○", L"×"};
    assert(!(ps == xbox));
    const auto a = LoadArtGlyphs(xbox), b = LoadArtGlyphs(ps);
    for (int i=0;i<4;++i) {
        assert(a[i].side > 64 && b[i].side > 64);
        assert(a[i].pixels != b[i].pixels);
    }
    xbox.labels = {L"←", L"↑", L"↓", L"→"};
    const auto dpad = LoadArtGlyphs(xbox, true);
    for (int i=0;i<4;++i) {
        const auto& g = dpad[i];
        double xsum=0,ysum=0; size_t selected=0;
        for(int y=0;y<g.side;++y) for(int x=0;x<g.side;++x) {
            const auto p=g.pixels[y*g.side+x];
            if ((p>>24)>240 && ((p>>8)&255)>150 && ((p>>8)&255)>((p>>16)&255)+20) {
                xsum+=x;ysum+=y;++selected;
            }
        }
        assert(selected>50);
        const double mid=(g.side-1)/2.;
        assert(i==0 ? xsum/selected<mid : i==1 ? ysum/selected<mid : i==2 ? ysum/selected>mid : xsum/selected>mid);
        for(int y=0;y<44;++y) for(int x=0;x<44;++x) {
            const auto p=RenderArtGlyphPixel(g,x,y,44,true), alpha=p>>24;
            assert((p&255)<=alpha && ((p>>8)&255)<=alpha && ((p>>16)&255)<=alpha);
        }
    }
    ArtGlyph ramp{2,{0xff000000,0xffffffff,0xff000000,0xffffffff}};
    assert(RenderArtGlyphPixel(ramp,1,1,3,false)==0xff808080); // Interpolated, not nearest-neighbor.
    std::puts("PASS: Monado native style badges, all four directions and premultiplied scaling");
}
