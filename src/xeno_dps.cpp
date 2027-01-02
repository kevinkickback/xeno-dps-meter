// SPDX-License-Identifier: GPL-3.0-or-later
// Shared combat tools implementation for the loadable payload.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <nxrecomp/ctx.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>
#include "xeno_overlay_layout.h"
#include "xeno_game_window.h"
#include "xeno_dot_capture.h"
#include "xeno_dot_trace.h"
#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
#include "third_party/bcdec/bcdec.h"
#include "third_party/monado/key_prompts.h"

namespace {
constexpr unsigned MaxActors = 8;
constexpr unsigned MaxParticipants = 64;
// The damage HUD copies result bit 8 into its critical-animation flag.
constexpr uint32_t CriticalHitFlag = 1u << 8;
constexpr ULONGLONG QuietMs = 4500;
constexpr int OverlayPixels(int pixels) { return (pixels * 6 + 2) / 5; }
constexpr int LayoutWidth = 416;
constexpr int PanelWidth = OverlayPixels(LayoutWidth);
// Existing X settings are left offsets for the original 328-pixel panel.
constexpr int SavedPositionWidth = 328;
constexpr int PanelCornerDiameter = 22;
constexpr LONG DefaultX = -2;
constexpr LONG DefaultY = -1;
constexpr LONG DefaultInset = 16;
wchar_t settingsFile[MAX_PATH]{};

// Ordered by which Art best represents a combo type in the overlay.
enum class ComboState { Ready, Chance, Cooling, NeedsSetup, Restricted, CoolingRestricted, None };

struct ComboCooldown {
    float seconds = -1;
    unsigned equipped = 0;
    unsigned ready = 0;
    ComboState state = ComboState::None;
    const wchar_t* requirement = nullptr;
    bool operator==(const ComboCooldown&) const = default;
};

struct CompanionCooldowns {
    uint64_t world = 0;
    ULONGLONG sampledAt = 0;
    uint16_t character = 0;
    std::array<ComboCooldown, 3> combos{};
};

using CooldownRows = std::array<CompanionCooldowns, 2>;
CooldownRows latestCooldowns{};

struct Participant {
    uint32_t recipient;
    uint32_t entity;
    bool operator==(const Participant&) const = default;
};

struct Actor {
    uint64_t identity;
    uint64_t damage;
    uint16_t character;
    uint32_t highestHit;
    uint64_t hits;
    uint64_t criticalHits;
};

struct Meter {
    uint64_t generation;
    ULONGLONG started;
    ULONGLONG ended;
    ULONGLONG lastHit;
    bool active;
    std::array<Participant, MaxParticipants> participants;
    unsigned participantCount;
    std::array<Actor, MaxActors> actors;
    unsigned actorCount;
    CooldownRows cooldowns;
    bool showDamage = true;
    std::array<wchar_t, 96> enemyName{};
};

SRWLOCK lock = SRWLOCK_INIT;
Meter meter{};
uint64_t nextMeterGeneration=0;
uint64_t nativeEndMarker=0;
ULONGLONG nativeEndTime=0;
xeno_dot::Tracker dotTracker;
std::atomic<uint64_t> dotEpoch{1},dotWorld{0};
bool dotDiagnostics=false;
std::array<wchar_t, 96> selectedEnemyName{};
uint64_t selectedEnemyWorld = 0;
thread_local bool readingEnemyName = false;
HWND gameWindow = nullptr;
POINT panelPosition{DefaultX, DefaultY};
bool unlocked = false;
bool compact = false;
xeno_overlay::Settings overlayLayout;
xeno_overlay::Geometry overlayGeometry;
bool layoutMigrated = false;
bool layoutKeepAspect = true;
bool layoutDirty = false;
constexpr std::wstring_view DpsPackage = L"Xeno Combat Tools";
constexpr std::string_view DpsToggle = "Xeno Combat Tools\tDPS Meter";
constexpr std::string_view CooldownToggle = "Xeno Combat Tools\tCombo Arts Cooldowns";
constexpr unsigned DamageFeature = 1;
constexpr unsigned CooldownFeature = 2;
constexpr unsigned QuickArtsFeature = 4;
constexpr unsigned PanelFeatures = DamageFeature | CooldownFeature;
constexpr std::string_view QuickArtsToggle = "Xeno Combat Tools\tQuick Arts";
std::atomic<uint64_t> nativeQteOwner{0}, nativeActionPrompt{0}, nativeQuestPrompt{0};
std::atomic<bool> quickArtsRequested{true};
std::atomic<bool> quickArtsMasterEnabled{true};
std::atomic<bool> quickPadShortcutAvailable{true};
std::atomic<unsigned> quickToggleRequests{0};
std::filesystem::path profileMods;
std::atomic<unsigned> features{0};
std::atomic<uint64_t> observedWorld{0};
std::atomic<uint64_t> lastDamageWorld{0};
bool standalone = false;
constexpr auto MeterSettings = L"xeno.ini";
#ifdef XENO_DPS_XC1DE
constexpr bool xc1dePort = true;
#else
constexpr bool xc1dePort = false;
#endif

std::wstring Environment(const wchar_t* key) {
    const auto size = GetEnvironmentVariableW(key, nullptr, 0);
    if (!size) return {};
    std::wstring value(size, L'\0');
    const auto written = GetEnvironmentVariableW(key, value.data(), size);
    if (!written || written >= size) return {};
    value.resize(written);
    return value;
}

bool HasLine(const std::filesystem::path& file, std::string_view wanted) {
    std::ifstream input(file, std::ios::binary);
    std::string line;
    bool first = true;
    while (std::getline(input, line)) {
        if (first && line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        first = false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == wanted) return true;
    }
    return false;
}

std::wstring_view InstalledPackage() {
    if (profileMods.empty()) return {};
    std::error_code error;
    if (std::filesystem::is_regular_file(profileMods / DpsPackage / L"cheats/BB7B2F62784F5FAA.txt", error)) return DpsPackage;
    return {};
}

unsigned ProfileMasterFeatures() {
    if (xc1dePort) {
        unsigned enabled = QuickArtsFeature;
        if (!settingsFile[0] || GetPrivateProfileIntW(L"Overlay", L"DpsMeter", 1, settingsFile) == 1)
            enabled |= DamageFeature;
        if (!settingsFile[0] || GetPrivateProfileIntW(L"Overlay", L"ComboArtsCooldowns", 1, settingsFile) == 1)
            enabled |= CooldownFeature;
        return enabled;
    }
    if (standalone) return PanelFeatures | QuickArtsFeature;
    const auto installed = InstalledPackage();
    if (installed.empty()) return 0;
    if (HasLine(profileMods / L".disabled.txt", "Xeno Combat Tools")) return 0;
    const auto selected = profileMods / L".cheats_enabled.tsv";
    return (HasLine(selected, DpsToggle) ? DamageFeature : 0) |
        (HasLine(selected, CooldownToggle) ? CooldownFeature : 0) |
        (HasLine(selected, QuickArtsToggle) ? QuickArtsFeature : 0);
}

unsigned ProfileFeatures() {
    const auto master = ProfileMasterFeatures();
    return quickArtsRequested.load(std::memory_order_relaxed) ? master : master & ~QuickArtsFeature;
}

void SetFeatures(unsigned enabled) {
    const auto changed = enabled ^ features.load(std::memory_order_relaxed);
    if (!changed) return;
    AcquireSRWLockExclusive(&lock);
    if (changed & DamageFeature) {
        dotEpoch.fetch_add(1,std::memory_order_release);
        dotTracker.Clear(GetTickCount64());
        meter = {};
        lastDamageWorld.store(0, std::memory_order_relaxed);
    }
    if (changed & CooldownFeature) latestCooldowns = {};
    if (!enabled) {
        observedWorld.store(0, std::memory_order_relaxed);
        selectedEnemyWorld = 0;
        selectedEnemyName = {};
    }
    features.store(enabled, std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&lock);
}

constexpr WPARAM ToggleHotkey = 1;
constexpr WPARAM MoveHotkey = 2;
constexpr WPARAM FirstArrowHotkey = 3;
constexpr WPARAM QuickArtsHotkey = 7;
constexpr WPARAM FirstSizeHotkey = 8;
constexpr UINT SizeKeys[]{VK_OEM_MINUS, VK_OEM_PLUS, VK_SUBTRACT, VK_ADD, VK_OEM_PLUS};

// Nintendo Npad button bits, after the runtime applies controller mappings.
constexpr uint64_t PadB = 1ULL << 1;
constexpr uint64_t PadSticks = (1ULL << 4) | (1ULL << 5);
constexpr uint64_t QuickPadChord = (1ULL << 11) | (1ULL << 5); // Minus/View + R3
constexpr uint64_t PadLeft = 1ULL << 12;
constexpr uint64_t PadUp = 1ULL << 13;
constexpr uint64_t PadRight = 1ULL << 14;
constexpr uint64_t PadDown = 1ULL << 15;
constexpr uint64_t PadDirections = PadLeft | PadUp | PadRight | PadDown;
constexpr ULONGLONG PadHoldMs = 650;
constexpr uint64_t ArtBankDirections = PadLeft | PadRight;
constexpr uint64_t ArtTriggers = (1ULL << 8) | (1ULL << 9);
constexpr std::array<uint64_t, 4> ArtFaceButtons{1ULL << 3, 1ULL << 2, PadB, 1ULL};
constexpr std::array<uint64_t, 4> ArtDirectionButtons{PadLeft, PadUp, PadDown, PadRight};
constexpr uint64_t ArtFaceMask = 0xf;
constexpr ULONGLONG ArtSampleTimeout = 120;
constexpr uint64_t NativeArtOrder = 0x7100A0B378ULL;
std::atomic<bool> diamondArtsApplied{false};

constexpr POINT ArtSlotPosition(int slot, bool diamond) {
    if (slot == 4) return {0, 0};
    if (!diamond) return {slot < 4 ? -272 + 64 * slot : 80 + 64 * (slot - 5), 0};

    // Quick Arts assigns the slots to the left, top, bottom and right face buttons.
    constexpr std::array<POINT, 4> diamondPoints{{{-48, 0}, {0, -48}, {0, 48}, {48, 0}}};
    const auto direction = diamondPoints[slot < 4 ? slot : slot - 5];
    return {(slot < 4 ? -176 : 176) + direction.x, direction.y};
}

struct ArtShortcutInput {
    uint64_t previous = 0, suppressed = 0, sample = 0, requestPalette = 0, previousPalette = 0;
    ULONGLONG sampledAt = 0, requestedAt = 0;
    int request = -1;
    bool armed = false, centerBypass = false;

    uint64_t Update(uint64_t buttons, uint64_t sampleNumber, uint64_t palette, ULONGLONG now,
                    bool fullHandoff = false, bool allyB = false) {
        if (fullHandoff) {
            *this = {};
            previous = buttons; sample = sampleNumber; sampledAt = now;
            return buttons;
        }
        sample = sampleNumber; sampledAt = now;
        suppressed &= buttons;
        if (allyB) {
            suppressed &= ~PadB;
            if (request == 7) request = -1;
        }
        const auto pressed = buttons & ~previous;
        previous = buttons;
        if (palette && (buttons & ArtTriggers) == ArtTriggers && !centerBypass) {
            centerBypass = true;
            request = 9; // Focus center, never confirm.
            requestPalette = palette; requestedAt = now;
        }
        if (centerBypass) {
            if (!(buttons & ArtTriggers)) centerBypass = false;
            else {
                armed = false; suppressed = 0; previousPalette = palette;
                return buttons & ~ArtTriggers;
            }
        }
        const auto shortcutMask = (ArtFaceMask | PadDirections) & ~(allyB ? PadB : 0);
        armed = palette && !(buttons & (ArtTriggers | PadSticks));
        const bool entered = palette != previousPalette;
        if (entered || !armed) request = -1;
        previousPalette = palette;
        const auto candidates = (entered ? 0 : pressed) & ~suppressed & shortcutMask;
        if (armed) {
            suppressed |= buttons & shortcutMask;
            if (candidates && !(candidates & (candidates - 1)) && (buttons & shortcutMask) == candidates) {
                const auto dpad = std::find(ArtDirectionButtons.begin(), ArtDirectionButtons.end(), candidates);
                const auto face = std::find(ArtFaceButtons.begin(), ArtFaceButtons.end(), candidates);
                request = dpad != ArtDirectionButtons.end() ? static_cast<int>(dpad - ArtDirectionButtons.begin()) :
                    5 + static_cast<int>(face - ArtFaceButtons.begin());
                requestPalette = palette; requestedAt = now;
            }
        }
        return buttons & ~suppressed;
    }
};

uint64_t artCapturePalette = 0, artCaptureVtable = 0;
std::array<ArtShortcutInput, 9> artInputs;

struct ControllerShortcuts {
    bool moving = false;
    bool chord = false;
    bool handledChord = false;
    bool toggleVisibility = false;
    ULONGLONG pressedAt = 0;
    ULONGLONG nextStep = 0;
    uint64_t directions = 0;
    uint64_t consumed = 0;
    POINT nudge{};
    int zoom = 0;
    uint64_t zoomButtons = 0;
    ULONGLONG nextZoom = 0;

    uint64_t Update(uint64_t buttons, ULONGLONG now) {
        consumed &= buttons;
        const bool both = (buttons & PadSticks) == PadSticks;
        if (both && !chord) {
            chord = true;
            handledChord = false;
            pressedAt = now;
        }
        if (chord && !handledChord && now - pressedAt >= PadHoldMs && both) {
            moving = !moving;
            handledChord = true;
        }
        if (chord && !both && !handledChord) {
            toggleVisibility |= !moving;
            handledChord = true;
        }
        if (chord) {
            consumed |= buttons & PadSticks;
            if (!(buttons & PadSticks)) chord = false;
        }
        const uint64_t direction = moving ? buttons & PadDirections : 0;
        consumed |= direction;
        if (moving && (buttons & PadB)) {
            consumed |= PadB;
            moving = false;
        }
        if (moving && direction && (direction != directions || now >= nextStep)) {
            nudge.x += 16 * (static_cast<int>(!!(direction & PadRight)) - !!(direction & PadLeft));
            nudge.y += 16 * (static_cast<int>(!!(direction & PadDown)) - !!(direction & PadUp));
            nextStep = now + (direction == directions ? 100 : 240);
        }
        directions = direction;
        constexpr uint64_t shoulders = (1ULL << 6) | (1ULL << 7);
        const auto resize = moving ? buttons & shoulders : 0;
        if (resize) consumed |= resize;
        if (resize && (resize != zoomButtons || now >= nextZoom)) {
            zoom += 5 * (int(!!(resize & (1ULL << 7))) - int(!!(resize & (1ULL << 6))));
            nextZoom = now + (resize == zoomButtons ? 100 : 240);
        }
        zoomButtons = resize;
        return buttons & ~consumed;
    }
};

SRWLOCK controllerLock = SRWLOCK_INIT;
ControllerShortcuts controller;
struct QuickArtsShortcut {
    uint64_t previous = 0, sample = 0, lastRaw = 0, lastOutput = 0;
    bool pending = false, consumed = false, fired = false, sampled = false;
    uint64_t Update(uint64_t buttons, uint64_t sampleNumber, bool allowed) {
        fired = false;
        if (sampled && sample == sampleNumber && lastRaw == buttons && allowed) return lastOutput;
        const auto fresh = buttons & ~previous;
        previous = buttons;
        uint64_t output = buttons;
        if (!allowed) {
            pending = consumed = false;
        } else if (consumed) {
            output &= ~QuickPadChord;
            if (!(buttons & QuickPadChord)) consumed = false;
        } else {
            constexpr auto select = 1ULL << 11, r3 = 1ULL << 5;
            if (buttons & ~QuickPadChord) pending = false;
            if (buttons == select && (fresh & select)) pending = true;
            if (pending && buttons == QuickPadChord && (fresh & r3)) {
                consumed = fired = true;
                pending = false;
                output &= ~QuickPadChord;
            } else if (pending && !(buttons & select)) {
                // Replay an ordinary Select tap on release, once per sample.
                pending = false;
                if (!buttons) output |= select;
            } else if (pending) output &= ~select;
        }
        sampled = true; sample = sampleNumber; lastRaw = buttons; lastOutput = output;
        return output;
    }
};
std::array<QuickArtsShortcut, 9> quickArtShortcuts{};
std::atomic<bool> controllerAllowed{false};
constexpr uint32_t NoController = UINT32_MAX;
uint32_t controllerId = NoController;
ULONGLONG lastControllerSample = 0;

struct ControllerInput {
    POINT nudge;
    bool toggleVisibility;
    bool moving;
    int zoom;
};

ControllerInput TakeControllerInput(bool allowed, bool cancel, ULONGLONG now) {
    AcquireSRWLockExclusive(&controllerLock);
    controllerAllowed.store(allowed, std::memory_order_relaxed);
    const auto active = features.load(std::memory_order_relaxed);
    if (!allowed || !(active & PanelFeatures) || (controllerId != NoController && now > lastControllerSample + 750)) {
        controller = {};
        controllerId = NoController;
    } else if (cancel) {
        controller.moving = false;
        controller.handledChord = true;
    }
    if (!allowed) {
        for (auto& shortcut : quickArtShortcuts) {
            shortcut.pending = shortcut.consumed = shortcut.fired = false;
            shortcut.sampled = false;
        }
        quickToggleRequests.store(0, std::memory_order_relaxed);
    }
    if (!allowed || !(active & QuickArtsFeature) || controller.moving || controller.chord) {
        artCapturePalette = artCaptureVtable = 0;
        for (auto& input : artInputs)
            input.Update(input.previous, input.sample, 0, input.sampledAt);
    }
    const ControllerInput result{controller.nudge, controller.toggleVisibility, controller.moving, controller.zoom};
    controller.nudge = {};
    controller.zoom = 0;
    controller.toggleVisibility = false;
    ReleaseSRWLockExclusive(&controllerLock);
    return result;
}

void Start(ULONGLONG now) {
    meter.generation=++nextMeterGeneration;
    meter.started = now;
    meter.ended = 0;
    meter.lastHit = now;
    meter.active = true;
    meter.enemyName = {};
    if (selectedEnemyWorld && selectedEnemyWorld == observedWorld.load(std::memory_order_relaxed))
        meter.enemyName = selectedEnemyName;
    meter.actorCount = 0;
    meter.actors = {};
}

void Finish(ULONGLONG now) {
    if (!meter.active) return;
    meter.ended = (std::max)({now, meter.started, meter.lastHit});
    meter.active = false;
}

double ElapsedSeconds(const Meter& data, ULONGLONG now) {
    const auto stop = data.active ? now : data.ended;
    return stop >= data.started ? (stop - data.started) / 1000.0 : 0.0;
}

template<typename T>
T Guest(uint64_t address) {
    // Read only address ranges mapped into the current process by the runtime.
    if (address < 0x2000000000ULL || address > 0x8000000000ULL - sizeof(T)) return {};
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region)) ||
        region.State != MEM_COMMIT || (region.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return {};
    const uint64_t base = reinterpret_cast<uint64_t>(region.BaseAddress);
    if (address - base > region.RegionSize || region.RegionSize - (address - base) < sizeof(T)) return {};
    T result{};
    SIZE_T read = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), &result, sizeof(result), &read)) return {};
    return result;
}

