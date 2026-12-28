#include "../src/xeno_dps.cpp"
#include <cassert>
#ifdef NDEBUG
#error Assertions must be enabled
#endif
int main() {
    assert(ControllerPromptStyle(L"keyboard")==ArtPromptStyle::Keyboard);
    assert(ControllerPromptStyle(L"kbm")==ArtPromptStyle::Keyboard);
    assert(!ArtGlyphNeedsBacking(PadLeft,ArtPromptStyle::Keyboard));
    assert(!ArtGlyphNeedsBacking(PadRight,ArtPromptStyle::Keyboard));
    const auto ini=std::filesystem::current_path()/L"keyboard-prompts-test.ini";
    std::ofstream(ini)<<"[prompts]\nstyle=keyboard\n";
    auto keyboard=LoadArtHintSettings(ini.c_str());
    assert((keyboard.labels==std::array<std::wstring,4>{L"1",L"4",L"SPACE",L"E"}));
    const std::string bindings="[switch]\ndpad_up=UP\ndpad_down=DOWN\ndpad_left=LEFT\ndpad_right=RIGHT\n"
        "[bindings.all]\n1=btn_y\n4=btn_x\nSpace=btn_b\nE=btn_a\nWheelUp=dpad_up\nWheelDown=dpad_down\nZ=dpad_left\nC=dpad_right\n"
        "[bindings.play]\nE=none\nMouse1=btn_a\n[bindings.menu]\n1=btn_a\nSpace=none\nZ=dpad_right\nMouse3=btn_b\n";
    std::ofstream(ini)<<"[prompts]\nstyle=keyboard\n"<<bindings;
    keyboard=LoadArtHintSettings(ini.c_str());
    assert((keyboard.labels==std::array<std::wstring,4>{L"1",L"4",L"SPACE",L"@mouse1"}));
    assert((LoadArtHintSettings(ini.c_str(),true).labels==std::array<std::wstring,4>{L"Z",L"@wheelup",L"@wheeldown",L"C"}));
    for(const auto& g:LoadArtGlyphs(keyboard)) assert(g.side>40 && !g.pixels.empty());
    std::ofstream(ini)<<"[prompts]\nstyle=keyboard\n[switch]\nbtn_y=X\nbtn_x=Y\n[bindings.all]\n1=btn_y\n4=btn_x\n";
    assert((LoadArtHintSettings(ini.c_str()).labels==std::array<std::wstring,4>{L"4",L"1",L"",L""}));
    std::ofstream(ini)<<"[prompts]\nstyle=playstation\n";
    assert(LoadArtHintSettings(ini.c_str()).style==ArtPromptStyle::PlayStation);
    std::ofstream(ini)<<"[prompts]\nstyle=keyboard\n[bindings.all]\n";
    assert(!HasArtGlyphs(LoadArtGlyphs(LoadArtHintSettings(ini.c_str()))));
    const auto device=std::filesystem::current_path()/L"keyboard-device-test.txt";
    std::ofstream(device)<<"keyboard\n";
    const auto oldDevice=Environment(L"NXRT_MONADO_PROMPT_DEVICE");
    SetEnvironmentVariableW(L"NXRT_MONADO_PROMPT_DEVICE",device.c_str());
    std::ofstream(ini)<<"[prompts]\nstyle=auto\n"<<bindings;
    assert(LoadArtHintSettings(ini.c_str()).style==ArtPromptStyle::Keyboard);
    SetEnvironmentVariableW(L"NXRT_MONADO_PROMPT_DEVICE",oldDevice.empty()?nullptr:oldDevice.c_str());
    std::filesystem::remove(ini);std::filesystem::remove(device);
    // Compare the runtime port against Monado's original Python painter.
    std::ifstream reference("app/engine/xeno_keyboard_reference.rgba",std::ios::binary);
    assert(reference);
    for(const auto label:{L"SPACE",L"E",L"@mouse1",L"@wheelup",L"@up",L"CTRL",L"7",L"@mouse2",L"@mouse3",L"Z",L"C",L"G"}) {
        std::array<uint8_t,96*96*4> rgba{};
        assert(reference.read(reinterpret_cast<char*>(rgba.data()),rgba.size()));
        const auto pixels=monado_prompts::Paint(label);
        size_t changed=0;
        for(size_t i=0;i<pixels.size();++i) changed+=pixels[i]!=PremultipliedGlyphPixel(rgba.data()+i*4);
        if(changed) std::printf("Keyboard painter mismatch: %zu pixels\n",changed);
        assert(!changed);
    }
    const auto c=monado_prompts::Paint(L"C"),g=monado_prompts::Paint(L"G");
    const auto bright=[](uint32_t p){return (p>>24)>240 && ((p>>16)&255)>200 && ((p>>8)&255)>200;};
    // C has an open center. Neither letter has a diagonal through its upper
    // interior; these checks are independent of the painter reference image.
    assert(!bright(c[48*96+48]));
    assert(!bright(c[42*96+48]) && !bright(g[42*96+48]));
    std::puts("PASS: keyboard/mouse bindings, context overrides, live styles and exact native painter pixels");
}
