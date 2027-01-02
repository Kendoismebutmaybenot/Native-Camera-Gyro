// SPDX-License-Identifier: GPL-3.0-only
// RED4ext SDK is MIT licensed; see accompanying license.
#include <RED4ext/RED4ext.hpp>
#include <RED4ext/Api/v1/Runtime.hpp>
#include <atomic>
#include <cstdint>
#include <vector>
#include <optional>
#include <Windows.h>
#include <winver.h>

void port_update(bool game_allowed, bool aiming, bool on_foot);
void port_close();
void port_inputs_stop();
void port_flick_install();
void port_flick_state(bool allowed,bool aiming,bool onFoot);
extern "C" void ncg_config(const char*, size_t);
extern "C" void ncg_calibrate();
extern "C" unsigned char ncg_status();
extern "C" unsigned char ncg_mode();
extern "C" bool ncg_touch_recenter(bool);
#ifndef NCG_BRIDGE_FIXTURE
extern "C" uint32_t ncg_input_capabilities();
#endif

namespace {
std::atomic<uint64_t> last_state{0};
std::atomic<bool> ready{false};
std::atomic<bool> closed{false};

RED4ext::v1::PluginHandle handle{};
const RED4ext::v1::Sdk* sdk{};

void submit(bool allowed, bool aiming, bool onFoot) {
    if(!allowed || !onFoot) ncg_touch_recenter(false);
    port_flick_state(allowed,aiming,onFoot);
    auto flags = allowed ? (1ull | (aiming ? 2ull : 0ull) | (onFoot ? 4ull : 0ull)) : 0ull;
    last_state.store((GetTickCount64() << 3) | flags, std::memory_order_release);
}
void SetGameState(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void*, const RED4ext::rtti::IType*) {
    bool allowed{}, aiming{}, onFoot{};
    RED4ext::GetParameter(f, &allowed);
    RED4ext::GetParameter(f, &aiming);
    RED4ext::GetParameter(f, &onFoot);
    f->code++;
    if (ready.load(std::memory_order_acquire)) submit(allowed, aiming, onFoot);
}
void Configure(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void*, const RED4ext::rtti::IType*) {
    RED4ext::CString value;
    RED4ext::GetParameter(f, &value);
    f->code++;
    if (ready.load(std::memory_order_acquire)) {
        submit(false, false, false);
        ncg_config(value.c_str(), value.Length());
    }
}
void Calibrate(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void*, const RED4ext::rtti::IType*) {
    f->code++;
    if (ready.load(std::memory_order_acquire)) {
        submit(false, false, false);
        ncg_calibrate();
    }
}
void Status(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void* out, const RED4ext::rtti::IType*) {
    f->code++;
    if (out) *static_cast<int32_t*>(out) = ready.load(std::memory_order_acquire) ? ncg_status() : -1;
}
void Mode(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void* out, const RED4ext::rtti::IType*) {
    f->code++;
    if (out) *static_cast<int32_t*>(out) = ready.load(std::memory_order_acquire) ? ncg_mode() : -1;
}

void InputCapabilities(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void* out, const RED4ext::rtti::IType*) {
    f->code++;
#ifdef NCG_BRIDGE_FIXTURE
    if (out) *static_cast<int32_t*>(out) = 0;
#else
    if (out) *static_cast<int32_t*>(out) = ready.load(std::memory_order_acquire)
        ? int32_t(ncg_input_capabilities() & 0x1ffu) : 0;
#endif
}
void HasModSettings(RED4ext::IScriptable*, RED4ext::CStackFrame* f, void* out, const RED4ext::rtti::IType*) {
    f->code++;
    auto* rtti = RED4ext::CRTTISystem::Get();
    if (out) *static_cast<bool*>(out) = rtti && rtti->GetClass("ModSettings") != nullptr;
}
void Register() {}
void PostRegister() {
    auto* rtti = RED4ext::CRTTISystem::Get();
    if (!rtti) return;
    RED4ext::CBaseFunction::Flags flags{.isNative = true, .isStatic = true};
    auto reg = [&](const char* name, auto callback, std::initializer_list<std::pair<const char*, const char*>> params, const char* ret = nullptr) {
        auto* fn = RED4ext::CGlobalFunction::Create(name, name, callback);
        if (!fn) return false;
        fn->flags = flags;
        for (auto [type, key] : params)
            if (!fn->AddParam(type, key)) return false;
        if (ret && !fn->SetReturnType(ret)) return false;
        rtti->RegisterFunction(fn);
        return true;
    };
    bool ok = reg("NCG_SetState", &SetGameState, {{"Bool","allowed"},{"Bool","aiming"},{"Bool","onFoot"}}) &&
        reg("NCG_Config", &Configure, {{"String","config"}}) &&
        reg("NCG_Calibrate", &Calibrate, {}) &&
        reg("NCG_Status", &Status, {}, "Int32") &&
        reg("NCG_Mode", &Mode, {}, "Int32") &&
        reg("NCG_HasModSettings", &HasModSettings, {}, "Bool") &&
        reg("NCG_InputCapabilities", &InputCapabilities, {}, "Int32");

    ready.store(ok, std::memory_order_release);
    if (!ok && sdk) sdk->logger->Error(handle, "NativeCameraGyro: RTTI registration failed; gyro remains disabled.");
}
bool Enter(RED4ext::CGameApplication*) { last_state.store(0, std::memory_order_release); return true; }
bool Tick(RED4ext::CGameApplication*) {
    uint64_t packet = last_state.load(std::memory_order_acquire);
    uint64_t age = GetTickCount64() - (packet >> 3);
    bool allow = ready.load(std::memory_order_acquire) && !closed.load() && age <= 100 && (packet & 1);
    // Only this registered Running-state callback touches the camera, not CET's draw or native functions.
    port_update(allow, allow && (packet & 2), allow && (packet & 4));
    // RED4ext StateSystem::Run erases callbacks that return true.
    // RunningState ignores the result for game shutdown, but the callback
    // must remain registered until the application's actual OnExit.
    return false;
}
void CloseOnce() {
    ready.store(false, std::memory_order_release);
    last_state.store(0, std::memory_order_release);
    if (!closed.exchange(true)) port_close();
}
bool Exit(RED4ext::CGameApplication*) {
    last_state.store(0, std::memory_order_release);
    port_update(false, false, false);
    port_inputs_stop();
    return true;
}
std::optional<RED4ext::v1::FileVer> SupportedRuntime() {
    // RED4ext loader also checks this. Only return matching released game revisions, not an independent wildcard.
    wchar_t path[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, path, MAX_PATH)) {
        DWORD unused{};
        DWORD len = GetFileVersionInfoSizeW(path, &unused);
        std::vector<unsigned char> buffer(len);
        if (len && GetFileVersionInfoW(path, 0, len, buffer.data())) {
            VS_FIXEDFILEINFO* info{};
            UINT size{};
            if (VerQueryValueW(buffer.data(), L"\\", reinterpret_cast<void**>(&info), &size) &&
                size >= sizeof(*info) && info->dwSignature == 0xfeef04bd) {
                RED4ext::v1::FileVer version{
                    HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                    HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS)};
                if (version == RED4EXT_V1_RUNTIME_VERSION_2_50 || version == RED4EXT_V1_RUNTIME_VERSION_2_51)
                    return version;
            }
        }
    }
    return std::nullopt;
}
}
#ifdef NCG_BRIDGE_FIXTURE
// Link the actual bridge in an isolated test process. The game/runtime backend
// is replaced with a recording stub; no game-address or RTTI calls are made.
extern "C" void ncg_test_enter() {
    ready.store(true);
    closed.store(false);
    Enter(nullptr);
}
extern "C" void ncg_test_state(bool allowed, bool aiming, bool onFoot) {
    submit(allowed, aiming, onFoot);
}
extern "C" bool ncg_test_tick() { return Tick(nullptr); }
extern "C" bool ncg_test_exit() { return Exit(nullptr); }
#endif