uint64_t WorldFromManager(uint64_t manager) {
    return Guest<uint64_t>(Guest<uint64_t>(manager) + 0x678);
}

uint64_t WorldModule(uint64_t world, uint64_t indexSlot) {
    const auto tables = Guest<uint64_t>(world + 0x1130);
    const auto index = Guest<int32_t>(Guest<uint64_t>(indexSlot));
    if (!tables || index < 0 || index > 1024) return 0;
    return Guest<uint64_t>(tables + 8 * index);
}

std::array<uint16_t, 3> ActiveFormation(uint64_t world) {
    // B84D0 returns the party list in formation order. A0C20 takes the
    // first three entries for the active party, and 4EB00C checks the leader.
    const auto save = WorldModule(world, 0x7100BD0C30ULL);
    if (!save) return {};
    const auto party = save + 0x1545e0;
    const auto count = Guest<uint64_t>(party + 0x18);
    if (!count || count > 12) return {};
    auto rows = Guest<std::array<uint16_t, 3>>(party);
    for (size_t i = static_cast<size_t>(count); i < rows.size(); ++i) rows[i] = 0;
    if (!rows[0]) return {};
    return rows;
}

struct EquippedArt {
    char beforeId[0x0c];
    uint16_t id;
    char beforeRemaining[0x0a];
    float remaining;
    float total;
    char beforeReaction[0x14];
    uint16_t reaction;
    char beforeActive[0x3e];
    uint32_t equipped;
    char beforeFlags[7];
    uint8_t flags;
};
static_assert(sizeof(EquippedArt) == 0x80);

bool ComboSetupActive(uint64_t world, uint16_t character) {
    // The Art condition at 4F4384 checks status 193 through the playable
    // actor's 4D52A0 accessor. Follow its saved party record and bitset reads.
    const auto save = WorldModule(world, 0x7100BD0C30ULL);
    if (!save || !character) return false;
    constexpr unsigned status = 193;
    const auto statuses = save + 0x1545e0 + 0x50 + (character - 1) * 0x3488 + 0x1a8;
    return (Guest<uint32_t>(statuses + (status / 32) * 4) & (1u << (status % 32))) != 0;
}

std::array<ComboCooldown, 3> SummarizeComboArts(const std::array<EquippedArt, 9>& arts, bool comboSetup) {
    std::array<ComboCooldown, 3> combos{};
    // BTL_bufflist rows for Break, Topple, and Daze. Slot 0 is the Talent Art.
    constexpr uint16_t reactions[]{18, 16, 15};
    for (size_t i = 1; i < arts.size(); ++i) {
        const auto& art = arts[i];
        // Flag 0x04 selects the native rate-adjusted recast path. Ordinary
        // party Arts use it and still report remaining time in this field.
        if (!art.id || !art.equipped) continue;
        if (!std::isfinite(art.remaining) || !std::isfinite(art.total) ||
            art.total <= 0 || art.total > 300 || art.remaining < 0 || art.remaining > 300) continue;
        uint16_t reaction = art.reaction;
        bool needsSetup = false;
        bool chance = false;
        const wchar_t* requirement = nullptr;
        // pc_arts rows whose combo effect or extra gate is outside st_type.
        switch (art.id) {
        case 46: reaction = 18; needsSetup = !comboSetup; break; // Electric Gutbuster
        case 58: reaction = 15; requirement = L"Aura"; break; // Thunder
        case 59: reaction = 16; requirement = L"Final blow"; break; // Demon Slayer
        case 86: reaction = 16; chance = true; break; // Roly-Poly, alternate outcome
        case 115: reaction = 16; needsSetup = !comboSetup; break; // Starlight Kick
        case 137: reaction = 15; requirement = L"Mechon"; break; // Mag Storm
        case 143: reaction = 16; requirement = L"Tension"; break; // Final Cross
        }
        const auto match = std::find(std::begin(reactions), std::end(reactions), reaction);
        if (match == std::end(reactions)) continue;
        auto& group = combos[match - std::begin(reactions)];
        ++group.equipped;
        const bool restricted = needsSetup || requirement;
        const auto state = art.remaining > 0 ? (restricted ? ComboState::CoolingRestricted : ComboState::Cooling) :
            needsSetup ? ComboState::NeedsSetup : requirement ? ComboState::Restricted :
            chance ? ComboState::Chance : ComboState::Ready;
        if (state == ComboState::Ready) ++group.ready;
        if (state < group.state || (state == group.state && art.remaining < group.seconds)) {
            group.state = state;
            group.seconds = art.remaining;
            group.requirement = requirement;
        }
    }
    return combos;
}

uint16_t CharacterRow(Ctx* context, bool direct) {
    // 4FF460 uses 61CB70 / 51FC30 to resolve the handle. The party-record
    // constructor at 4E45C0 writes its BTL_pclist row at +0xAC.
    const auto frame = context->x[29];
    const auto handle = direct
        ? Guest<uint32_t>(context->x[21] + 0x10)
        : Guest<uint32_t>(frame - 0x50);
    const auto manager = Guest<uint64_t>(context->x[19] + 8);
    if (!handle) return 0;
    const auto table = WorldModule(WorldFromManager(manager), 0x7100BD34C0ULL);
    const auto slots = Guest<uint32_t>(table + 0x78);
    if (!slots || slots > 65536) return 0;
    const auto key = handle & Guest<uint32_t>(table + 0x8c);
    const auto entry = Guest<uint64_t>(table + 0x58) + 16ULL * (key % slots);
    const auto actor = Guest<uint64_t>(entry);
    if (!actor || Guest<uint32_t>(entry + 8) != key || Guest<uint32_t>(actor + 0x30) != 2) return 0;
    return Guest<uint16_t>(actor + 0xac);
}

bool HasActiveParty(uint64_t world) {
    const auto roster = WorldModule(world, 0x7100BD34C0ULL);
    if (!roster) return false;
    // 51CDC8/5142E0 link each record into its class list. Use the playable
    // party class and its alternate class from the same constructor.
    for (uint32_t actorClass : {2U, 13U}) {
        const auto sentinel = roster + 0x90 + actorClass * 0x18;
        const auto node = Guest<uint64_t>(sentinel);
        if (node && node != sentinel) {
            const auto actor = Guest<uint64_t>(node + 0x10);
            if (actor && Guest<uint32_t>(actor + 0x30) == actorClass) return true;
        }
    }
    return false;
}

bool NativeQuestPrompt() {
    const auto view = nativeQuestPrompt.load(std::memory_order_relaxed);
    // 3775B0 tests this quest-result view's opening/visible flags before input.
    // Keep ownership through its closing animation, until the native view hides.
    return view && Guest<uint64_t>(view + 8) &&
        (Guest<uint8_t>(view + 0x19) || Guest<uint8_t>(view + 0x1b));
}

enum class HudState { Waiting, Gameplay, Menu, Event };

std::atomic<unsigned> trialShops{0};

bool NativeModalPrompt(uint64_t world) {
    // 1EA4A0/1EA520 read/write the UI owner's per-window flags. System
    // dialogs (36A0DC) own group 0; tutorial details (3DA078) and tips
    // (324AB4) own group 17. These windows need not start a screen sequence.
    const auto menu = WorldModule(world, 0x7100BD34E0ULL);
    const auto owner = Guest<uint64_t>(menu + 0x40);
    return owner && ((Guest<uint32_t>(owner + 0x10) | Guest<uint32_t>(owner + 0x10 + 17 * 4)) & 1);
}

bool NativeLoadingIndicator(uint64_t world) {
    // The world transition controller at +0x7c0 sets bit 6 of +0x7e0
    // when it starts loading_mc. The separate save indicator uses bit 7.
    return (Guest<uint32_t>(world + 0x7c0 + 0x7e0) & (1u << 6)) != 0;
}

bool FullscreenFade(uint64_t world) {
    // Follow the same module and opacity reads as the game's isFadeTransparent.
    const auto menu = WorldModule(world, 0x7100BD34E0ULL);
    const auto fade = Guest<uint64_t>(menu + 0x40);
    const auto opacity = Guest<float>(fade + 0x70);
    return opacity >= 0.95F && opacity <= 1.0F;
}

HudState ScreenSequence(uint64_t world) {
    // Follow the live sequence lists used by 5B4890/5C2080. Compare their
    // native name getters without executing guest code on the overlay thread.
    const auto manager = WorldModule(world, 0x7100BD34A0ULL);
    auto state = HudState::Gameplay;
    for (const auto runner : {Guest<uint64_t>(manager + 0x58), Guest<uint64_t>(manager + 0x60)}) {
        if (!runner) continue;
        const auto depth = Guest<int32_t>(runner + 0x250);
        if (depth < 0 || depth >= 16) continue;
        const auto head = runner + 0x50 + depth * 0x20;
        const auto pending = Guest<uint64_t>(head + 0x18);
        auto link = Guest<uint64_t>(head);
        // Only the current layer can obscure gameplay. Lower layers can
        // retain title or loading sequences while the player is in the field.
        for (unsigned count = 0; link && link != head && count < 64; ++count) {
            if (link - 8 != pending) {
                const auto vtable = Guest<uint64_t>(link - 8);
                const auto nameGetter = Guest<uint64_t>(vtable + 0x10);
                if (nameGetter == 0x71005C4DF0ULL || // SeqTitle
                    nameGetter == 0x71005B9220ULL || // SeqRebootMenu
                    nameGetter == 0x71005B8710ULL || // SeqMapJump
                    nameGetter == 0x71005B2F40ULL || // SeqInitialize
                    nameGetter == 0x71005BE6E0ULL || // SeqScenarioChange
                    nameGetter == 0x71005C80D0ULL || // SeqResLoadWait
                    nameGetter == 0x71005C8110ULL)   // SeqCFRWait
                    return HudState::Waiting;
                if (nameGetter == 0x71005B3CC0ULL) state = HudState::Menu; // SeqFullScreenMenu
            }
            link = Guest<uint64_t>(link);
        }
    }
    return state;
}

HudState ReadHudState(bool hideDuringEvents) {
    // The lifted accessor publishes the world it actually reads from the
    // active game context. Damage dispatch also supplies a verified world.
    const auto currentWorld = observedWorld.load(std::memory_order_relaxed);
    const auto damageWorld = lastDamageWorld.load(std::memory_order_relaxed);
    const auto world = currentWorld ? currentWorld : damageWorld;
    if (!world) return HudState::Waiting;
    if (NativeLoadingIndicator(world)) return HudState::Waiting;
    if (FullscreenFade(world)) return HudState::Waiting;
    const auto flags = Guest<uint64_t>(world + 0x210);
    // The field HUD and BGM both test FullscreenMenu at bit 35.
    constexpr uint64_t fullscreenMenu = 1ULL << 35;
    // isEvent, realtime-event, and talk-event predicates.
    constexpr uint64_t eventFlags = (1ULL << 17) | (1ULL << 18) | (1ULL << 23) | (1ULL << 25);
    const auto sequence = ScreenSequence(world);
    if (sequence == HudState::Waiting) return sequence;
    if (NativeQuestPrompt()) return HudState::Menu;
    if (NativeModalPrompt(world)) return HudState::Menu;
    if (trialShops.load(std::memory_order_relaxed)) return HudState::Menu;
    if (!HasActiveParty(world) && damageWorld != world)
        return HudState::Waiting;
    if ((flags & fullscreenMenu) || sequence == HudState::Menu) return HudState::Menu;
    if (hideDuringEvents && (flags & eventFlags)) return HudState::Event;
    return HudState::Gameplay;
}

bool NativeBattleFocus() {
    // 61CC30 resolves this world module. 59B628 sets/clears its active
    // player focus flag as Engage/Disengage is accepted, before attack range.
    const auto world = observedWorld.load(std::memory_order_relaxed);
    const auto module = world ? WorldModule(world, 0x7100BD33E8ULL) : 0;
    const auto component = Guest<uint64_t>(module + 0x40);
    return component >= 8 && (Guest<uint32_t>(component - 8 + 0x7d0) & 1);
}

bool ArtCombatPhase(uint64_t palette) {
    const auto phase = Guest<uint32_t>(palette + 0x1c4);
    return phase <= 4 && (phase != 0 || NativeBattleFocus());
}

bool OrdinaryArtPalette(uint64_t palette, bool allowPartyBank = false) {
    // The native battle palette update ignores hidden or input-locked
    // palettes. Bit 6 switches banks, and +0x5c selects a follow-up menu.
    // The native center-command setup selects Engage in phase zero and the
    // ordinary combat commands in phases 1-4.
    const auto flags = Guest<uint32_t>(palette + 0x54);
    if (!ArtCombatPhase(palette) || (flags & (allowPartyBank ? 5 : 0x45)) != 1 || Guest<uint32_t>(palette + 0x5c))
        return false;
    const auto view = Guest<uint64_t>(Guest<uint64_t>(palette + 0x28) + 8);
    return Guest<uint64_t>(view + 0xfe8) != 0 && Guest<uint32_t>(palette + 0x1c8) < 9;
}

bool DirectCapturePalette(uint64_t palette) {
    if (!ArtCombatPhase(palette) || !(Guest<uint32_t>(palette + 0x54) & 1) ||
        Guest<uint32_t>(palette + 0x5c) > 1 || Guest<uint32_t>(palette + 0x1c8) >= 9) return false;
    const auto view = Guest<uint64_t>(Guest<uint64_t>(palette + 0x28) + 8);
    return Guest<uint64_t>(view + 0xfe8) != 0;
}

// Caller holds controllerLock. Modifier menus lock the palette, not ownership
// of the two-trigger bypass. A render snapshot's age cannot leak the chord.
uint64_t LiveDirectPalette() {
    return artCapturePalette && Guest<uint64_t>(artCapturePalette) == artCaptureVtable &&
        DirectCapturePalette(artCapturePalette) ? artCapturePalette : 0;
}

bool NativeTimingCircle() {
    const auto owner = nativeQteOwner.load(std::memory_order_relaxed);
    // The view remains visible throughout the success/failure animation.
    // Only its registered B-input listener owns input: 2E8908 links the
    // node at model+D8; 2E8A54/2E8ACC unlink it on timeout or a press.
    // 604E90 restores both links to the node itself before result playback.
    const auto next = owner ? Guest<uint64_t>(owner + 0xe0) : 0;
    return next && next != owner + 0xd8;
}

bool NativeAllyInteraction() {
    // Action controller 33CF00 publishes the actual three context prompts.
    // Down/B is bit 1 of +158, with its command at +170 (33D410).
    // The help/notification timer at 24F470 is deliberately not consulted.
    const auto action = nativeActionPrompt.load(std::memory_order_relaxed);
    if (!action || !(Guest<uint32_t>(action + 0x164) & 1) ||
        !(Guest<uint32_t>(action + 0x158) & 2) || !Guest<uint64_t>(action + 0xc0)) return false;
    const auto view = Guest<uint64_t>(action + 0x150);
    const auto command = Guest<uint32_t>(action + 0x170);
    // 248850 fills Down_mc at view+50; 249210/249270 clear visibility bit 1.
    // Require the input owner and visible HUD to agree, not a nearby actor.
    return view && Guest<uint64_t>(view + 8) && (Guest<uint32_t>(view + 0x10) & 2) &&
        command >= 1 && command <= 10 && Guest<uint32_t>(view + 0x50) == command;
}

bool ArtCombatActive() {
    const auto world = observedWorld.load(std::memory_order_relaxed);
    // The ChainAttack sequence sets this bit on entry and clears it on exit.
    return world && !(Guest<uint64_t>(world + 0x150) & 0x2000);
}

