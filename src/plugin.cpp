// Auto Loadout for Monster Hunter: World. A native plugin for Stracker's Loader.
//
// Hooks the game's main update (one call per frame, on the game thread) and, from there:
//   * notices the player arriving back in a village/hub after a quest and applies a loadout,
//   * applies a loadout on a keyboard or controller bind.
// Only the Steam Iceborne build this was researched on (see kExpected*) is supported: if the
// executable does not match, the plugin logs why and does nothing.
#include <windows.h>
#include <intrin.h>
#include <xinput.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../third_party/minhook/include/MinHook.h"
#include "loadout.h"

namespace {

// ---- game addresses (build 15.23, image base 0x140000000, found in docs/NOTES.md) --------------
constexpr uintptr_t kImageBase = 0x140000000;
constexpr uintptr_t kMainUpdate = 0x141AF2B60;     // void sMain::update(sMain*), once per frame
constexpr uintptr_t kGetSelectSave = 0x141B8DBB0;  // returns the current cUserData; used as a fingerprint
constexpr uintptr_t kPtrUserData = 0x145013950;    // sUserData*
constexpr uintptr_t kPtrArea = 0x1451C42B8;        // sMhArea*
constexpr uintptr_t kPtrChat = 0x14500CE70;        // sChat*
constexpr uintptr_t kDisplayMessage = 0x141A540D0; // void(sChat*, const char*, float delay, int, bool important)

constexpr size_t kUserDataSlotOffset = 0xA0, kUserDataArrayOffset = 0xA8; // inside sUserData
constexpr size_t kAreaStageOffset = 0xD328;                               // inside sMhArea

const uint8_t kExpectedMainUpdate[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9, 0xE8};
const uint8_t kExpectedGetSelectSave[] = {0x48, 0x63, 0x81, 0xA0, 0x00, 0x00, 0x00, 0x48, 0x69, 0xC0, 0x00,
                                          0xCC, 0x26, 0x00, 0x48, 0x03, 0x81, 0xA8, 0x00, 0x00, 0x00, 0xC3};

bool is_town(uint32_t stage) {
    switch (stage) {
        case 301: case 302: case 303: case 305: case 306: // Astera, Gathering Hub, Research Base, Seliana, Seliana hub
        case 501: case 502: case 503: case 504: case 505: case 506: // living quarters, rooms, training area
            return true;
        default:
            return false;
    }
}

bool is_quest_stage(uint32_t stage) {
    return (stage >= 100 && stage <= 109) || (stage >= 200 && stage <= 202) || stage == 403 || stage == 405 ||
           stage == 409 || (stage >= 411 && stage <= 417);
}

// ---- logging --------------------------------------------------------------------------------
HMODULE g_module;
std::string g_dir; // folder of this dll, with trailing backslash
FILE* g_log;

void logmsg(const char* fmt, ...) {
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_log, "[%02d:%02d:%02d] ", t.wHour, t.wMinute, t.wSecond);
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(g_log, fmt, ap);
    va_end(ap);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

// ---- configuration ---------------------------------------------------------------------------
constexpr int kMaxLoadoutBinds = 40;

struct KeyBind {
    int number = 0;
    int vk = 0;
    bool ctrl = false, shift = false, alt = false;
    int size() const { return 1 + ctrl + shift + alt; }
};
struct PadBind {
    int number = 0;
    uint32_t mask = 0; // XINPUT_GAMEPAD_* bits, plus kPadLT/kPadRT
    int size() const { return __popcnt(mask); }
};
constexpr uint32_t kPadLT = 0x10000, kPadRT = 0x20000;

struct Config {
    bool auto_apply = true;
    int auto_loadout = 1;
    float delay_seconds = 4.0f;
    bool messages = true;
    std::vector<KeyBind> keys;
    std::vector<PadBind> pads;
};

Config g_cfg;
std::string g_ini;
FILETIME g_ini_time{};

const char kDefaultIni[] =
    "; Auto Loadout for Monster Hunter: World\r\n"
    "; This file is re-read while the game runs, so edits apply within a couple of seconds.\r\n"
    "\r\n"
    "[General]\r\n"
    "; Apply an item loadout by itself when you arrive back in Astera, Seliana, the Gathering Hub or the\r\n"
    "; Research Base after a quest or expedition. 1 = on, 0 = off.\r\n"
    "Auto=1\r\n"
    "; Which item loadout that is: the number shown in the item box (1 = the first one).\r\n"
    "Loadout=1\r\n"
    "; Seconds to wait after arriving, so the area has finished loading.\r\n"
    "DelaySeconds=4\r\n"
    "; Show a chat message when a loadout is applied. 1 = on, 0 = off.\r\n"
    "Messages=1\r\n"
    "\r\n"
    "[Keyboard]\r\n"
    "; Apply loadout N on a key, in a village or hub only. Examples: F5   Ctrl+F5   Shift+Alt+K   Numpad1\r\n"
    "; (Seamless Co-op uses F1-F4, F7, F8, F10 and F11, so avoid those.) Leave blank for none.\r\n"
    "Loadout1=\r\n"
    "Loadout2=\r\n"
    "Loadout3=\r\n"
    "Loadout4=\r\n"
    "\r\n"
    "[Controller]\r\n"
    "; Same, on controller buttons (XInput pads): A B X Y LB RB LT RT Back Start LS RS Up Down Left Right\r\n"
    "; Join several with +, for example LB+Y. The longest combination wins when binds overlap.\r\n"
    "Loadout1=\r\n"
    "Loadout2=\r\n"
    "Loadout3=\r\n"
    "Loadout4=\r\n";

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> split_plus(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == '+') { out.push_back(cur); cur.clear(); }
        else if (c != ' ' && c != '\t') cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

int vk_from_name(const std::string& name) {
    std::string n = lower(name);
    if (n.size() == 1 && ((n[0] >= 'a' && n[0] <= 'z') || (n[0] >= '0' && n[0] <= '9'))) return std::toupper(n[0]);
    if (n[0] == 'f' && n.size() <= 3) {
        int f = std::atoi(n.c_str() + 1);
        if (f >= 1 && f <= 24) return VK_F1 + f - 1;
    }
    if (n.rfind("numpad", 0) == 0 && n.size() == 7 && n[6] >= '0' && n[6] <= '9') return VK_NUMPAD0 + (n[6] - '0');
    static const struct { const char* name; int vk; } kNames[] = {
        {"insert", VK_INSERT}, {"delete", VK_DELETE}, {"home", VK_HOME}, {"end", VK_END}, {"pageup", VK_PRIOR},
        {"pagedown", VK_NEXT}, {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT}, {"right", VK_RIGHT},
        {"tab", VK_TAB}, {"space", VK_SPACE}, {"backspace", VK_BACK}, {"enter", VK_RETURN}, {"capslock", VK_CAPITAL},
        {"[", VK_OEM_4}, {"]", VK_OEM_6}, {";", VK_OEM_1}, {"'", VK_OEM_7}, {",", VK_OEM_COMMA}, {".", VK_OEM_PERIOD},
        {"/", VK_OEM_2}, {"-", VK_OEM_MINUS}, {"=", VK_OEM_PLUS}, {"`", VK_OEM_3}, {"\\", VK_OEM_5},
    };
    for (auto& e : kNames) if (n == e.name) return e.vk;
    return 0;
}

bool parse_key(const std::string& text, KeyBind& out) {
    for (const std::string& tok : split_plus(text)) {
        std::string t = lower(tok);
        if (t == "ctrl" || t == "control") out.ctrl = true;
        else if (t == "shift") out.shift = true;
        else if (t == "alt") out.alt = true;
        else if (!out.vk) out.vk = vk_from_name(tok);
        else return false;
    }
    return out.vk != 0;
}

bool parse_pad(const std::string& text, uint32_t& mask) {
    static const struct { const char* name; uint32_t bit; } kButtons[] = {
        {"a", XINPUT_GAMEPAD_A}, {"b", XINPUT_GAMEPAD_B}, {"x", XINPUT_GAMEPAD_X}, {"y", XINPUT_GAMEPAD_Y},
        {"lb", XINPUT_GAMEPAD_LEFT_SHOULDER}, {"rb", XINPUT_GAMEPAD_RIGHT_SHOULDER}, {"lt", kPadLT}, {"rt", kPadRT},
        {"back", XINPUT_GAMEPAD_BACK}, {"start", XINPUT_GAMEPAD_START}, {"ls", XINPUT_GAMEPAD_LEFT_THUMB},
        {"rs", XINPUT_GAMEPAD_RIGHT_THUMB}, {"up", XINPUT_GAMEPAD_DPAD_UP}, {"down", XINPUT_GAMEPAD_DPAD_DOWN},
        {"left", XINPUT_GAMEPAD_DPAD_LEFT}, {"right", XINPUT_GAMEPAD_DPAD_RIGHT},
    };
    mask = 0;
    for (const std::string& tok : split_plus(text)) {
        bool found = false;
        for (auto& b : kButtons) if (lower(tok) == b.name) { mask |= b.bit; found = true; }
        if (!found) return false;
    }
    return mask != 0;
}

void load_config() {
    Config c;
    c.auto_apply = GetPrivateProfileIntA("General", "Auto", 1, g_ini.c_str()) != 0;
    c.auto_loadout = GetPrivateProfileIntA("General", "Loadout", 1, g_ini.c_str());
    if (c.auto_loadout < 1) c.auto_loadout = 1;
    c.delay_seconds = static_cast<float>(GetPrivateProfileIntA("General", "DelaySeconds", 4, g_ini.c_str()));
    c.messages = GetPrivateProfileIntA("General", "Messages", 1, g_ini.c_str()) != 0;
    for (int n = 1; n <= kMaxLoadoutBinds; ++n) {
        char key[32], buf[128];
        std::snprintf(key, sizeof key, "Loadout%d", n);
        GetPrivateProfileStringA("Keyboard", key, "", buf, sizeof buf, g_ini.c_str());
        if (buf[0]) {
            KeyBind kb; kb.number = n;
            if (parse_key(buf, kb)) c.keys.push_back(kb);
            else logmsg("config: cannot read keyboard bind Loadout%d = '%s'", n, buf);
        }
        GetPrivateProfileStringA("Controller", key, "", buf, sizeof buf, g_ini.c_str());
        if (buf[0]) {
            PadBind pb; pb.number = n;
            if (parse_pad(buf, pb.mask)) c.pads.push_back(pb);
            else logmsg("config: cannot read controller bind Loadout%d = '%s'", n, buf);
        }
    }
    g_cfg = c;
    logmsg("config: auto=%d loadout=%d delay=%.0fs messages=%d, %zu key bind(s), %zu controller bind(s)", c.auto_apply,
        c.auto_loadout, c.delay_seconds, c.messages, c.keys.size(), c.pads.size());
}

void reload_config_if_changed() {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(g_ini.c_str(), GetFileExInfoStandard, &fa)) return;
    if (CompareFileTime(&fa.ftLastWriteTime, &g_ini_time) != 0) {
        g_ini_time = fa.ftLastWriteTime;
        load_config();
    }
}