RED4EXT_C_EXPORT bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle plugin, RED4ext::v1::EMainReason reason, const RED4ext::v1::Sdk* api) {
    if (reason == RED4ext::v1::EMainReason::Load) {
        if (!SupportedRuntime()) return false;
        handle = plugin; sdk = api;
        auto* rtti = RED4ext::CRTTISystem::Get();
        if (!rtti || !api || !api->gameStates) return false;
        RED4ext::v1::GameState state{&Enter, &Tick, &Exit};
        if (!api->gameStates->Add(plugin, RED4ext::EGameStateType::Running, &state)) return false;
        rtti->AddRegisterCallback(&Register);
        rtti->AddPostRegisterCallback(&PostRegister);
        port_flick_install();
    } else if (reason == RED4ext::v1::EMainReason::Unload) CloseOnce();
    return true;
}
RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info) {
    info->name = L"Native Camera Gyro";
    info->author = L"Native Camera Gyro contributors";
    info->version = RED4EXT_V1_SEMVER(1,3,0);
    info->runtime = SupportedRuntime().value_or(RED4EXT_V1_RUNTIME_VERSION_2_50);
    info->sdk = RED4EXT_V1_SDK_VERSION_CURRENT;
}
RED4EXT_C_EXPORT uint32_t RED4EXT_CALL Supports() { return RED4EXT_API_VERSION_1; }