const wchar_t* CharacterName(uint16_t row) {
    switch (row) {
    case 1: return L"Shulk";
    case 2: return L"Reyn";
    case 3: case 8: return L"Fiora";
    case 4: case 12: case 13: return L"Dunban";
    case 5: return L"Sharla";
    case 6: return L"Riki";
    case 7: return L"Melia";
    case 9: return L"Dickson";
    case 10: return L"Mumkhar";
    case 11: return L"Alvis";
    case 14: return L"Kino";
    case 15: return L"Nene";
    case 16: return L"Wunwun";
    case 17: return L"Tutu";
    case 18: return L"Drydry";
    case 19: return L"Fofora";
    case 20: return L"Faifa";
    case 21: return L"Hekasa";
    case 22: return L"Setset";
    case 23: return L"Tei-Tei";
    case 24: return L"Nonona";
    case 25: return L"Dekadeka";
    case 26: return L"Evelen";
    case 27: return L"Tentoo";
    default: return nullptr;
    }
}

Meter Snapshot() {
    const auto world = observedWorld.load(std::memory_order_relaxed);
    const auto party = ActiveFormation(world);
    AcquireSRWLockExclusive(&lock);
    const auto now = GetTickCount64();
    // Silence only ends a fight whose native engagement was never observed.
    if (meter.active && !meter.participantCount && now - meter.lastHit >= QuietMs) {
        Finish(meter.lastHit);
    }
    Meter snapshot = meter;
    const auto active = features.load(std::memory_order_relaxed);
    snapshot.showDamage = (active & DamageFeature) != 0;
    for (size_t i = 0; (active & CooldownFeature) && i < snapshot.cooldowns.size(); ++i) {
        const auto& sample = latestCooldowns[i];
        // Native Arts ticks can pause while the field HUD stays visible (such as opening a chest).
        // Keep the last native value for the same formation and let the common HUD gate handle visibility.
        if (sample.character && sample.character == party[i + 1] && sample.world == world)
            snapshot.cooldowns[i] = sample;
    }
    ReleaseSRWLockExclusive(&lock);
    return snapshot;
}

void DrawTextLine(HDC dc, const wchar_t* value, RECT rect, UINT flags, COLORREF color) {
    SetTextColor(dc, color);
    DrawTextW(dc, value, -1, &rect, flags | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}

void FormatComboLabel(wchar_t (&label)[48], const ComboCooldown& combo) {
    const wchar_t* state = L"";
    wchar_t timer[16]{};
    switch (combo.state) {
    case ComboState::Cooling:
    case ComboState::CoolingRestricted:
        swprintf(timer, std::size(timer), L"%.1fs", (std::max)(0.1F, combo.seconds));
        state = timer;
        break;
    case ComboState::NeedsSetup: state = L"Needs setup"; break;
    case ComboState::Restricted: state = combo.requirement; break;
    case ComboState::Chance: state = L"Chance"; break;
    case ComboState::Ready:
    case ComboState::None: break;
    }
    if (combo.equipped > 1)
        swprintf(label, std::size(label), L"%ls%ls%u/%u ready", state, *state ? L" · " : L"",
            combo.ready, combo.equipped);
    else
        swprintf(label, std::size(label), L"%ls", state);
}

enum class ComboGlyph { Break, Topple, Daze };

COLORREF CharacterColor(uint16_t character) {
    switch (character) {
    case 1: return RGB(97, 207, 247);
    case 2: return RGB(241, 169, 93);
    case 3: case 8: return RGB(229, 131, 176);
    case 4: case 12: case 13: return RGB(240, 128, 110);
    case 5: return RGB(121, 213, 166);
    case 6: return RGB(224, 199, 104);
    case 7: return RGB(178, 151, 248);
    case 9: return RGB(187, 146, 107);
    case 10: return RGB(226, 91, 112);
    case 11: return RGB(229, 224, 196);
    case 14: return RGB(164, 214, 95);
    case 15: return RGB(100, 158, 235);
    case 16: return RGB(92, 173, 123);
    case 17: return RGB(199, 145, 223);
    case 18: return RGB(105, 197, 200);
    case 19: return RGB(251, 170, 207);
    case 20: return RGB(237, 110, 64);
    case 21: return RGB(171, 175, 136);
    case 22: return RGB(67, 201, 159);
    case 23: return RGB(141, 182, 250);
    case 24: return RGB(153, 132, 209);
    case 25: return RGB(207, 157, 147);
    case 26: return RGB(255, 222, 134);
    case 27: return RGB(218, 113, 214);
    default: return RGB(146, 181, 205);
    }
}

void Fill(HDC dc, RECT area, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

COLORREF Blend(COLORREF base, COLORREF tint, int percent) {
    const auto mix = [percent](int from, int to) { return from + (to - from) * percent / 100; };
    return RGB(mix(GetRValue(base), GetRValue(tint)), mix(GetGValue(base), GetGValue(tint)),
        mix(GetBValue(base), GetBValue(tint)));
}

constexpr auto PanelBackground = RGB(48, 40, 34);

uint32_t DibPixel(COLORREF color) {
    return (static_cast<uint32_t>(GetRValue(color)) << 16) |
        (static_cast<uint32_t>(GetGValue(color)) << 8) | GetBValue(color);
}

void DrawSquareBitmap(HDC dc, int x, int y, int size, int width, int height, const uint32_t* pixels) {
    BITMAPINFO bitmap{};
    bitmap.bmiHeader.biSize = sizeof(bitmap.bmiHeader);
    bitmap.bmiHeader.biWidth = width;
    bitmap.bmiHeader.biHeight = -height;
    bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32;
    bitmap.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(dc, x, y, size, size, 0, 0, width, height, pixels,
        &bitmap, DIB_RGB_COLORS, SRCCOPY);
}

void DrawCharacterDot(HDC dc, int top, int bottom, COLORREF color) {
    constexpr int x = 17;
    constexpr int size = 9;
    constexpr int maxPixels = 128;
    const int y = (top + bottom - size) / 2;
    POINT bounds[]{{x, y}, {x + size, y + size}};
    if (!LPtoDP(dc, bounds, 2)) return;
    const int width = bounds[1].x - bounds[0].x;
    const int height = bounds[1].y - bounds[0].y;
    if (width < 1 || height < 1 || width > maxPixels || height > maxPixels) return;
    std::array<uint32_t, maxPixels * maxPixels> pixels;
    const double radius = (std::min)(width, height) / 2.0 - 0.5;
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            const double distance = std::hypot(col + 0.5 - width / 2.0, row + 0.5 - height / 2.0);
            const int coverage = static_cast<int>(100 * std::clamp(radius + 0.5 - distance, 0.0, 1.0));
            pixels[row * width + col] = DibPixel(Blend(PanelBackground, color, coverage));
        }
    }
    DrawSquareBitmap(dc, x, y, size, width, height, pixels.data());
}

constexpr int StatusSize = 32;
using StatusTile = std::array<uint32_t, StatusSize * StatusSize>;

struct ComboIcons {
    std::array<StatusTile, 3> ready{}, cooling{};
    bool loaded = false;
};

uint64_t LittleEndian(const uint8_t* bytes, size_t size) {
    uint64_t result = 0;
    for (size_t i = 0; i < size; ++i) result |= static_cast<uint64_t>(bytes[i]) << (8 * i);
    return result;
}

void DecodeStatusBlock(const uint8_t* block, int x, int y, StatusTile& ready, StatusTile& cooling) {
    const auto color = [](uint32_t value) {
        const auto red = (value >> 11) & 31;
        const auto green = (value >> 5) & 63;
        const auto blue = value & 31;
        return RGB((red << 3) | (red >> 2), (green << 2) | (green >> 4), (blue << 3) | (blue >> 2));
    };
    const auto a = color(LittleEndian(block + 8, 2));
    const auto b = color(LittleEndian(block + 10, 2));
    const auto interpolate = [a, b](unsigned weight) {
        const auto mix = [weight](unsigned u, unsigned v) { return ((3 - weight) * u + weight * v) / 3; };
        return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)),
            mix(GetBValue(a), GetBValue(b)));
    };
    const COLORREF palette[]{a, b, interpolate(1), interpolate(2)};
    std::array<unsigned, 8> alpha{block[0], block[1]};
    const unsigned steps = alpha[0] > alpha[1] ? 7 : 5;
    for (unsigned i = 1; i < steps; ++i) alpha[i + 1] = ((steps - i) * alpha[0] + i * alpha[1]) / steps;
    if (steps == 5) alpha[7] = 255;
    auto alphaBits = LittleEndian(block + 2, 6);
    auto colorBits = LittleEndian(block + 12, 4);
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            const auto pixel = (y + row) * StatusSize + x + col;
            const int opacity = alpha[alphaBits & 7] * 100 / 255;
            const auto tint = palette[colorBits & 3];
            ready[pixel] = DibPixel(Blend(PanelBackground, tint, opacity));
            cooling[pixel] = DibPixel(Blend(PanelBackground, tint, opacity * 42 / 100));
            alphaBits >>= 3;
            colorBits >>= 2;
        }
    }
}

ComboIcons LoadComboIcons(const std::filesystem::path& romfs) {
    ComboIcons icons{};
    std::array<uint8_t, 16384> atlas{};
    std::ifstream input(romfs / L"menu/image/icon_btl_status.wilay", std::ios::binary | std::ios::ate);
    if (!input || input.tellg() != static_cast<std::streamoff>(atlas.size())) return icons;
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(atlas.data()), atlas.size())) return icons;
    // Switch 2 2.0.0 compact status sheet. Texture data begins at 4096,
    // and its LBIM footer identifies a 128x32 BC3 texture.
    const auto footer = atlas.data() + atlas.size() - 40;
    const auto table = atlas.data() + 602;
    if (std::string_view(reinterpret_cast<const char*>(atlas.data()), 4) != "LAHD" ||
        LittleEndian(atlas.data() + 36, 4) != 602 ||
        LittleEndian(table, 4) != 24 || LittleEndian(table + 4, 4) != 1 ||
        LittleEndian(table + 28, 4) != 4096 - 602 || LittleEndian(table + 32, 4) != atlas.size() - 4096 ||
        std::string_view(reinterpret_cast<const char*>(footer + 36), 4) != "LBIM" ||
        LittleEndian(footer + 8, 4) != 128 || LittleEndian(footer + 12, 4) != StatusSize ||
        LittleEndian(footer + 24, 4) != 68) return icons;
    constexpr int slots[]{3, 2, 0}; // Break, Topple, Daze. Sleep is slot 1.
    for (size_t i = 0; i < std::size(slots); ++i) {
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                // Tegra block-linear storage with one GOB per column in this mip.
                const int bx = slots[i] * 8 + x;
                const int offset = 4096 + bx / 4 * 512 + bx % 4 / 2 * 256 +
                    y / 2 * 64 + bx % 2 * 32 + y % 2 * 16;
                DecodeStatusBlock(atlas.data() + offset, x * 4, y * 4, icons.ready[i], icons.cooling[i]);
            }
        }
    }
    icons.loaded = true;
    return icons;
}

ComboIcons LoadInstalledComboIcons() {
    wchar_t ini[MAX_PATH]{};
    wchar_t romfs[MAX_PATH]{};
    const auto length = GetFullPathNameW(L"nxrt.ini", MAX_PATH, ini, nullptr);
    if (length && length < MAX_PATH)
        GetPrivateProfileStringW(L"fs", L"romfs", L"romfs", romfs, MAX_PATH, ini);
    return LoadComboIcons(romfs[0] ? romfs : L"romfs");
}