// ---- reading and writing the game -------------------------------------------------------------
struct GameView {
    uint8_t* userdata = nullptr;
    uint32_t stage = 0;
};

// Both of these touch game memory through raw pointers, so they are guarded: a bad pointer means
// "not ready" (title screen, loading), never a crash.
bool read_view(GameView& v) {
    __try {
        uint8_t* su = *reinterpret_cast<uint8_t**>(kPtrUserData);
        uint8_t* area = *reinterpret_cast<uint8_t**>(kPtrArea);
        if (!su || !area) return false;
        v.stage = *reinterpret_cast<uint32_t*>(area + kAreaStageOffset);
        int slot = *reinterpret_cast<int*>(su + kUserDataSlotOffset);
        uint8_t* base = *reinterpret_cast<uint8_t**>(su + kUserDataArrayOffset);
        if (!base || slot < 0 || slot > 2) return false;
        v.userdata = base + static_cast<size_t>(slot) * al::kUserDataSize;
        volatile uint8_t probe = v.userdata[0] + v.userdata[al::kUserDataSize - 1]; // readable end to end
        (void)probe;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void run_apply(uint8_t* userdata, int number, al::ApplyResult* out) { *out = al::apply_loadout(userdata, number); }

bool apply_guarded(uint8_t* userdata, int number, al::ApplyResult& out) {
    __try {
        run_apply(userdata, number, &out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void chat(const std::string& text, bool important) {
    __try {
        void* c = *reinterpret_cast<void**>(kPtrChat);
        if (!c) return;
        using Fn = void (*)(void*, const char*, float, int, unsigned char);
        reinterpret_cast<Fn>(kDisplayMessage)(c, text.c_str(), 0.0f, -1, important ? 1 : 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        logmsg("chat message failed");
    }
}

void do_apply(const GameView& v, int number, const char* why) {
    al::ApplyResult r;
    if (!apply_guarded(v.userdata, number, r)) {
        logmsg("%s: loadout %d: memory fault, nothing applied", why, number);
        return;
    }
    if (!r.ok) {
        logmsg("%s: loadout %d: %s", why, number, r.error.c_str());
        if (g_cfg.messages) chat("Auto Loadout: " + r.error, true);
        return;
    }
    std::string label = r.name.empty() ? "item loadout " + std::to_string(number) : "item loadout: " + r.name;
    logmsg("%s: applied %s%s", why, label.c_str(), r.short_of_stock ? " (short of stock)" : "");
    if (g_cfg.messages) chat("Applied " + label + (r.short_of_stock ? " (some items are out of stock)" : ""), r.short_of_stock);
}

// ---- input ------------------------------------------------------------------------------------
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
XInputGetStateFn g_xinput;

bool game_has_focus() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

uint32_t pad_buttons() {
    if (!g_xinput) return 0;
    for (DWORD i = 0; i < 4; ++i) {
        XINPUT_STATE st{};
        if (g_xinput(i, &st) != ERROR_SUCCESS) continue;
        uint32_t m = st.Gamepad.wButtons;
        if (st.Gamepad.bLeftTrigger > 128) m |= kPadLT;
        if (st.Gamepad.bRightTrigger > 128) m |= kPadRT;
        return m;
    }
    return 0;
}

// Returns the loadout number whose bind was just pressed (0 if none); the longest combo wins.
int poll_binds() {
    static std::vector<bool> kdown, pdown;
    if (!game_has_focus()) { kdown.assign(g_cfg.keys.size(), false); pdown.assign(g_cfg.pads.size(), false); return 0; }
    kdown.resize(g_cfg.keys.size(), false);
    pdown.resize(g_cfg.pads.size(), false);

    int chosen = 0, best = 0;
    for (size_t i = 0; i < g_cfg.keys.size(); ++i) {
        const KeyBind& b = g_cfg.keys[i];
        bool down = (GetAsyncKeyState(b.vk) & 0x8000) != 0;
        if (b.ctrl) down = down && (GetAsyncKeyState(VK_CONTROL) & 0x8000);
        if (b.shift) down = down && (GetAsyncKeyState(VK_SHIFT) & 0x8000);
        if (b.alt) down = down && (GetAsyncKeyState(VK_MENU) & 0x8000);
        if (down && !kdown[i] && b.size() > best) { chosen = b.number; best = b.size(); }
        kdown[i] = down;
    }
    uint32_t buttons = g_cfg.pads.empty() ? 0 : pad_buttons();
    for (size_t i = 0; i < g_cfg.pads.size(); ++i) {
        const PadBind& b = g_cfg.pads[i];
        bool down = (buttons & b.mask) == b.mask;
        if (down && !pdown[i] && b.size() > best) { chosen = b.number; best = b.size(); }
        pdown[i] = down;
    }
    return chosen;
}

// ---- the per-frame tick (game thread) ---------------------------------------------------------
bool g_seen_quest_stage = false;
ULONGLONG g_apply_at = 0;
bool g_logged_first_town = false;

void tick() {
    static ULONGLONG last = 0, last_cfg = 0;
    ULONGLONG now = GetTickCount64();
    if (now - last < 50) return;
    last = now;
    if (now - last_cfg > 2000) { last_cfg = now; reload_config_if_changed(); }

    GameView v;
    if (!read_view(v)) return;

    if (is_quest_stage(v.stage)) {
        g_seen_quest_stage = true;
        g_apply_at = 0;
        return;
    }
    if (!is_town(v.stage)) return; // loading, character creation, menus...

    if (!g_logged_first_town) {
        g_logged_first_town = true;
        int n = 0;
        for (int i = 1; i <= al::kItemSetCount; ++i) n += al::loadout_exists(v.userdata, i);
        logmsg("first town frame: stage %u, %d item loadout(s) in this save", v.stage, n);
    }

    if (g_seen_quest_stage) { // just came back from a quest or expedition
        g_seen_quest_stage = false;
        if (g_cfg.auto_apply) {
            g_apply_at = now + static_cast<ULONGLONG>(g_cfg.delay_seconds * 1000.0f);
            logmsg("back in town (stage %u): applying loadout %d in %.0fs", v.stage, g_cfg.auto_loadout, g_cfg.delay_seconds);
        }
    }
    if (g_apply_at && now >= g_apply_at) {
        g_apply_at = 0;
        do_apply(v, g_cfg.auto_loadout, "auto");
    }

    if (int n = poll_binds()) do_apply(v, n, "bind");
}

using UpdateFn = void(__fastcall*)(void*);
UpdateFn g_orig_update;

void __fastcall hook_update(void* self) {
    tick();
    g_orig_update(self);
}

// ---- start-up ---------------------------------------------------------------------------------
bool bytes_match(uintptr_t addr, const uint8_t* expected, size_t n) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(addr), expected, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

DWORD WINAPI init_thread(LPVOID) {
    logmsg("Auto Loadout for Monster Hunter: World " AL_VERSION);
    if (reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)) != kImageBase) {
        logmsg("the game is not loaded at the expected address; doing nothing");
        return 0;
    }
    // The executable is packed on disk and unpacks itself shortly after launch: wait for it.
    bool ok = false;
    for (int i = 0; i < 360 && !ok; ++i) {
        ok = bytes_match(kMainUpdate, kExpectedMainUpdate, sizeof kExpectedMainUpdate) &&
             bytes_match(kGetSelectSave, kExpectedGetSelectSave, sizeof kExpectedGetSelectSave);
        if (!ok) Sleep(500);
    }
    if (!ok) {
        logmsg("this is not the Steam build 15.23 executable this plugin was written for; doing nothing");
        return 0;
    }

    HMODULE xi = LoadLibraryA("xinput1_4.dll");
    if (!xi) xi = LoadLibraryA("xinput1_3.dll");
    if (xi) g_xinput = reinterpret_cast<XInputGetStateFn>(GetProcAddress(xi, "XInputGetState"));

    g_ini = g_dir + "AutoLoadoutMHWorld.ini";
    if (GetFileAttributesA(g_ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        FILE* f = std::fopen(g_ini.c_str(), "wb");
        if (f) { std::fwrite(kDefaultIni, 1, sizeof kDefaultIni - 1, f); std::fclose(f); logmsg("wrote default %s", g_ini.c_str()); }
    }
    reload_config_if_changed();

    if (MH_Initialize() != MH_OK ||
        MH_CreateHook(reinterpret_cast<LPVOID>(kMainUpdate), reinterpret_cast<LPVOID>(&hook_update),
                      reinterpret_cast<LPVOID*>(&g_orig_update)) != MH_OK ||
        MH_EnableHook(reinterpret_cast<LPVOID>(kMainUpdate)) != MH_OK) {
        logmsg("could not hook the game's update function; doing nothing");
        return 0;
    }
    logmsg("hooked the main update; ready");
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        char path[MAX_PATH];
        GetModuleFileNameA(module, path, MAX_PATH);
        g_dir = path;
        g_dir.resize(g_dir.find_last_of("\\/") + 1);
        g_log = std::fopen((g_dir + "AutoLoadoutMHWorld.log").c_str(), "w");
        CreateThread(nullptr, 0, init_thread, nullptr, 0, nullptr);
    }
    return TRUE;
}
