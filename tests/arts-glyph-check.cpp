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
    assert(!HasArtGlyphs(ReadArtAtlas(L"missing-local-atlas.wilay", {24,27,26,25})));
    std::puts("PASS: installed native face and D-pad glyphs decode, trim, retain transparency and remain distinct for all controller styles");
}