void DrawFallbackComboGlyph(HDC dc, int x, int y, ComboGlyph glyph, COLORREF color, int size) {
    const auto unit = [size](int value) { return (value * size + 11) / 22; };
    const auto pen = CreatePen(PS_SOLID, unit(2), color);
    const auto oldPen = SelectObject(dc, pen);
    const auto oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    const auto stroke = [dc, x, y, unit](int x0, int y0, int x1, int y1) {
        MoveToEx(dc, x + unit(x0), y + unit(y0), nullptr);
        LineTo(dc, x + unit(x1), y + unit(y1));
    };
    const auto path = [dc, x, y, unit](std::initializer_list<POINT> points) {
        const auto start = points.begin();
        MoveToEx(dc, x + unit(start->x), y + unit(start->y), nullptr);
        for (auto point = start + 1; point != points.end(); ++point)
            LineTo(dc, x + unit(point->x), y + unit(point->y));
    };
    switch (glyph) {
    case ComboGlyph::Break:
        path({{11, 4}, {5, 11}, {9, 16}});
        path({{13, 6}, {18, 11}, {11, 18}});
        path({{13, 7}, {9, 11}, {13, 12}, {10, 16}});
        break;
    case ComboGlyph::Topple:
        path({{5, 7}, {11, 13}, {17, 7}});
        stroke(5, 17, 17, 17);
        break;
    case ComboGlyph::Daze:
        path({{11, 3}, {13, 9}, {19, 11}, {13, 13}, {11, 19}, {9, 13},
            {3, 11}, {9, 9}, {11, 3}});
        break;
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

constexpr int HeaderHeight = 33;
constexpr int RowTop = 55;
constexpr int FooterHeight = 24;
constexpr int CooldownHeaderHeight = 26;
constexpr int CooldownRowHeight = 30;
constexpr int CooldownIconSize = 27;

int RowPitch(bool dense) { return dense ? 27 : 32; }

int StatsHeight(unsigned actors, bool dense) {
    return actors ? RowTop + RowPitch(dense) * static_cast<int>(actors) + 6 : 64;
}

int CooldownHeight(const CooldownRows& rows) {
    const auto count = std::count_if(rows.begin(), rows.end(), [](const auto& row) { return row.character != 0; });
    return count ? CooldownHeaderHeight + CooldownRowHeight * static_cast<int>(count) + 5 : 0;
}

int LayoutHeight(unsigned actors, bool dense, bool moving, const CooldownRows& rows, bool showDamage) {
    const int cooldowns = CooldownHeight(rows);
    return (showDamage || !cooldowns ? StatsHeight(actors, dense) : HeaderHeight) + cooldowns
        + (moving ? FooterHeight : 0);
}

int PanelHeight(unsigned actors, bool dense, bool moving, const CooldownRows& rows = {}, bool showDamage = true) {
    return OverlayPixels(LayoutHeight(actors, dense, moving, rows, showDamage));
}

POINT PanelOffset(POINT saved, RECT client, int height) {
    const auto limitX = (std::max)(0L, client.right - PanelWidth);
    const auto limitY = (std::max)(0L, client.bottom - height);
    const auto x = saved.x == DefaultX ? DefaultInset :
        saved.x < 0 ? limitX - DefaultInset : saved.x - (PanelWidth - SavedPositionWidth);
    const auto y = saved.y < 0 ? limitY - DefaultInset : saved.y;
    return {
        std::clamp(x, 0L, limitX),
        std::clamp(y, 0L, limitY),
    };
}

bool SaveLayout() {
    if (!settingsFile[0]) return false;
    const auto write = [](const wchar_t* key, int value) {
        wchar_t text[24];
        swprintf(text, std::size(text), L"%d", value);
        return WritePrivateProfileStringW(L"Overlay", key, text, settingsFile) != 0;
    };
    // Commit the version last. Leave legacy X/Y untouched for rollback.
    return write(L"ScalePercent", overlayLayout.zoom) && write(L"PositionU", overlayLayout.u) &&
        write(L"PositionV", overlayLayout.v) && write(L"CustomPosition", overlayLayout.custom) &&
        write(L"LayoutVersion", 1);
}

void LoadLayout() {
    const auto read = [](const wchar_t* key, int fallback) {
        return static_cast<int>(GetPrivateProfileIntW(L"Overlay", key, fallback, settingsFile));
    };
    overlayLayout = {};
    overlayLayout.zoom = std::clamp(read(L"ScalePercent", 100), 60, 160);
    const int u = read(L"PositionU", -1), v = read(L"PositionV", -1);
    const int custom = read(L"CustomPosition", -1);
    layoutMigrated = read(L"LayoutVersion", 0) == 1 && u >= 0 && u <= 10000 &&
        v >= 0 && v <= 10000 && (custom == 0 || custom == 1);
    if (layoutMigrated) {
        overlayLayout.u = u; overlayLayout.v = v; overlayLayout.custom = custom != 0;
    }
}

void MigrateLayout(RECT client, RECT viewport, int logicalHeight) {
    if (layoutMigrated || viewport.right <= viewport.left || viewport.bottom <= viewport.top) return;
    if (panelPosition.x != DefaultX || panelPosition.y != DefaultY) {
        const auto legacy = PanelOffset(panelPosition, client, OverlayPixels(logicalHeight));
        const auto geometry = xeno_overlay::Calculate(viewport, LayoutWidth, logicalHeight, overlayLayout);
        xeno_overlay::Place(overlayLayout, geometry, legacy);
    }
    layoutMigrated = true;
    layoutDirty = !SaveLayout();
}

int CornerPixels(int width) {
    return (std::max)(1, MulDiv(PanelCornerDiameter, width, LayoutWidth));
}

struct BarAnimation {
    ULONGLONG encounter = 0;
    ULONGLONG paintedAt = 0;
    std::array<double, MaxActors> widths{};
    bool moving = false;
};

std::array<unsigned, MaxActors> UpdateBars(const Meter& data, BarAnimation& bars, ULONGLONG now) {
    std::array<unsigned, MaxActors> order{};
    for (unsigned i = 0; i < data.actorCount; ++i) order[i] = i;
    std::sort(order.begin(), order.begin() + data.actorCount, [&](unsigned a, unsigned b) {
        const auto left = data.actors[a].damage;
        const auto right = data.actors[b].damage;
        return left == right ? a < b : left > right;
    });
    if (bars.encounter != data.started) {
        bars.widths = {};
        bars.encounter = data.started;
    }
    unsigned long long dt = bars.paintedAt ? now - bars.paintedAt : 32;
    const double step = 1.0 - std::exp(-static_cast<double>(dt) / 95.0);
    bars.paintedAt = now;
    bars.moving = false;
    const auto leader = data.actors[order[0]].damage;
    for (unsigned i = 0; i < data.actorCount; ++i) {
        const double target = leader ? static_cast<double>(data.actors[i].damage) / leader : 0;
        auto& width = bars.widths[i];
        width += (target - width) * step;
        if (std::abs(width - target) < 0.002) width = target;
        else bars.moving = true;
    }
    return order;
}

BarAnimation barAnimation;
Meter displayedMeter;

void FormatAmount(wchar_t (&buffer)[32], double amount, bool perSecond) {
    constexpr double scales[]{1e3, 1e6, 1e9, 1e12, 1e15, 1e18};
    constexpr wchar_t labels[]{L'K', L'M', L'B', L'T', L'Q', L'E'};
    if (amount >= (perSecond ? 999.95 : 10000.0)) {
        unsigned unit = 0;
        while (unit + 1 < std::size(scales) && amount >= scales[unit + 1] * 0.99995) ++unit;
        swprintf(buffer, std::size(buffer), L"%.1f%lc", amount / scales[unit], labels[unit]);
    } else {
        swprintf(buffer, std::size(buffer), perSecond ? L"%.1f" : L"%.0f", amount);
    }
}

void FormatAmountToFit(HDC dc, wchar_t (&buffer)[32], double amount, bool perSecond, int width) {
    swprintf(buffer, std::size(buffer), perSecond ? L"%.1f" : L"%.0f", amount);
    const auto fits = [&] {
        SIZE extent{};
        return GetTextExtentPoint32W(dc, buffer, static_cast<int>(std::wcslen(buffer)), &extent) && extent.cx <= width;
    };
    if (fits()) return;
    constexpr wchar_t suffixes[]{L'K', L'M', L'B', L'T', L'Q', L'E'};
    for (const auto suffix : suffixes) {
        amount /= 1000.0;
        if (amount >= 999.95) continue;
        swprintf(buffer, std::size(buffer), L"%.1f%lc", amount, suffix);
        if (fits()) return;
        swprintf(buffer, std::size(buffer), L"%.0f%lc", amount, suffix);
        return;
    }
}

void DrawMeter(HDC dc, RECT area, const Meter& data, BarAnimation& bars, ULONGLONG now,
               bool dense, bool unlockedPanel) {
    constexpr auto light = RGB(243, 239, 230);
    constexpr auto damageText = RGB(219, 219, 216);
    constexpr auto dpsText = RGB(255, 248, 233);
    constexpr auto muted = RGB(187, 171, 150);
    constexpr auto quiet = RGB(172, 155, 136);
    constexpr auto accent = RGB(238, 222, 198);
    constexpr auto gold = RGB(249, 205, 119);
    constexpr auto track = RGB(76, 63, 54);
    const int clip = SaveDC(dc);
    if (!clip) return;
    const auto shape = CreateRoundRectRgn(0, 0, area.right, area.bottom,
        CornerPixels(area.right), CornerPixels(area.right));
    if (shape) SelectClipRgn(dc, shape);
    const auto deviceArea = area;
    const auto logicalHeight = LayoutHeight(data.actorCount, dense, unlockedPanel, data.cooldowns, data.showDamage);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, LayoutWidth, logicalHeight, nullptr);
    SetViewportExtEx(dc, area.right, area.bottom, nullptr);
    area = {0, 0, LayoutWidth, logicalHeight};
    Fill(dc, area, PanelBackground);
    for (int y = 0; y < HeaderHeight; ++y) {
        const auto shade = Blend(RGB(89, 73, 58), RGB(58, 47, 40), 100 * y / HeaderHeight);
        Fill(dc, {0, y, area.right, y + 1}, shade);
    }
    Fill(dc, {0, HeaderHeight - 1, area.right, HeaderHeight}, RGB(95, 79, 65));

    const auto makeFont = [](int pixels, int weight) {
        return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    };
    const auto font = makeFont(15, FW_SEMIBOLD);
    const auto caption = makeFont(13, FW_MEDIUM);
    const auto numbers = makeFont(16, FW_SEMIBOLD);
    const auto cooldownHeading = makeFont(14, FW_SEMIBOLD);
    const auto oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    const auto order = UpdateBars(data, bars, now);
    const int right = area.right - 12;
    const int titleLeft = 13;
    const int nameLeft = 33;
    const int dpsRight = right - 205;
    const int critRight = right - 141;
    const int highestRight = right - 56;
    const auto drawColumn = [&](int columnRight, const wchar_t* text, int top, int bottom, COLORREF color, UINT flags = 0) {
        const int width = columnRight == right ? 48 : columnRight == dpsRight ? 60 : columnRight == critRight ? 56 : 77;
        DrawTextLine(dc, text, {columnRight - width, top, columnRight, bottom}, DT_RIGHT | flags, color);
    };
    const auto title = !data.showDamage ? L"Combo Arts Cooldowns" :
        data.enemyName[0] ? data.enemyName.data() : L"Combat Meter";
    if (!data.showDamage) SelectObject(dc, cooldownHeading);
    DrawTextLine(dc, title, {titleLeft, 0, right - (data.showDamage && data.started ? 120 : 0), HeaderHeight},
        DT_LEFT | DT_END_ELLIPSIS, accent);
    const double elapsed = ElapsedSeconds(data, now);
    wchar_t value[32];
    if (data.showDamage && data.started) {
        swprintf(value, std::size(value), data.active ? L"Combat  %.1fs" : L"Last fight  %.1fs", elapsed);
        SelectObject(dc, caption);
        DrawTextLine(dc, value, {140, 0, right, HeaderHeight}, DT_RIGHT, data.active ? accent : quiet);
    }
    SelectObject(dc, caption);
    if (!data.showDamage) {
        if (!CooldownHeight(data.cooldowns))
            DrawTextLine(dc, L"Waiting for companion Arts", {titleLeft, HeaderHeight, right, 62}, DT_LEFT, muted);
    } else if (!data.actorCount) {
        const auto waiting = data.active ? L"Waiting for first hit" : L"Waiting for combat";
        DrawTextLine(dc, waiting, {titleLeft, HeaderHeight, right, 62}, DT_LEFT, muted);
    } else {
        drawColumn(dpsRight, L"DPS", HeaderHeight, RowTop - 2, muted, DT_NOCLIP);
        drawColumn(critRight, L"Crit %", HeaderHeight, RowTop - 2, muted, DT_NOCLIP);
        drawColumn(highestRight, L"Highest", HeaderHeight, RowTop - 2, muted, DT_NOCLIP);
        drawColumn(right, L"Total", HeaderHeight, RowTop - 2, muted, DT_NOCLIP);
        for (unsigned rank = 0; rank < data.actorCount; ++rank) {
            const unsigned slot = order[rank];
            const auto& actor = data.actors[slot];
            const auto color = CharacterColor(actor.character);
            const int top = RowTop + static_cast<int>(rank) * RowPitch(dense);
            const int bottom = top + RowPitch(dense) - 4;
            const int trackStart = nameLeft;
            const int trackEnd = right + 4;
            const int fillEnd = trackStart + static_cast<int>(
                std::round((trackEnd - trackStart) * bars.widths[slot]));
            Fill(dc, {trackStart, bottom - 3, trackEnd, bottom}, track);
            if (fillEnd > trackStart) {
                Fill(dc, {trackStart, bottom - 3, fillEnd, bottom}, Blend(track, color, 82));
                Fill(dc, {trackStart, bottom - 3, fillEnd, bottom - 2}, Blend(color, light, 30));
            }
            DrawCharacterDot(dc, top, bottom - 4, color);
            const auto name = CharacterName(actor.character);
            swprintf(value, std::size(value), L"Member %u", slot + 1);
            SelectObject(dc, font);
            DrawTextLine(dc, name ? name : value, {nameLeft, top, dpsRight - 60, bottom - 4},
                DT_LEFT | DT_END_ELLIPSIS, light);
            SelectObject(dc, numbers);
            if (elapsed > 0) FormatAmountToFit(dc, value, actor.damage / elapsed, true, 60);
            else std::wcscpy(value, L"--");
            drawColumn(dpsRight, value, top, bottom - 4, dpsText);
            const double criticalPercent = actor.hits ? 100.0 * actor.criticalHits / actor.hits : 0.0;
            if(actor.hits)swprintf(value, std::size(value), L"%.1f%%", criticalPercent);
            else std::wcscpy(value,L"—");
            drawColumn(critRight, value, top, bottom - 4, damageText);
            if(actor.hits)FormatAmountToFit(dc, value, actor.highestHit, false, 77);
            else std::wcscpy(value,L"—");
            drawColumn(highestRight, value, top, bottom - 4, damageText);
            FormatAmountToFit(dc, value, static_cast<double>(actor.damage), false, 48);
            drawColumn(right, value, top, bottom - 4, damageText);
        }
    }
    if (CooldownHeight(data.cooldowns)) {
        static const auto statusIcons = LoadInstalledComboIcons();
        const int top = data.showDamage ? StatsHeight(data.actorCount, dense) : HeaderHeight;
        Fill(dc, {titleLeft, top, right, top + 1}, track);
        SelectObject(dc, cooldownHeading);
        constexpr COLORREF colors[]{RGB(241, 165, 190), RGB(183, 218, 145), RGB(253, 218, 141)};
        constexpr ComboGlyph icons[]{ComboGlyph::Break, ComboGlyph::Topple, ComboGlyph::Daze};
        DrawTextLine(dc, data.showDamage ? L"Combo Arts Cooldowns" : L"Companions",
            {titleLeft, top + 2, right, top + CooldownHeaderHeight}, DT_LEFT, muted);
        SelectObject(dc, font);
        int y = top + CooldownHeaderHeight;
        for (const auto& ally : data.cooldowns) {
            if (!ally.character) continue;
            const auto name = CharacterName(ally.character);
            SIZE nameSize{};
            GetTextExtentPoint32W(dc, name, static_cast<int>(std::wcslen(name)), &nameSize);
            const int iconStart = nameLeft + nameSize.cx + 3;
            DrawCharacterDot(dc, y, y + CooldownRowHeight, CharacterColor(ally.character));
            DrawTextLine(dc, name, {nameLeft, y, iconStart, y + CooldownRowHeight}, DT_LEFT, light);
            if (std::none_of(ally.combos.begin(), ally.combos.end(), [](const auto& combo) { return combo.equipped; })) {
                DrawTextLine(dc, L"No tracked combo Arts", {iconStart, y, right, y + CooldownRowHeight},
                    DT_LEFT, muted);
            }
            int x = iconStart;
            for (size_t i = 0; i < ally.combos.size(); ++i) {
                const auto& combo = ally.combos[i];
                if (!combo.equipped) continue;
                const bool bright = combo.state == ComboState::Ready || combo.state == ComboState::Chance;
                const auto color = bright ? colors[i] : Blend(track, colors[i], 40);
                const int iconY = y + (CooldownRowHeight - CooldownIconSize) / 2;
                if (statusIcons.loaded)
                    DrawSquareBitmap(dc, x, iconY, CooldownIconSize, StatusSize, StatusSize,
                        (bright ? statusIcons.ready[i] : statusIcons.cooling[i]).data());
                else
                    DrawFallbackComboGlyph(dc, x, iconY, icons[i], color, CooldownIconSize);
                x += CooldownIconSize;
                wchar_t label[48]{};
                FormatComboLabel(label, combo);
                if (*label) {
                    SelectObject(dc, caption);
                    SIZE labelSize{};
                    GetTextExtentPoint32W(dc, label, static_cast<int>(std::wcslen(label)), &labelSize);
                    const int labelEnd = (std::min)(right, x + static_cast<int>(labelSize.cx) + 8);
                    const bool timerOnly = combo.equipped == 1 &&
                        (combo.state == ComboState::Cooling || combo.state == ComboState::CoolingRestricted);
                    const auto labelColor = combo.state == ComboState::Chance ? gold :
                        combo.state == ComboState::Ready ? RGB(190, 219, 162) : damageText;
                    if (!timerOnly && labelEnd > x + 8) {
                        const auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
                        const auto pen = SelectObject(dc, GetStockObject(NULL_PEN));
                        SetDCBrushColor(dc, Blend(PanelBackground, labelColor, 13));
                        RoundRect(dc, x, y + 5, labelEnd, y + CooldownRowHeight - 5, 8, 8);
                        SelectObject(dc, pen);
                        SelectObject(dc, brush);
                    }
                    DrawTextLine(dc, label, {x + 4, y, labelEnd - 4, y + CooldownRowHeight},
                        DT_LEFT | DT_END_ELLIPSIS, labelColor);
                    SelectObject(dc, font);
                    x = labelEnd;
                }
                x += 6;
            }
            y += CooldownRowHeight;
        }
    }
    if (unlockedPanel) {
        SelectObject(dc, caption);
        DrawTextLine(dc, L"Move: arrows / D-pad   Size: +/- / L/R", {titleLeft, area.bottom - FooterHeight,
            right, area.bottom - 2}, DT_LEFT, gold);
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
    DeleteObject(caption);
    DeleteObject(numbers);
    DeleteObject(cooldownHeading);
    RestoreDC(dc, clip);
    const auto border = CreateSolidBrush(unlockedPanel ? gold : RGB(143, 124, 102));
    if (shape) {
        FrameRgn(dc, shape, border, 1, 1);
        DeleteObject(shape);
    } else {
        FrameRect(dc, &deviceArea, border);
    }
    DeleteObject(border);
}

int MeterRenderFactor(int width) {
    // Rasterize small logical fonts at a useful device size before reducing
    // them. This also avoids GDI's coarse small-size hinting changing glyphs.
    if (width <= 0) return 1;
    constexpr int targetWidth = OverlayPixels(LayoutWidth * 2);
    return std::clamp((targetWidth + width - 1) / width, 1, 4);
}

void PaintMeter(HDC dc, RECT area, const Meter& data, BarAnimation& bars,
                ULONGLONG now, bool dense, bool editing) {
    const int factor = MeterRenderFactor(area.right);
    if (factor == 1 || area.right <= 0 || area.bottom <= 0) {
        DrawMeter(dc, area, data, bars, now, dense, editing);
        return;
    }
    const auto high = CreateCompatibleDC(dc);
    const auto bitmap = CreateCompatibleBitmap(dc, area.right * factor, area.bottom * factor);
    if (!high || !bitmap) {
        if (high) DeleteDC(high);
        if (bitmap) DeleteObject(bitmap);
        DrawMeter(dc, area, data, bars, now, dense, editing);
        return;
    }
    const auto previous = SelectObject(high, bitmap);
    const RECT source{0, 0, area.right * factor, area.bottom * factor};
    Fill(high, source, PanelBackground);
    DrawMeter(high, source, data, bars, now, dense, editing);
    const int saved = SaveDC(dc);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchBlt(dc, 0, 0, area.right, area.bottom, high, 0, 0, source.right, source.bottom, SRCCOPY);
    if (saved) RestoreDC(dc, saved);
    SelectObject(high, previous);
    DeleteObject(bitmap);
    DeleteDC(high);
}

LRESULT CALLBACK HudProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (message == WM_SIZE && LOWORD(lparam) && HIWORD(lparam)) {
        const auto region = CreateRoundRectRgn(0, 0, LOWORD(lparam), HIWORD(lparam),
            CornerPixels(LOWORD(lparam)), CornerPixels(LOWORD(lparam)));
        if (region && !SetWindowRgn(hwnd, region, FALSE)) DeleteObject(region);
    }
    if (message != WM_PAINT) return DefWindowProcW(hwnd, message, wparam, lparam);

    PAINTSTRUCT paint{};
    const auto dc = BeginPaint(hwnd, &paint);
    RECT area{};
    GetClientRect(hwnd, &area);
    const auto canvas = CreateCompatibleDC(dc);
    const auto pixels = CreateCompatibleBitmap(dc, area.right, area.bottom);
    if (!canvas || !pixels) {
        if (pixels) DeleteObject(pixels);
        if (canvas) DeleteDC(canvas);
        EndPaint(hwnd, &paint);
        return 0;
    }
    const auto previous = SelectObject(canvas, pixels);
    PaintMeter(canvas, area, displayedMeter, barAnimation, GetTickCount64(), compact, unlocked);
    BitBlt(dc, 0, 0, area.right, area.bottom, canvas, 0, 0, SRCCOPY);
    SelectObject(canvas, previous);
    DeleteObject(pixels);
    DeleteDC(canvas);
    EndPaint(hwnd, &paint);
    return 0;
}

enum class ArtPromptStyle { Switch, Xbox, PlayStation, Keyboard };

ArtPromptStyle ControllerPromptStyle(std::wstring style) {
    if (_wcsicmp(style.c_str(), L"keyboard") == 0 || _wcsicmp(style.c_str(), L"kbm") == 0)
        return ArtPromptStyle::Keyboard;
    if (_wcsicmp(style.c_str(), L"xbox") == 0) return ArtPromptStyle::Xbox;
    for (const auto name : {L"playstation", L"ps", L"ps4", L"ps5", L"dualsense"}) {
        if (_wcsicmp(style.c_str(), name) == 0) return ArtPromptStyle::PlayStation;
    }
    return ArtPromptStyle::Switch;
}

struct ArtHintSettings {
    ArtPromptStyle style = ArtPromptStyle::Switch;
    std::array<std::wstring, 4> labels;
    bool keepAspect = true;
    bool printedLabels = false;
    bool operator==(const ArtHintSettings&) const = default;
};

std::wstring InputWord(std::wstring value) {
    const auto first=value.find_first_not_of(L" \t"),last=value.find_last_not_of(L" \t");
    if(first==value.npos) return {};
    value=value.substr(first,last-first+1);
    std::transform(value.begin(),value.end(),value.begin(),[](wchar_t c){return std::towlower(c);});
    return value;
}

std::array<std::wstring,4> KeyboardArtLabels(const wchar_t* ini,bool directions) {
    std::vector<std::pair<std::wstring,std::wstring>> bindings;
    wchar_t sections[16384]{};
    bool configured=false;
    GetPrivateProfileSectionNamesW(sections,std::size(sections),ini);
    for(auto s=sections;*s;s+=std::wcslen(s)+1) if(_wcsnicmp(s,L"bindings.",9)==0) configured=true;
    if(!configured) return directions ? std::array<std::wstring,4>{L"",L"@wheelup",L"@wheeldown",L""} :
                                       std::array<std::wstring,4>{L"1",L"4",L"SPACE",L"E"};
    // Battle bindings override shared bindings. Menu-only keys cannot activate
    // Arts and must not appear as combat shortcuts.
    for(const auto section:{L"bindings.all",L"bindings.play"}) {
        wchar_t values[16384]{};
        if(GetPrivateProfileSectionW(section,values,std::size(values),ini)>=std::size(values)-2) continue;
        for(auto row=values;*row;row+=std::wcslen(row)+1) {
            const std::wstring text=row; const auto at=text.find(L'=');
            if(at==text.npos) continue;
            const auto key=InputWord(text.substr(0,at));
            auto value=text.substr(at+1); value=value.substr(0,value.find_first_of(L"#;"));
            const auto action=InputWord(value);
            auto entry=std::find_if(bindings.begin(),bindings.end(),[&](const auto& pair){return pair.first==key;});
            if(entry==bindings.end()) bindings.emplace_back(key,action); else entry->second=action;
        }
    }
    std::array<std::wstring,4> result{};
    constexpr const wchar_t* faces[]{L"y",L"x",L"b",L"a"};
    constexpr const wchar_t* arrows[]{L"left",L"up",L"down",L"right"};
    for(const auto& [key,action]:bindings) {
        if(action.find_first_of(L"@ +")!=action.npos) continue;
        std::wstring fallback=action.starts_with(L"btn_")?action.substr(4):action==L"confirm"?L"a":action==L"back"?L"b":L"";
        wchar_t mapped[96]{};
        GetPrivateProfileStringW(L"switch",action.c_str(),fallback.c_str(),mapped,std::size(mapped),ini);
        const std::wstring value=mapped;
        auto target=InputWord(value.substr(0,value.find_first_of(L"#;")));
        auto label=key;
        constexpr std::pair<const wchar_t*,const wchar_t*> aliases[]{
            {L"return",L"ENTER"},{L"escape",L"ESC"},{L"backspace",L"BACK"},
            {L"left ctrl",L"CTRL"},{L"right ctrl",L"CTRL"},{L"left shift",L"SHIFT"},{L"right shift",L"SHIFT"},
            {L"left alt",L"ALT"},{L"right alt",L"ALT"},
            {L"mouse1",L"@mouse1"},{L"mouse2",L"@mouse2"},{L"mouse3",L"@mouse3"},
            {L"wheelup",L"@wheelup"},{L"wheeldown",L"@wheeldown"},
            {L"up",L"@up"},{L"down",L"@down"},{L"left",L"@left"},{L"right",L"@right"}};
        std::transform(label.begin(),label.end(),label.begin(),[](wchar_t c){return std::towupper(c);});
        for(const auto& [from,to]:aliases) if(key==from) {label=to;break;}
        for(size_t i=0;i<result.size();++i)
            if(result[i].empty() && target==(directions?arrows[i]:faces[i])) result[i]=label;
    }
    return result;
}

ArtHintSettings LoadArtHintSettings(const wchar_t* ini, bool directions = false,
    const wchar_t* promptIni = xc1dePort ? L"nxrt.ini" : nullptr) {
    const auto read = [ini](const wchar_t* section, const wchar_t* key, const wchar_t* fallback) {
        wchar_t value[48]{};
        GetPrivateProfileStringW(section, key, fallback, value, std::size(value), ini);
        return std::wstring(value);
    };
    auto style = read(L"prompts", L"style", L"auto");
    if (promptIni && _wcsicmp(style.c_str(), L"auto") == 0) {
        wchar_t nativeStyle[48]{}, promptPath[MAX_PATH]{};
        const auto length = GetFullPathNameW(promptIni, std::size(promptPath), promptPath, nullptr);
        GetPrivateProfileStringW(L"prompts", L"style", L"auto", nativeStyle, std::size(nativeStyle),
            length && length < std::size(promptPath) ? promptPath : promptIni);
        style = nativeStyle;
    }
    if (_wcsicmp(style.c_str(), L"auto") == 0) {
        auto device = Environment(L"NXRT_MONADO_PROMPT_DEVICE");
        if (device.empty()) device = L"monado-data/prompt-device.txt";
        std::wifstream input{std::filesystem::path(device)};
        if (!(input >> style)) style = Environment(L"RECOMPLAUNCHER_PAD");
    }
    ArtHintSettings settings;
    settings.style = ControllerPromptStyle(style);
    settings.keepAspect = GetPrivateProfileIntW(L"display", L"keep_aspect", 1, ini) != 0;
    if(settings.style==ArtPromptStyle::Keyboard) {
        settings.labels=KeyboardArtLabels(ini,directions);
        return settings;
    }
    constexpr const wchar_t* keys[]{L"south", L"east", L"west", L"north",
        L"left_shoulder", L"right_shoulder", L"left_trigger", L"right_trigger",
        L"start", L"back", L"left_stick", L"right_stick", L"dpad_up", L"dpad_down", L"dpad_left", L"dpad_right"};
    constexpr const wchar_t* labels[][std::size(keys)]{
        {L"B", L"A", L"Y", L"X", L"L", L"R", L"ZL", L"ZR", L"+", L"−", L"L3", L"R3", L"↑", L"↓", L"←", L"→"},
        {L"A", L"B", L"X", L"Y", L"LB", L"RB", L"LT", L"RT", L"≡", L"▢", L"LS", L"RS", L"↑", L"↓", L"←", L"→"},
        {L"×", L"○", L"□", L"△", L"L1", L"R1", L"L2", L"R2", L"≡", L"▢", L"L3", L"R3", L"↑", L"↓", L"←", L"→"}};
    constexpr const wchar_t* defaults[]{L"b", L"a", L"y", L"x", L"l", L"r", L"zl", L"zr",
        L"plus", L"minus", L"lstick", L"rstick", L"up", L"down", L"left", L"right"};
    constexpr const wchar_t* mappedFaces[]{L"a", L"b", L"x", L"y"};
    const auto labelSetting = read(L"pad", L"label_abxy", L"0");
    settings.printedLabels = labelSetting == L"1" || _wcsicmp(labelSetting.c_str(), L"true") == 0 ||
        _wcsicmp(labelSetting.c_str(), L"yes") == 0 || _wcsicmp(labelSetting.c_str(), L"on") == 0;
    constexpr const wchar_t* actions[]{L"y", L"x", L"b", L"a"};
    constexpr const wchar_t* directionActions[]{L"left", L"up", L"down", L"right"};
    std::array<std::wstring, std::size(keys)> outputs;
    for (size_t i = 0; i < outputs.size(); ++i) outputs[i] = read(L"padmap", keys[i], L"default");
    for (const bool preferStock : {false, true}) {
        for (size_t i = 0; i < outputs.size(); ++i) {
            const bool stock = _wcsicmp(outputs[i].c_str(), L"default") == 0;
            if (stock != preferStock) continue;
            const auto output = stock ? (settings.printedLabels && i < 4 ? mappedFaces[i] : defaults[i]) : outputs[i].c_str();
            for (size_t slot = 0; slot < settings.labels.size(); ++slot) {
                if (settings.labels[slot].empty() && _wcsicmp(output, directions ? directionActions[slot] : actions[slot]) == 0)
                    settings.labels[slot] = labels[static_cast<int>(settings.style)][i];
            }
        }
    }
    return settings;
}

struct ArtGlyph {
    int side = 0;
    std::vector<uint32_t> pixels;
};

void TrimArtGlyph(ArtGlyph& glyph, unsigned alphaCutoff = 8, int padding = 4) {
    if (!glyph.side || glyph.pixels.size() != size_t(glyph.side * glyph.side)) return;
    int left = glyph.side, top = glyph.side, right = -1, bottom = -1;
    for (int y = 0; y < glyph.side; ++y) for (int x = 0; x < glyph.side; ++x)
        if ((glyph.pixels[y * glyph.side + x] >> 24) > alphaCutoff) {
            left = (std::min)(left, x); top = (std::min)(top, y);
            right = (std::max)(right, x); bottom = (std::max)(bottom, y);
        }
    if (right < left) { glyph = {}; return; }
    const int side = (std::min)(glyph.side, (std::max)(right - left + 1, bottom - top + 1) + padding);
    left = (std::clamp)((left + right + 1 - side) / 2, 0, glyph.side - side);
    top = (std::clamp)((top + bottom + 1 - side) / 2, 0, glyph.side - side);
    std::vector<uint32_t> pixels(side * side);
    for (int y = 0; y < side; ++y)
        std::copy_n(glyph.pixels.begin() + (top + y) * glyph.side + left, side, pixels.begin() + y * side);
    glyph.side = side;
    glyph.pixels = std::move(pixels);
}

void NormalizeArtFace(ArtGlyph& glyph,int padding) {
    TrimArtGlyph(glyph,128,padding);
    // Cropping the runtime's wide halo must not leave a translucent square.
    // Feather only the circular outer edge; retain the native badge body.
    for(int y=0;y<glyph.side;++y) for(int x=0;x<glyph.side;++x) {
        const float dx=x+.5f-glyph.side*.5f,dy=y+.5f-glyph.side*.5f;
        const float coverage=std::clamp(glyph.side*.5f-std::sqrt(dx*dx+dy*dy),0.f,1.f);
        auto& pixel=glyph.pixels[y*glyph.side+x];
        uint32_t result=0;
        for(unsigned shift:{0U,8U,16U,24U}) result|=uint32_t(((pixel>>shift)&255)*coverage+.5f)<<shift;
        pixel=result;
    }
}

using ArtGlyphs = std::array<ArtGlyph, 4>;

uint32_t PremultipliedGlyphPixel(const uint8_t* rgba) {
    const uint32_t alpha = rgba[3];
    return (alpha << 24) | ((rgba[0] * alpha / 255) << 16) |
        ((rgba[1] * alpha / 255) << 8) | (rgba[2] * alpha / 255);
}

ArtGlyphs ReadArtAtlas(const std::filesystem::path& path, const std::array<int, 4>& cells) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() < 4096 || input.tellg() > 4 * 1024 * 1024) return {};
    std::vector<uint8_t> bytes(static_cast<size_t>(input.tellg()));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return {};
    const auto footer = bytes.data() + bytes.size() - 40;
    if (std::string_view(reinterpret_cast<const char*>(bytes.data()), 4) != "LAHD" ||
        std::string_view(reinterpret_cast<const char*>(footer + 36), 4) != "LBIM" ||
        LittleEndian(footer + 24, 4) != 77) return {};
    const auto width = static_cast<int>(LittleEndian(footer + 8, 4));
    const auto height = static_cast<int>(LittleEndian(footer + 12, 4));
    if ((width != 384 && width != 512 && width != 768 && width != 1024) || height != width / 2) return {};
    const auto table = LittleEndian(bytes.data() + 36, 4);
    if (table + 8 >= bytes.size() || LittleEndian(bytes.data() + table + 4, 4) != 1) return {};
    const auto entry = table + LittleEndian(bytes.data() + table, 4);
    if (entry + 12 >= bytes.size()) return {};
    const auto start = table + LittleEndian(bytes.data() + entry + 4, 4);
    if (start >= bytes.size() - 40) return {};

    const int side = width / 8;
    const int blocks = side / 4;
    const int stride = (width + 15) / 16;
    int gobHeight = 1;
    // The 768×384 Switch 2 HUD atlas uses sixteen vertical GOBs per block.
    while (gobHeight < 16 && height / 4 > 8 * gobHeight) gobHeight *= 2;
    ArtGlyphs glyphs;
    for (size_t i = 0; i < glyphs.size(); ++i) {
        if (cells[i] < 0 || cells[i] >= 32) continue;
        auto& image = glyphs[i];
        image.side = side;
        image.pixels.resize(side * side);
        for (int y = 0; y < blocks; ++y) {
            for (int x = 0; x < blocks; ++x) {
                const int xb = ((cells[i] % 8) * blocks + x) * 16;
                const int yb = (cells[i] / 8) * blocks + y;
                const int gob = (yb / (8 * gobHeight)) * stride * gobHeight +
                    (xb / 64) * gobHeight + (yb % (8 * gobHeight)) / 8;
                const auto at = start + gob * 512 + (xb % 64 / 32) * 256 + (yb % 8 / 2) * 64 +
                    (xb % 32 / 16) * 32 + (yb % 2) * 16;
                if (at + 16 > bytes.size() - 40) return {};
                alignas(uint64_t) std::array<uint8_t, 16> block{};
                std::copy_n(bytes.data() + at, 16, block.data());
                std::array<uint8_t, 64> rgba{};
                bcdec_bc7(block.data(), rgba.data(), 16);
                for (int row = 0; row < 4; ++row)
                    for (int column = 0; column < 4; ++column)
                        image.pixels[(y * 4 + row) * side + x * 4 + column] =
                            PremultipliedGlyphPixel(rgba.data() + (row * 4 + column) * 4);
            }
        }
    }
    for (auto& glyph : glyphs) TrimArtGlyph(glyph);
    return glyphs;
}

bool HasArtGlyphs(const ArtGlyphs& glyphs) {
    return std::any_of(glyphs.begin(), glyphs.end(), [](const ArtGlyph& glyph) { return glyph.side > 0; });
}

ArtGlyphs LoadArtGlyphs(const ArtHintSettings& settings, bool directions = false) {
    if(settings.style==ArtPromptStyle::Keyboard) {
        ArtGlyphs glyphs;
        for(size_t i=0;i<glyphs.size();++i) if(!settings.labels[i].empty()) {
            glyphs[i].side=96;
            glyphs[i].pixels=monado_prompts::Paint(settings.labels[i]);
            TrimArtGlyph(glyphs[i]);
        }
        return glyphs;
    }
#ifdef XENO_MONADO_PROMPT_PIXELS
    if (!xc1dePort && settings.style != ArtPromptStyle::Switch) {
        ArtGlyphs glyphs;
        const bool ps = settings.style == ArtPromptStyle::PlayStation;
        const std::wstring_view faces = ps ? L"×○□△" : L"ABXY";
        constexpr std::wstring_view arrows = L"←↑↓→";
        for (size_t i = 0; i < glyphs.size(); ++i) {
            if (settings.labels[i].size() != 1) continue;
            auto tile = faces.find(settings.labels[i][0]);
            if (tile == faces.npos) {
                tile = arrows.find(settings.labels[i][0]);
                if (tile == arrows.npos) continue;
                tile += 4;
            }
            auto& glyph = glyphs[i];
            glyph.side = 96;
            const auto& pixels = XenoMonadoPrompts[(ps ? 8 : 0) + tile];
            glyph.pixels.assign(std::begin(pixels), std::end(pixels));
            TrimArtGlyph(glyph);
        }
        return glyphs;
    }
#endif
    constexpr std::array logicalCells{5, 4, 7, 6}; // Game atlas order is X, Y, A, B.
    if (xc1dePort) {
        if (settings.style == ArtPromptStyle::PlayStation && !directions) {
            constexpr int side = 96;
            constexpr size_t size = side * side * 4;
            std::ifstream file(std::filesystem::path(L"app/engine/xeno_dps_prompt_ps.rgba"), std::ios::binary | std::ios::ate);
            if (!file || file.tellg() != 4 * size) return {};
            constexpr std::wstring_view shapes = L"△□○×"; // Runtime shape enum, from its HUD painter.
            ArtGlyphs glyphs;
            std::vector<uint8_t> tile(size);
            for (size_t i = 0; i < glyphs.size(); ++i) {
                if (settings.labels[i].size() != 1) continue;
                const auto shape = shapes.find(settings.labels[i][0]);
                if (shape == shapes.npos) continue;
                file.seekg(shape * size);
                if (!file.read(reinterpret_cast<char*>(tile.data()), tile.size())) return {};
                glyphs[i].side = side;
                glyphs[i].pixels.resize(side * side);
                for (size_t j = 0; j < glyphs[i].pixels.size(); ++j)
                    glyphs[i].pixels[j] = PremultipliedGlyphPixel(tile.data() + j * 4);
            }
            // The runtime's face textures include a broad translucent halo.
            // Size the opaque badge body to match the D-pad badge diameter.
            for (auto& glyph : glyphs) NormalizeArtFace(glyph,4);
            return glyphs;
        }
        // XC1DE's Xbox patch reorders original face cells. Look up the
        // physical label so padmap and printed ABXY use the matching artwork.
        constexpr std::wstring_view letters = L"XYAB";
        std::array<int, 4> cells{};
        cells.fill(-1);
        for (size_t i = 0; i < cells.size(); ++i) {
            if (settings.labels[i].size() != 1) continue;
            const auto letter = letters.find(settings.labels[i][0]);
            if (letter != letters.npos) cells[i] = static_cast<int>(letter) + 4;
            constexpr std::wstring_view arrows = L"←↑↓→";
            constexpr int dpad[]{24, 22, 23, 25};
            const auto direction = arrows.find(settings.labels[i][0]);
            if (direction != arrows.npos) cells[i] = dpad[direction];
        }
        auto glyphs = ReadArtAtlas(L"app/engine/xeno_dps_prompt_hud.wilay", cells);
        if (!HasArtGlyphs(glyphs)) glyphs = ReadArtAtlas(L"romfs/menu/image/icon_button.wilay", cells);
        if (!directions && settings.style != ArtPromptStyle::Switch)
            for (auto& glyph : glyphs) NormalizeArtFace(glyph,2);
        return glyphs;
    }
    auto mappedCells = logicalCells;
    if (directions) {
        mappedCells.fill(-1);
        constexpr std::wstring_view arrows = L"←↑↓→";
        constexpr int dpad[]{24, 22, 23, 25};
        for (size_t i = 0; i < mappedCells.size(); ++i) {
            if (settings.labels[i].size() != 1) continue;
            const auto direction = arrows.find(settings.labels[i][0]);
            if (direction != arrows.npos) mappedCells[i] = dpad[direction];
        }
    }
    constexpr auto atlas = L"menu/image/icon_button.wilay";
    // The override atlas is fixed at launch and can belong to a different style.
    // Switch uses original artwork; other styles use the native vector painter.
    return settings.style == ArtPromptStyle::Switch ? ReadArtAtlas(std::filesystem::path(L"romfs") / atlas, mappedCells)
                                                   : ArtGlyphs{};
}

RECT ArtBadgeRect(RECT client, uint64_t bank, int index, bool keepAspect, bool diamond) {
    const LONG width = client.right - client.left;
    const LONG height = client.bottom - client.top;
    const LONG frameWidth = keepAspect ? (std::min<LONG>)(width, MulDiv(height, 16, 9)) : width;
    const LONG frameHeight = keepAspect ? (std::min<LONG>)(height, MulDiv(width, 9, 16)) : height;
    const auto slot = ArtSlotPosition(index + (bank == PadRight ? 5 : 0), diamond);
    const LONG centerX = client.left + width / 2 + MulDiv(slot.x, frameWidth, 1280);
    const LONG centerY = client.top + (height - frameHeight) / 2 + MulDiv((diamond ? 584 : 568) + slot.y, frameHeight, 720);
    const LONG diameter = (std::max)(18, MulDiv(diamond ? 22 : 19, frameHeight, 720));
    return {centerX - diameter / 2, centerY - diameter / 2,
        centerX - diameter / 2 + diameter, centerY - diameter / 2 + diameter};
}

LRESULT CALLBACK ArtHintProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message != WM_PAINT) return DefWindowProcW(hwnd, message, wParam, lParam);
    PAINTSTRUCT paint{};
    const auto dc = BeginPaint(hwnd, &paint);
    RECT area{};
    GetClientRect(hwnd, &area);
    const auto background = CreateSolidBrush(RGB(255, 0, 255));
    FillRect(dc, &area, background);
    DeleteObject(background);
    const auto disk = CreateSolidBrush(RGB(32, 28, 24));
    const auto outline = CreatePen(PS_SOLID, 1, RGB(194, 182, 164));
    const auto oldBrush = SelectObject(dc, disk);
    const auto oldPen = SelectObject(dc, outline);
    Ellipse(dc, 0, 0, area.right, area.bottom);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(disk);
    DeleteObject(outline);
    SetBkMode(dc, TRANSPARENT);
    const auto glyphFont = CreateFontW(-MulDiv(area.bottom, 5, 8), 0, 0, 0, FW_BOLD,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI Symbol");
    const auto font = SelectObject(dc, glyphFont);
    wchar_t label[12]{};
    GetWindowTextW(hwnd, label, std::size(label));
    auto color = RGB(255, 243, 218);
    if (GetWindowLongPtrW(hwnd, GWLP_USERDATA) == static_cast<LONG_PTR>(ArtPromptStyle::Xbox) && !label[1]) {
        switch (label[0]) {
        case L'A': color = RGB(137, 219, 111); break;
        case L'B': color = RGB(255, 128, 129); break;
        case L'X': color = RGB(125, 187, 255); break;
        case L'Y': color = RGB(255, 219, 115); break;
        }
    }
    DrawTextLine(dc, label, area, DT_CENTER, color);
    SelectObject(dc, font);
    DeleteObject(glyphFont);
    EndPaint(hwnd, &paint);
    return 0;
}

uint64_t ArtHintBank(ULONGLONG now) {
    AcquireSRWLockShared(&controllerLock);
    uint64_t bank = 0;
    if (const auto palette = LiveDirectPalette(); palette && OrdinaryArtPalette(palette)) {
        for (const auto& input : artInputs) {
            if (input.armed && now - input.sampledAt < 750) {
                bank = ArtBankDirections;
                break;
            }
        }
    }
    ReleaseSRWLockShared(&controllerLock);
    return NativeTimingCircle() || NativeQuestPrompt() || ReadHudState(true) != HudState::Gameplay ? 0 : bank;
}

uint32_t RenderArtGlyphPixel(const ArtGlyph& glyph, int x, int y, int side, bool backing) {
    uint32_t foreground = 0;
    if (side < glyph.side) {
        // Area filtering retains thin strokes when a 96px vector tile is
        // reduced to a small badge instead of discarding source pixels.
        const float scale = float(glyph.side) / side;
        const float left=x*scale, right=(x+1)*scale, top=y*scale, bottom=(y+1)*scale;
        std::array<float,4> channels{};
        for(int yy=int(top); yy<(std::min)(int(std::ceil(bottom)),glyph.side); ++yy)
            for(int xx=int(left); xx<(std::min)(int(std::ceil(right)),glyph.side); ++xx) {
                const float weight=((std::min)(right,float(xx+1))-(std::max)(left,float(xx))) *
                    ((std::min)(bottom,float(yy+1))-(std::max)(top,float(yy)));
                const auto p=glyph.pixels[yy*glyph.side+xx];
                for(unsigned c=0;c<4;++c) channels[c]+=((p>>(c*8))&255)*weight;
            }
        for(unsigned c=0;c<4;++c)
            foreground |= uint32_t((std::clamp)(channels[c]/(scale*scale)+.5f,0.0f,255.0f)) << (c*8);
    } else {
        const float sx = (std::clamp)((x + .5f) * glyph.side / side - .5f, 0.0f, float(glyph.side - 1));
        const float sy = (std::clamp)((y + .5f) * glyph.side / side - .5f, 0.0f, float(glyph.side - 1));
        const int x0 = int(sx), y0 = int(sy), x1 = (std::min)(x0 + 1, glyph.side - 1), y1 = (std::min)(y0 + 1, glyph.side - 1);
        const float fx = sx - x0, fy = sy - y0;
        // Interpolate premultiplied color and alpha together to avoid dark fringes.
        for (unsigned shift : {0U, 8U, 16U, 24U}) {
            const auto channel = [&](int xx, int yy) { return float((glyph.pixels[yy * glyph.side + xx] >> shift) & 255); };
            const auto top = channel(x0,y0) * (1-fx) + channel(x1,y0) * fx;
            const auto bottom = channel(x0,y1) * (1-fx) + channel(x1,y1) * fx;
            foreground |= uint32_t(top * (1-fy) + bottom * fy + .5f) << shift;
        }
    }
    if (!backing) return foreground;
    // Match the existing fallback badge's dark disk and muted warm rim. Keep
    // native glyph pixels on top, with transparent antialiased outer corners.
    const float dx = x + 0.5f - side * 0.5f, dy = y + 0.5f - side * 0.5f;
    const float radius = side * 0.48f, distance = std::sqrt(dx * dx + dy * dy);
    const float coverage = std::clamp(radius + 0.5f - distance, 0.0f, 1.0f);
    const float rim = std::clamp(distance - radius + (std::max)(1.0f, side * 0.025f), 0.0f, 1.0f);
    const auto alpha = static_cast<uint32_t>(236 * coverage);
    const auto channel = [alpha, rim](unsigned body, unsigned edge) {
        return static_cast<uint32_t>(body + (edge - float(body)) * rim) * alpha / 255;
    };
    const uint32_t background = (alpha << 24) | (channel(32, 194) << 16) |
        (channel(28, 182) << 8) | channel(24, 164);
    const auto inverse = 255 - (foreground >> 24);
    uint32_t pixel = 0;
    for (unsigned shift : {0U, 8U, 16U, 24U})
        pixel |= (((foreground >> shift) & 255) + ((((background >> shift) & 255) * inverse + 127) / 255)) << shift;
    return pixel;
}

bool PaintArtGlyph(HWND hint, const RECT& position, const ArtGlyph& glyph, bool backing) {
    const int side = position.right - position.left;
    const auto dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    BITMAPINFO surface{};
    surface.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    surface.bmiHeader.biWidth = side;
    surface.bmiHeader.biHeight = -side;
    surface.bmiHeader.biPlanes = 1;
    surface.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const auto dib = CreateDIBSection(dc, &surface, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib) {
        DeleteDC(dc);
        return false;
    }
    auto* pixels = static_cast<uint32_t*>(bits);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            pixels[y * side + x] = RenderArtGlyphPixel(glyph, x, y, side, backing);
    const auto old = SelectObject(dc, dib);
    POINT destination{position.left, position.top};
    SIZE extent{side, side};
    POINT source{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    const bool painted = UpdateLayeredWindow(hint, nullptr, &destination, &extent, dc, &source, 0, &blend, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    return painted;
}

bool ArtGlyphNeedsBacking(uint64_t bank, ArtPromptStyle style) {
    // Original Switch face glyphs have transparent letter cutouts. Over a
    // pale Art those cutouts disappear unless a dark surface sits beneath.
    return style != ArtPromptStyle::Keyboard && (bank == PadLeft || style == ArtPromptStyle::Switch);
}

void UpdateArtHints(std::array<HWND, 4>& hints, HWND owner, HINSTANCE instance, uint64_t bank,
                    const ArtHintSettings& settings, const ArtGlyphs& glyphs) {
    RECT area{};
    POINT origin{};
    const bool show = bank && GetClientRect(owner, &area) && ClientToScreen(owner, &origin);
    const bool diamond = diamondArtsApplied.load(std::memory_order_relaxed);
    for (size_t i = 0; i < hints.size(); ++i) {
        auto& hint = hints[i];
        const auto& glyph = glyphs[i];
        if (!show || (i == 2 && bank == PadRight && NativeAllyInteraction()) ||
            (!glyph.side && settings.labels[i].empty())) {
            if (IsWindowVisible(hint)) ShowWindow(hint, SW_HIDE);
            continue;
        }
        if (!IsWindow(hint)) {
            hint = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                L"XenoCombatArtHint", settings.labels[i].c_str(), WS_POPUP, 0, 0, 0, 0, owner, nullptr, instance, nullptr);
            if (!hint) continue;
            SetWindowLongPtrW(hint, GWLP_USERDATA, static_cast<LONG_PTR>(settings.style));
            if (!glyph.side) SetLayeredWindowAttributes(hint, RGB(255, 0, 255), 255, LWA_COLORKEY);
        }
        auto position = ArtBadgeRect(area, bank, static_cast<int>(i), settings.keepAspect, diamond);
        OffsetRect(&position, origin.x, origin.y);
        RECT current{};
        if (IsWindowVisible(hint) && GetWindowRect(hint, &current) && EqualRect(&current, &position)) continue;
        if (glyph.side) {
            if (PaintArtGlyph(hint, position, glyph, ArtGlyphNeedsBacking(bank, settings.style))) ShowWindow(hint, SW_SHOWNOACTIVATE);
        } else {
            SetWindowPos(hint, HWND_TOP, position.left, position.top, position.right - position.left,
                position.bottom - position.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
}

bool QuickKeyboardAvailable(const wchar_t* controlsFile, const wchar_t* runtimeFile = L"nxrt.ini") {
    for (const auto requested : {controlsFile, runtimeFile}) {
        wchar_t file[MAX_PATH]{};
        const auto length = GetFullPathNameW(requested, std::size(file), file, nullptr);
        if (!length || length >= std::size(file)) return false;
        wchar_t value[256]{};
        GetPrivateProfileStringW(L"fps", L"key", L"F10", value, std::size(value), file);
        if (_wcsicmp(value, L"F2") == 0) return false;
        GetPrivateProfileStringW(L"gfx", L"overlay_key", L"F1", value, std::size(value), file);
        if (_wcsicmp(value, L"F2") == 0) return false;
        wchar_t sections[16384]{};
        if (GetPrivateProfileSectionNamesW(sections, std::size(sections), file) >= std::size(sections) - 2) return false;
        for (auto section = sections; *section; section += std::wcslen(section) + 1) {
            if (_wcsnicmp(section, L"bindings.", 9) != 0) continue;
            GetPrivateProfileStringW(section, L"F2", L"", value, std::size(value), file);
            if (*value && _wcsicmp(value, L"none") != 0) return false;
        }
    }
    return true;
}

bool QuickControllerAvailable(const wchar_t* controlsFile, const wchar_t* runtimeFile = L"nxrt.ini") {
    for (const auto requested : {controlsFile, runtimeFile}) {
        wchar_t file[MAX_PATH]{};
        const auto length = GetFullPathNameW(requested, std::size(file), file, nullptr);
        if (!length || length >= std::size(file)) return false;
        wchar_t value[256]{};
        GetPrivateProfileStringW(L"gfx", L"overlay_pad", L"minus+plus", value, std::size(value), file);
        std::wstring chord(value);
        std::transform(chord.begin(), chord.end(), chord.begin(), [](wchar_t c) { return std::towlower(c); });
        uint64_t mask = 0;
        size_t start = 0;
        while (start < chord.size()) {
            const auto end = chord.find(L'+', start);
            const auto name = chord.substr(start, end == std::wstring::npos ? end : end - start);
            if (name == L"minus") mask |= 1ULL << 11;
            else if (name == L"rstick") mask |= 1ULL << 5;
            else if (name != L"none") mask |= 1ULL << 63;
            if (end == std::wstring::npos) break;
            start = end + 1;
        }
        if (mask && !(mask & ~QuickPadChord)) return false;
    }
    return true;
}

bool ToggleQuickArts() {
    if (!quickArtsMasterEnabled.load(std::memory_order_relaxed) || !settingsFile[0]) return false;
    const bool next = !quickArtsRequested.load(std::memory_order_relaxed);
    if (!WritePrivateProfileStringW(L"Controls", L"QuickArts", next ? L"1" : L"0", settingsFile)) {
        return false;
    }
    quickArtsRequested.store(next, std::memory_order_relaxed);
    SetFeatures(ProfileFeatures());
    return true;
}

DWORD WINAPI HudThread(void*) {
    xeno_dot::Trace dotTrace;
    if(dotDiagnostics){
#ifdef XENO_PAYLOAD_ID
        constexpr std::string_view dotBuild=XENO_PAYLOAD_ID;
#else
        constexpr std::string_view dotBuild="development";
#endif
        dotTrace.Start(std::filesystem::path(settingsFile).parent_path()/L"xeno/diagnostics",xc1dePort?2:1,dotBuild);
    }
    ULONGLONG nextDotFlush=0;
    const auto instance = GetModuleHandleW(nullptr);
    constexpr auto className = L"MonadoNextDpsOverlay";
    WNDCLASSW setup{};
    setup.hInstance = instance;
    setup.lpfnWndProc = HudProc;
    setup.lpszClassName = className;
    if (!RegisterClassW(&setup)) return 0;
    setup.lpfnWndProc = ArtHintProc;
    setup.lpszClassName = L"XenoCombatArtHint";
    RegisterClassW(&setup);

    wchar_t theme[16]{};
    GetPrivateProfileStringW(L"Overlay", L"Theme", L"native", theme, 16, settingsFile);
    compact = _wcsicmp(theme, L"compact") == 0;
    const auto opacity = std::clamp(GetPrivateProfileIntW(L"Overlay", L"Opacity", 232, settingsFile), 100U, 255U);
    const bool hideDuringEvents = GetPrivateProfileIntW(L"Overlay", L"HideDuringEvents", 1, settingsFile) != 0;
    panelPosition.x = static_cast<LONG>(GetPrivateProfileIntW(L"Overlay", L"X", DefaultX, settingsFile));
    panelPosition.y = static_cast<LONG>(GetPrivateProfileIntW(L"Overlay", L"Y", DefaultY, settingsFile));
    LoadLayout();
    HWND hud = nullptr;
    std::array<HWND, 4> artHints{};
    wchar_t controlsFile[MAX_PATH]{};
    GetFullPathNameW(L"controls.ini", std::size(controlsFile), controlsFile, nullptr);
    layoutKeepAspect = GetPrivateProfileIntW(L"display", L"keep_aspect", 1, controlsFile) != 0;
    bool quickKeyboardAvailable = QuickKeyboardAvailable(controlsFile);
    quickPadShortcutAvailable = QuickControllerAvailable(controlsFile);
    ArtHintSettings artHintSettings{};
    ArtGlyphs artGlyphs{};
    bool artHintsLoaded = false;
    ULONGLONG artHintsCheckedAt = 0;
    std::array<HWND, 4> directionHints{};
    ArtHintSettings directionHintSettings{};
    ArtGlyphs directionGlyphs{};
    bool enabled = true;
    bool hotkeysActive = false;
    bool toggleRegistered = false;
    bool moveRegistered = false;
    bool arrowsActive = false;
    bool quickHotkeysActive = false, quickRegistered = false;
    bool keyboardMove = false;
    HudState hudState = HudState::Waiting;
    ULONGLONG lastStateCheck = 0;
    ULONGLONG lastProfileCheck = 0;
    ULONGLONG lastPaint = 0;
    ULONGLONG lastLayoutSave = 0;
    MSG message{};
    for (;;) {
        if(dotDiagnostics&&GetTickCount64()>=nextDotFlush){
            std::array<xeno_dot::Record,512> rows{};
            AcquireSRWLockExclusive(&lock);
            const auto count=dotTracker.Drain(rows.data(),unsigned(rows.size()));
            const auto stats=dotTracker.Snapshot();
            ReleaseSRWLockExclusive(&lock);
            dotTrace.Flush(rows.data(),count,stats);nextDotFlush=GetTickCount64()+1000;
        }
        bool togglePressed = false;
        bool movePressed = false;
        bool quickPressed = false;
        POINT nudge{};
        int zoom = 0;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_HOTKEY) {
                togglePressed |= message.wParam == ToggleHotkey;
                movePressed |= message.wParam == MoveHotkey;
                quickPressed |= message.wParam == QuickArtsHotkey;
                if (message.wParam == FirstArrowHotkey) nudge.x -= 16;
                if (message.wParam == FirstArrowHotkey + 1) nudge.y -= 16;
                if (message.wParam == FirstArrowHotkey + 2) nudge.x += 16;
                if (message.wParam == FirstArrowHotkey + 3) nudge.y += 16;
                if (message.wParam >= FirstSizeHotkey && message.wParam < FirstSizeHotkey + std::size(SizeKeys))
                    zoom += (message.wParam == FirstSizeHotkey || message.wParam == FirstSizeHotkey + 2) ? -5 : 5;
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        const bool foreground = xeno_game_window::IsRenderWindow(GetForegroundWindow());
        const auto now = GetTickCount64();
        if (now - lastProfileCheck >= 250) {
            lastProfileCheck = now;
            const bool keyboardAvailable = QuickKeyboardAvailable(controlsFile);
            quickKeyboardAvailable = keyboardAvailable;
            const bool padAvailable = QuickControllerAvailable(controlsFile);
            quickPadShortcutAvailable = padAvailable;
            quickArtsMasterEnabled = (ProfileMasterFeatures() & QuickArtsFeature) != 0;
            quickArtsRequested = GetPrivateProfileIntW(L"Controls", L"QuickArts", 1, settingsFile) == 1;
            const auto active = ProfileFeatures();
            const auto previous = features.load(std::memory_order_relaxed);
            if (active != previous) {
                SetFeatures(active);
                if ((active & PanelFeatures) && !(previous & PanelFeatures)) enabled = true;
                if (!(active & PanelFeatures) || !(previous & PanelFeatures)) keyboardMove = unlocked = false;
            }
        }
        const bool wantQuickHotkey = foreground && quickKeyboardAvailable && quickArtsMasterEnabled.load(std::memory_order_relaxed);
        if (wantQuickHotkey != quickHotkeysActive) {
            quickHotkeysActive = wantQuickHotkey;
            if (wantQuickHotkey) {
                quickRegistered = RegisterHotKey(nullptr, QuickArtsHotkey, MOD_NOREPEAT, VK_F2);
            } else {
                if (quickRegistered) UnregisterHotKey(nullptr, QuickArtsHotkey);
                quickRegistered = false;
            }
        }
        const auto quickRequests = quickToggleRequests.exchange(0, std::memory_order_relaxed);
        if ((((quickPressed && wantQuickHotkey) ? 1U : 0U) + quickRequests) % 2 && foreground && ReadHudState(true) == HudState::Gameplay)
            ToggleQuickArts();
        const auto active = features.load(std::memory_order_relaxed);
        const bool showPanel = (active & PanelFeatures) != 0;
        const bool quickArts = (active & QuickArtsFeature) != 0;
        if (quickArts && (!artHintsLoaded || GetTickCount64() - artHintsCheckedAt >= 250)) {
            artHintsCheckedAt = GetTickCount64();
            const auto nextFaces = LoadArtHintSettings(controlsFile);
            const auto nextDirections = LoadArtHintSettings(controlsFile, true);
            if (!artHintsLoaded || !(nextFaces == artHintSettings) || !(nextDirections == directionHintSettings)) {
                for (auto* windows : {&artHints, &directionHints}) for (auto& hint : *windows) {
                    if (IsWindow(hint)) DestroyWindow(hint);
                    hint = nullptr;
                }
                artHintSettings = nextFaces;
                directionHintSettings = nextDirections;
                artGlyphs = LoadArtGlyphs(artHintSettings);
                directionGlyphs = LoadArtGlyphs(directionHintSettings, true);
                artHintsLoaded = true;
            }
        }
        const bool wantHotkeys = foreground && showPanel && quickKeyboardAvailable;
        if (wantHotkeys != hotkeysActive) {
            hotkeysActive = wantHotkeys;
            if (wantHotkeys) {
                toggleRegistered = RegisterHotKey(nullptr, ToggleHotkey, MOD_NOREPEAT | MOD_SHIFT, VK_F2);
                moveRegistered = RegisterHotKey(nullptr, MoveHotkey, MOD_NOREPEAT | MOD_CONTROL, VK_F2);
            } else {
                if (toggleRegistered) UnregisterHotKey(nullptr, ToggleHotkey);
                if (moveRegistered) UnregisterHotKey(nullptr, MoveHotkey);
                toggleRegistered = moveRegistered = false;
            }
        }
        if (!xeno_game_window::IsRenderWindow(gameWindow) || !IsWindow(hud)) {
            for (auto& hint : artHints) {
                if (IsWindow(hint)) DestroyWindow(hint);
                hint = nullptr;
            }
            for (auto& hint : directionHints) {
                if (IsWindow(hint)) DestroyWindow(hint);
                hint = nullptr;
            }
            if (IsWindow(hud)) DestroyWindow(hud);
            hud = nullptr;
            gameWindow = nullptr;
            EnumWindows(xeno_game_window::Find, reinterpret_cast<LPARAM>(&gameWindow));
            if (gameWindow) {
                // Match the host's coordinate space without changing process DPI policy.
                SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(gameWindow));
                hud = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                    WS_EX_TRANSPARENT, className, L"Xeno Combat Tools", WS_POPUP,
                    0, 0, PanelWidth, PanelHeight(0, compact, false), gameWindow, nullptr, instance, nullptr);
                if (hud) {
                    SetLayeredWindowAttributes(hud, 0, static_cast<BYTE>(opacity), LWA_ALPHA);
                }
            }
            if (!hud) {
                TakeControllerInput(false, false, now);
                Snapshot();
                Sleep(250);
                continue;
            }
        }
        const bool keyboardToggle = wantHotkeys && togglePressed;
        SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(gameWindow));
        const bool moveRequested = wantHotkeys && movePressed;
        if (now - lastStateCheck >= 100) {
            lastStateCheck = now;
            hudState = ReadHudState(hideDuringEvents);
        }
        const bool inGameplay = hudState == HudState::Gameplay;
        const bool inForegroundField = foreground && inGameplay && !IsIconic(gameWindow);
        const bool keyboardMoveRequested = inForegroundField && moveRequested;
        const auto controllerInput = TakeControllerInput(inForegroundField, keyboardMoveRequested || keyboardToggle, now);
        if (artHintsLoaded) {
            const auto banks = quickArts && inForegroundField ? ArtHintBank(now) : 0;
            UpdateArtHints(artHints, gameWindow, instance, banks ? PadRight : 0,
                artHintSettings, artGlyphs);
            UpdateArtHints(directionHints, gameWindow, instance, banks ? PadLeft : 0,
                directionHintSettings, directionGlyphs);
        }
        if (keyboardToggle || controllerInput.toggleVisibility) enabled = !enabled;
        if (!inForegroundField || !enabled) keyboardMove = false;
        if (keyboardMoveRequested) {
            keyboardMove = !unlocked;
            enabled = true;
        }
        if (controllerInput.moving) enabled = true;
        const bool show = showPanel && enabled && inForegroundField;
        const bool nextUnlocked = show && (keyboardMove || controllerInput.moving);
        const bool moveModeChanged = unlocked != nextUnlocked;
        unlocked = nextUnlocked;
        const bool useArrows = unlocked;
        if (useArrows != arrowsActive) {
            arrowsActive = useArrows;
            for (int i = 0; i < 4; ++i) {
                if (arrowsActive) RegisterHotKey(nullptr, FirstArrowHotkey + i, 0, VK_LEFT + i);
                else UnregisterHotKey(nullptr, FirstArrowHotkey + i);
            }
            for (unsigned i = 0; i < std::size(SizeKeys); ++i) {
                if (arrowsActive) RegisterHotKey(nullptr, FirstSizeHotkey + i, i == 4 ? MOD_SHIFT : 0, SizeKeys[i]);
                else UnregisterHotKey(nullptr, FirstSizeHotkey + i);
            }
        }
        if (!useArrows) { nudge = {}; zoom = 0; }
        nudge.x += controllerInput.nudge.x;
        nudge.y += controllerInput.nudge.y;
        zoom += controllerInput.zoom;
        const auto paintInterval = barAnimation.moving ? 32ULL : 100ULL;
        if (now - lastPaint >= paintInterval) displayedMeter = Snapshot();
        RECT client{};
        GetClientRect(gameWindow, &client);
        const auto viewport = xeno_overlay::Viewport(client, layoutKeepAspect);
        const int logicalHeight = LayoutHeight(displayedMeter.actorCount, compact, unlocked,
            displayedMeter.cooldowns, displayedMeter.showDamage);
        if (show) MigrateLayout(client, viewport, logicalHeight);
        if (show && unlocked && zoom) {
            overlayLayout.zoom = std::clamp(overlayLayout.zoom + zoom, 60, 160);
            layoutDirty = true;
        }
        auto geometry = xeno_overlay::Calculate(viewport, LayoutWidth, logicalHeight, overlayLayout);
        if (show && (nudge.x || nudge.y) && geometry.scale > 0) {
            xeno_overlay::Place(overlayLayout, geometry,
                {geometry.position.x + LONG(std::lround(nudge.x * geometry.scale / 1.2)),
                 geometry.position.y + LONG(std::lround(nudge.y * geometry.scale / 1.2))});
            geometry = xeno_overlay::Calculate(viewport, LayoutWidth, logicalHeight, overlayLayout);
            layoutDirty = true;
        }
        const bool geometryChanged = geometry.width != overlayGeometry.width || geometry.height != overlayGeometry.height ||
            geometry.position.x != overlayGeometry.position.x || geometry.position.y != overlayGeometry.position.y;
        overlayGeometry = geometry;
        if (layoutDirty && now - lastLayoutSave >= 250) {
            lastLayoutSave = now;
            layoutDirty = !SaveLayout();
        }
        if (show && geometry.width && geometry.height && (now - lastPaint >= paintInterval || moveModeChanged || geometryChanged ||
                     !IsWindowVisible(hud))) {
            lastPaint = now;
            POINT corner{};
            ClientToScreen(gameWindow, &corner);
            SetWindowPos(hud, HWND_TOP, corner.x + geometry.position.x, corner.y + geometry.position.y, geometry.width, geometry.height,
                SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
            InvalidateRect(hud, nullptr, FALSE);
        } else if (!show && IsWindowVisible(hud)) {
            ShowWindow(hud, SW_HIDE);
        }
        if (now - lastPaint >= paintInterval) lastPaint = now;
        Sleep(16);
    }
}
}

void MonadoDpsCompanionCooldowns(Ctx* context) {
    if (!(features.load(std::memory_order_relaxed) & CooldownFeature)) return;
    // The playable update at 4D9640 holds its owner in x20. Sample after
    // 4D9120 returns even when it skips the native recast step in the field.
    const auto owner = context->x[20];
    const auto battle = owner + 0x60;
    if (Guest<uint64_t>(owner) != 0x7100BAF8E0ULL ||
        Guest<uint64_t>(battle) != 0x7100BAF240ULL) return;
    const auto row = Guest<uint32_t>(battle + 8);
    if (!row || row > UINT16_MAX || !CharacterName(static_cast<uint16_t>(row))) return;
    const auto manager = Guest<uint64_t>(Guest<uint64_t>(Guest<uint64_t>(owner + 8) + 8) + 0x38);
    const auto world = WorldFromManager(manager);
    if (!world) return;
    const auto formation = ActiveFormation(world);
    const auto member = std::find(formation.begin() + 1, formation.end(), row);
    if (member == formation.end() || row == formation[0]) return;
    const auto slot = static_cast<size_t>(member - formation.begin() - 1);
    const auto now = GetTickCount64();
    {
        AcquireSRWLockShared(&lock);
        const auto& last = latestCooldowns[slot];
        const bool recent = last.character == row && last.world == world && now - last.sampledAt < 80;
        ReleaseSRWLockShared(&lock);
        if (recent) return;
    }
    // The Arts HUD reads 1 - remaining / total from the selected bank.
    // The native update subtracts the simulation delta from remaining.
    const auto bank = Guest<int32_t>(battle + 0x0c);
    if (bank < 0 || bank > 1) return;
    const auto arts = Guest<std::array<EquippedArt, 9>>(battle + 0x190 + bank * 0x480);
    const auto character = static_cast<uint16_t>(row);
    CompanionCooldowns sample{world, now, character, SummarizeComboArts(arts, ComboSetupActive(world, character))};
    if (std::none_of(arts.begin(), arts.end(), [](const auto& art) { return art.equipped && art.id; })) return;
    AcquireSRWLockExclusive(&lock);
    auto& latest = latestCooldowns[slot];
    const bool publish = (features.load(std::memory_order_relaxed) & CooldownFeature) && now >= latest.sampledAt;
    if (publish) latest = sample;
    ReleaseSRWLockExclusive(&lock);
}

void MonadoDpsQte(Ctx* context, bool active) {
    const auto owner = context->x[0];
    if (active) nativeQteOwner.store(owner, std::memory_order_relaxed);
    else {
        auto expected = owner;
        nativeQteOwner.compare_exchange_strong(expected, 0, std::memory_order_relaxed);
    }
}

void MonadoDpsActionPrompt(Ctx* context, bool active) {
    const auto owner = context->x[0];
    if (active) nativeActionPrompt.store(owner, std::memory_order_relaxed);
    else {
        auto expected = owner;
        nativeActionPrompt.compare_exchange_strong(expected, 0, std::memory_order_relaxed);
    }
}

void MonadoDpsQteView(Ctx* context) {
    // The unique timing-circle view is embedded at model + 0x48. Observe its
    // real visibility setter too: successful and missed circles can finish
    // through the update state without calling the explicit hide routine.
    // This publishes the owner lifetime; input ownership is checked separately.
    Ctx model = *context;
    model.x[0] -= 0x48;
    MonadoDpsQte(&model, context->x[1] != 0);
}

void MonadoDpsQuestPrompt(Ctx* context, bool active) {
    const auto view = context->x[0];
    if (active) nativeQuestPrompt.store(view, std::memory_order_relaxed);
    else {
        auto expected = view;
        nativeQuestPrompt.compare_exchange_strong(expected, 0, std::memory_order_relaxed);
    }
}

void MonadoDpsDirectModifier(Ctx* context) {
    const auto palette = context->x[0];
    if (!quickArtsRequested || !(features.load(std::memory_order_relaxed) & QuickArtsFeature) ||
        !controllerAllowed.load(std::memory_order_relaxed) || !ArtCombatActive() ||
        NativeTimingCircle() || NativeQuestPrompt() || ReadHudState(true) != HudState::Gameplay ||
        !DirectCapturePalette(palette)) return;
    AcquireSRWLockExclusive(&controllerLock);
    artCapturePalette = palette;
    artCaptureVtable = Guest<uint64_t>(palette);
    const auto now = GetTickCount64();
    for (auto& input : artInputs) {
        if (now - input.sampledAt >= 750) continue;
        const bool both = (input.previous & ArtTriggers) == ArtTriggers;
        if (!both && !input.centerBypass) continue;
        context->x[1] = 0; // Both native party-bank and camera-lock setters.
        if (!input.centerBypass && both) {
            input.centerBypass = true;
            input.request = 9;
            input.requestPalette = palette;
            input.requestedAt = now;
        }
    }
    ReleaseSRWLockExclusive(&controllerLock);
}

void MonadoDpsController(Ctx* context) {
    const auto state = context->x[31];
    // GetNpadState has returned into the caller's stack buffer. All five styles
    // share the sampling number, buttons and connection attributes at these offsets.
    const auto id = Guest<uint32_t>(context->x[29] - 4);
    if (id > 7 && id != 0x20) return;
    if (!(Guest<uint32_t>(state + 0x20) & 1)) return;
    const auto buttons = Guest<uint64_t>(state + 8);
    // Check live ownership on the game thread. The overlay's cached field
    // state can still be true on the first input sample of a modal window.
    const bool fullHandoff = NativeTimingCircle() || NativeQuestPrompt() ||
        ReadHudState(true) != HudState::Gameplay;
    const bool allyB = !fullHandoff && NativeAllyInteraction();
    auto filtered = buttons;
    AcquireSRWLockExclusive(&controllerLock);
    const auto active = features.load(std::memory_order_relaxed);
    const bool inField = controllerAllowed.load(std::memory_order_relaxed);
    auto& quickShortcut = quickArtShortcuts[id == 0x20 ? 8 : id];
    filtered = quickShortcut.Update(buttons, Guest<uint64_t>(state), inField && !fullHandoff && !allyB &&
        !(GetAsyncKeyState(VK_F1) & 0x8000) &&
        !controller.moving && !controller.chord && quickArtsMasterEnabled.load(std::memory_order_relaxed) &&
        quickPadShortcutAvailable.load(std::memory_order_relaxed));
    if (quickShortcut.fired) quickToggleRequests.fetch_add(1, std::memory_order_relaxed);
    if (fullHandoff || allyB) { controller = {}; controllerId = NoController; }
    if (!fullHandoff && !allyB && inField && (active & PanelFeatures)) {
        if (controllerId == NoController && (buttons & PadSticks) == PadSticks) controllerId = id;
        if (controllerId == id) {
            lastControllerSample = GetTickCount64();
            filtered = controller.Update(filtered, lastControllerSample);
            if (!controller.moving && !controller.chord && !controller.consumed) controllerId = NoController;
        }
    }
    auto& input = artInputs[id == 0x20 ? 8 : id];
    const auto now = GetTickCount64();
    const bool centerChord = quickArtsRequested && ((buttons & ArtTriggers) == ArtTriggers || input.centerBypass);
    const bool allowed = (active & QuickArtsFeature) && inField && !controller.moving && !controller.chord;
    const auto routing = allowed ? LiveDirectPalette() : 0;
    const auto palette = centerChord || (routing && OrdinaryArtPalette(routing)) ? routing : 0;
    filtered = input.Update(filtered, Guest<uint64_t>(state), palette,
        now, fullHandoff, allyB);
    ReleaseSRWLockExclusive(&controllerLock);
    if (filtered != buttons)
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(state + 8), &filtered, sizeof(filtered), nullptr);
}

bool DiamondArtsEnabled() {
    return (features.load(std::memory_order_relaxed) & QuickArtsFeature) != 0;
}

struct ArtLayoutState {
    uint64_t owner = 0;
    uint64_t clips[9][4]{};
    bool ready = false, applied = false;
} artLayout;

void ApplyArtLayout(Ctx* context, void (*translate)(Ctx*)) {
    const bool diamond = DiamondArtsEnabled();
    if (!artLayout.ready || diamond == artLayout.applied) return;
    std::array<uint32_t, 9> order{};
    uint16_t seen = 0;
    for (size_t slot = 0; slot < order.size(); ++slot) {
        const auto index = order[slot] = Guest<uint32_t>(NativeArtOrder + slot * sizeof(uint32_t));
        if (index >= order.size() || (seen & (1U << index)) || (slot == 4) != (index == 0)) return;
        seen |= 1U << index;
        if (index)
            for (const auto clip : artLayout.clips[index])
                if (!Guest<uint64_t>(clip + 0x118)) return;
    }
    constexpr float designScale = 1920.0f / 1280.0f;
    Ctx move = *context;
    for (size_t slot = 0; slot < order.size(); ++slot) {
        if (slot == 4) continue;
        const auto from = ArtSlotPosition(static_cast<int>(slot), false);
        const auto to = ArtSlotPosition(static_cast<int>(slot), diamond);
        for (const auto clip : artLayout.clips[order[slot]]) {
            move.x[0] = clip;
            // 79F600 sets the additional translation; zero restores native position.
            move.v[0].f[0] = static_cast<float>(to.x - from.x) * designScale;
            move.v[1].f[0] = static_cast<float>(to.y - from.y) * designScale;
            translate(&move);
        }
    }
    artLayout.applied = diamond;
    diamondArtsApplied.store(diamond, std::memory_order_relaxed);
}

void MonadoDpsArtRefresh(Ctx* context, void (*translate)(Ctx*)) {
    const auto view = Guest<uint64_t>(Guest<uint64_t>(context->x[0] + 0x28) + 8);
    // The live view's Command_mc object must still own the captured clips.
    if (!artLayout.owner || Guest<uint64_t>(view + 0xfe8) != artLayout.owner) return;
    ApplyArtLayout(context, translate);
}

void MonadoDpsArtBackdrop(Ctx* context) {
    if (!DiamondArtsEnabled()) return;

    // Command_mc evaluates 43 tracks. Its eight empty-slot anchors are every
    // fourth entry, with three child shapes that inherit each anchor.
    const auto index = context->x[23];
    if (index >= 32 || index % 4 || rd32(context->x[20]) != 43) return;
    const auto track = index / 4;
    const auto record = context->x[24];
    if (rd32(record) != 0x201 || rd16(record + 4) != 0xffff || rd16(record + 6) != 70 + track)
        return;

    const auto firstTrack = rd64(context->x[20] + 0x18) + 70 * 0x40;
    const auto firstPosition = rd32(firstTrack + 8);
    // The Switch 2 enhancement pack supplies its own mnu026_cont01.wilay.
    // Both movies use the same track IDs, with different data offsets and
    // different normalization of the authored slot centers.
    constexpr uint32_t baseGamePositions = 0xa700;
    constexpr uint32_t switch2Positions = 0xa7d4;
    if (firstPosition != baseGamePositions && firstPosition != switch2Positions) return;
    const auto timeline = firstTrack + track * 0x40;
    const auto positionOffset = firstPosition + track * 0x40;
    if (rd32(timeline + 8) != positionOffset || rd32(timeline + 12) != positionOffset + 32)
        return;

    constexpr std::array visualOrder{8, 7, 6, 5, 3, 2, 1, 0};
    const float normalization = firstPosition == switch2Positions ? 1920.0f : 1280.0f;
    const auto from = ArtSlotPosition(visualOrder[track], false);
    const auto to = ArtSlotPosition(visualOrder[track], true);
    // Move the evaluated translation before the engine composes the child
    // matrices. Each animation update supplies a fresh position.
    const auto translation = context->x[22] + 0x34;
    auto position = rdv(translation, 8);
    position.f[0] += static_cast<float>(to.x - from.x) / normalization;
    position.f[1] += static_cast<float>(to.y - from.y) / normalization;
    wrv(translation, &position, 8);
}

void MonadoDpsArtLayout(Ctx* context, uint64_t (&clips)[9][4], void (*translate)(Ctx*)) {
    // Capture native clips even with Quick Arts off so its live toggle can
    // reposition an existing palette without reconstructing the UI.
    constexpr uint64_t slotStride = 0x120;
    const auto offset = context->x[21];
    if (offset % slotStride || offset / slotStride >= 9) return;
    const auto nativeSlot = offset / slotStride;
    if (!nativeSlot) {
        artLayout = {};
        artLayout.owner = context->x[23];
        diamondArtsApplied.store(false, std::memory_order_relaxed);
        return;
    }
    std::copy_n(context->x + 1, 4, clips[nativeSlot]);
    if (nativeSlot != 8) return;
    for (size_t slot = 0; slot < 9; ++slot)
        std::copy_n(clips[slot], 4, artLayout.clips[slot]);
    artLayout.ready = true;
    ApplyArtLayout(context, translate);
}

int MonadoDpsArtShortcut(Ctx* context) {
    if (!(features.load(std::memory_order_relaxed) & QuickArtsFeature)) return -1;
    const auto palette = context->x[0];
    const auto now = GetTickCount64();
    const bool field = controllerAllowed.load(std::memory_order_relaxed) &&
        ArtCombatActive() && !NativeTimingCircle() && !NativeQuestPrompt() &&
        ReadHudState(true) == HudState::Gameplay;
    const bool allowed = field && OrdinaryArtPalette(palette);
    const bool centerAllowed = field && OrdinaryArtPalette(palette, true);
    int slot = -1;
    AcquireSRWLockExclusive(&controllerLock);
    artCapturePalette = field && DirectCapturePalette(palette) ? palette : 0;
    artCaptureVtable = artCapturePalette ? Guest<uint64_t>(palette) : 0;
    for (auto& input : artInputs) {
        // Camera release can trail the SDK poll by a frame. Keep a fresh focus
        // request through that modifier lock, but never through modal handoff.
        if (quickArtsRequested && input.request == 9 && field && DirectCapturePalette(palette) &&
            !Guest<uint32_t>(palette + 0x5c) && (Guest<uint32_t>(palette + 0x54) & 4) &&
            input.requestPalette == palette && now - input.requestedAt < 750) continue;
        if (slot < 0 && (quickArtsRequested && input.request == 9 ? centerAllowed : allowed) && input.requestPalette == palette && now - input.requestedAt <
            (quickArtsRequested && input.request == 9 ? 750 : ArtSampleTimeout) &&
            !(NativeAllyInteraction() && input.request == 7))
            slot = input.request;
        input.request = -1;
    }
    ReleaseSRWLockExclusive(&controllerLock);
    if (slot < 0 || Guest<uint32_t>(palette + 0x50) || ReadHudState(true) != HudState::Gameplay) return -1;

    if (quickArtsRequested && slot == 9) return 9; // Native hook focuses center without confirming.

    // The regular palette stores IDs in native order, which alternates sides.
    // High IDs represent system commands, and zero represents an empty slot.
    const auto index = Guest<uint32_t>(NativeArtOrder + slot * 4);
    if (index < 1 || index > 8) return -1;
    const auto id = Guest<uint16_t>(palette + 0xc8 + index * 0x10);
    return id && id < 0x8000 ? slot : -1;
}

void MonadoDpsStart() {
    standalone = Environment(L"MONADO_DPS_STANDALONE") == L"1";
    profileMods = Environment(L"NXRT_FS_MODS");
    if (!standalone && !xc1dePort) {
        const auto installed = InstalledPackage();
        if (installed.empty()) return;
        const auto disabled = L"," + Environment(L"NXRT_MODS_DISABLED") + L",";
        if (disabled.find(L"," + std::wstring(installed) + L",") != std::wstring::npos) return;
    }
    const auto length = GetFullPathNameW(MeterSettings, MAX_PATH, settingsFile, nullptr);
    if (!length || length >= MAX_PATH) settingsFile[0] = 0;
    if (settingsFile[0]) {
        quickArtsRequested = GetPrivateProfileIntW(L"Controls", L"QuickArts", 1, settingsFile) == 1;
        dotDiagnostics=GetPrivateProfileIntW(L"Diagnostics",L"DoTVerification",0,settingsFile)==1;
    }
    dotTracker.Diagnostics(dotDiagnostics);
    quickArtsMasterEnabled = (ProfileMasterFeatures() & QuickArtsFeature) != 0;
    const auto active = ProfileFeatures();
    SetFeatures(active);
    if (const auto thread = CreateThread(nullptr, 0, HudThread, nullptr, 0, nullptr)) CloseHandle(thread);
}

void MonadoDpsObserveWorld(uint64_t world) {
    // Retain field visibility while every feature is off so live shortcuts can resume.
    if (world >= 0x2000000000ULL && world < 0x8000000000ULL){
        if(dotWorld.load(std::memory_order_relaxed)!=world){
            AcquireSRWLockExclusive(&lock);
            if(dotWorld.exchange(world,std::memory_order_relaxed)!=world){dotEpoch.fetch_add(1,std::memory_order_release);dotTracker.Clear(GetTickCount64(),true);}
            ReleaseSRWLockExclusive(&lock);
        }
        observedWorld.store(world, std::memory_order_relaxed);
    }
}

void MonadoDpsTrialShop(bool opening) {
    // Track the native TrialShop object's lifetime even if the overlay is off.
    if (opening) trialShops.fetch_add(1, std::memory_order_relaxed);
    else trialShops.fetch_sub(1, std::memory_order_relaxed);
}

void MonadoDpsReadingEnemyName(bool reading) {
    readingEnemyName = reading;
}

void MonadoDpsEnemyName(Ctx* context) {
    if (!readingEnemyName || !(features.load(std::memory_order_relaxed) & DamageFeature)) return;
    // The native target HUD has just resolved its localized BDAT text.
    const auto world = observedWorld.load(std::memory_order_relaxed);
    if (!world) return;
    const auto bytes = Guest<std::array<char, 192>>(context->x[0]);
    const auto end = std::find(bytes.begin(), bytes.end(), '\0');
    if (end == bytes.begin() || end == bytes.end() ||
        std::any_of(bytes.begin(), end, [](unsigned char c) { return c < 32; })) return;
    std::array<wchar_t, 96> name{};
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
            static_cast<int>(end - bytes.begin()), name.data(), static_cast<int>(name.size() - 1))) return;
    AcquireSRWLockExclusive(&lock);
    selectedEnemyName = name;
    selectedEnemyWorld = world;
    if (meter.active) meter.enemyName = name;
    ReleaseSRWLockExclusive(&lock);
}

void MonadoDpsEncounter(Ctx* context, bool entering) {
    if (!(features.load(std::memory_order_relaxed) & DamageFeature)) return;
    const Participant participant{
        Guest<uint32_t>(context->x[1] + 8),
        Guest<uint32_t>(context->x[2] + 8),
    };
    if (!participant.recipient || !participant.entity) return;

    AcquireSRWLockExclusive(&lock);
    if (!(features.load(std::memory_order_relaxed) & DamageFeature)) {
        ReleaseSRWLockExclusive(&lock);
        return;
    }
    const auto now = GetTickCount64();
    const auto end = meter.participants.begin() + meter.participantCount;
    const auto match = std::find(meter.participants.begin(), end, participant);
    if (entering && match == end && meter.participantCount < MaxParticipants) {
        if (meter.participantCount == 0) {
            // A late-start notification can follow the initial damaging hit in the same update.
            if (!meter.active || now - meter.lastHit >= QuietMs) Start(now);
        }
        meter.participants[meter.participantCount++] = participant;
    } else if (!entering && match != end) {
        *match = meter.participants[--meter.participantCount];
        if (meter.participantCount == 0) {++nativeEndMarker;nativeEndTime=now;Finish(now);}
    }
    ReleaseSRWLockExclusive(&lock);
}

void MonadoDpsBattleResult() {
    if (!(features.load(std::memory_order_relaxed) & DamageFeature)) return;
    AcquireSRWLockExclusive(&lock);
    meter.participantCount = 0;
    ++nativeEndMarker;nativeEndTime=GetTickCount64();Finish(nativeEndTime);
    ReleaseSRWLockExclusive(&lock);
}

void MonadoDpsDamage(Ctx* context, bool direct) {
    if (!(features.load(std::memory_order_relaxed) & DamageFeature)) return;
    const uint64_t frame = context->x[29];
    if (frame - context->x[31] != (direct ? 0x130 : 0x3bb0)) return;
    const auto payload = context->x[31] + (direct ? 0x10 : 0x50);
    // XC1DE observes the finalized payload after the static damage cheat, if present.
    const int damage = xc1dePort ? Guest<int32_t>(payload + 0x20) : context->v[0].s32[0];
    if (damage <= 0 || (direct && (context->x[20] & 1))) return;

    const auto source = frame - (direct ? 0x10 : 0x80);
    const auto target = frame - (direct ? 0x20 : 0x70);
    if (Guest<uint32_t>(source + 8) != 2 || Guest<uint32_t>(target + 8) != 4) return;
    const uint64_t actor = Guest<uint64_t>(source);
    if (!actor || !Guest<uint64_t>(target)) return;

    // The native HUD reads the critical bit from word 0x2c of the damage payload.
    const auto flags = xc1dePort ? Guest<uint32_t>(payload + 0x2c)
        : context->x[8] | (direct ? 0 : Guest<uint32_t>(context->x[31] + 0x34));
    const bool critical = (flags & CriticalHitFlag) != 0;

    AcquireSRWLockExclusive(&lock);
    if (!(features.load(std::memory_order_relaxed) & DamageFeature)) {
        ReleaseSRWLockExclusive(&lock);
        return;
    }
    const auto now = GetTickCount64();
    if (!meter.active || (!meter.participantCount && now - meter.lastHit >= QuietMs)) {
        Start(now);
    }
    lastDamageWorld.store(WorldFromManager(Guest<uint64_t>(context->x[19] + 8)), std::memory_order_relaxed);
    meter.lastHit = now;
    const auto end = meter.actors.begin() + meter.actorCount;
    auto found = std::find_if(meter.actors.begin(), end, [actor](const Actor& a) { return a.identity == actor; });
    const auto character = found != end && found->character ? found->character : CharacterRow(context, direct);
    if (character && (found == end || !found->character)) {
        auto known = std::find_if(meter.actors.begin(), end, [character](const Actor& a) { return a.character == character; });
        if (known != end) {
            // The recreated actor may have dealt damage before its character resolved.
            if (found != end) {
                known->damage += found->damage;
                known->highestHit = (std::max)(known->highestHit, found->highestHit);
                known->hits += found->hits;
                known->criticalHits += found->criticalHits;
                const auto last = meter.actors.begin() + --meter.actorCount;
                if (found != last) {
                    *found = *last;
                    if (known == last) known = found;
                }
            }
            found = known;
        }
    }
    if (found == end && meter.actorCount < MaxActors) {
        ++meter.actorCount;
        *found = {.identity = actor};
    }
    if (found != meter.actors.begin() + meter.actorCount) {
        found->identity = actor;
        found->character = character;
        found->damage += damage;
        found->highestHit = (std::max)(found->highestHit, static_cast<uint32_t>(damage));
        ++found->hits;
        found->criticalHits += critical;
    }
    ReleaseSRWLockExclusive(&lock);
}
#include "xeno_dot_runtime.h"
