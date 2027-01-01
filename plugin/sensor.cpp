// SPDX-License-Identifier: GPL-3.0-or-later
// Shared, read-only HID input for DualSense and DualSense Edge.
// No output reports, controller substitution, virtual input, or game-input hooks.
// Protocol layout: Sony full reports; see linux drivers/hid/hid-playstation.c
// and SDL src/joystick/hidapi/SDL_hidapi_ps5.c.
#include "sensor.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>
extern "C" {
#include <hidsdi.h>
}
#include <algorithm>
#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

extern "C" void ncg_attach(unsigned long long id, const unsigned char* calibration, size_t n);
extern "C" void ncg_report(unsigned long long id, const unsigned char* data, size_t n, bool bluetooth);
extern "C" void ncg_detach(unsigned long long id);
extern "C" bool ncg_enabled();

namespace {
// Diagnostic state only; not used to decide motion or modify controller input.
std::atomic<unsigned char> health{0}; // idle, searching, USB full, Bluetooth full, no full reports
constexpr USHORT kSony = 0x054c;
constexpr USHORT kDualSense = 0x0ce6;
constexpr USHORT kEdge = 0x0df2;
constexpr DWORD kPollMs = 25;
constexpr DWORD kRetryMs = 500;
constexpr DWORD kQuietMs = 1000;

struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    Handle() = default;
    explicit Handle(HANDLE h) : value(h) {}
    ~Handle() { if (*this) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
};
struct Devices {
    HDEVINFO value;
    ~Devices() { if (value != INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(value); }
};
struct PadPath {
    std::wstring path;
    bool bt;
};
bool sony_path(const std::wstring& path) {
    std::wstring p = path;
    std::transform(p.begin(), p.end(), p.begin(), [](wchar_t c){return wchar_t(std::towlower(c));});
    return p.find(L"vid_054c") != std::wstring::npos || p.find(L"vid&0002054c") != std::wstring::npos;
}
std::vector<PadPath> enumerate() {
    GUID guid{};
    HidD_GetHidGuid(&guid);
    Devices list{SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)};
    std::vector<PadPath> result;
    if (list.value == INVALID_HANDLE_VALUE) return result;
    for (DWORD index = 0; ; ++index) {
        SP_DEVICE_INTERFACE_DATA info{};
        info.cbSize = sizeof(info);
        if (!SetupDiEnumDeviceInterfaces(list.value, nullptr, &guid, index, &info)) {
            if (GetLastError() == ERROR_NO_MORE_ITEMS) break;
            // Stop rather than spin if the enumerator fails for another reason.
            break;
        }
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(list.value, &info, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || size > 65536) continue;
        // The byte vector's allocation is suitably aligned for a Windows detail struct.
        std::vector<unsigned char> buffer(size);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW(list.value, &info, detail, size, nullptr, nullptr)) continue;
        const std::wstring path(detail->DevicePath);
        if (!sony_path(path)) continue;
        // Detect transport using the exact HID report size after opening, not the report ID:
        // Bluetooth compact reports use ID 0x01 as USB does, and may be padded by Windows.
        // Sort USB first whenever both transports are present.
        std::wstring lower(path);
        std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c){return wchar_t(std::towlower(c));});
        result.push_back({path, lower.find(L"vid&0002054c") != std::wstring::npos});
    }
    std::sort(result.begin(), result.end(), [](const PadPath& a, const PadPath& b) {
        return a.bt != b.bt ? !a.bt : a.path < b.path;
    });
    return result;
}
bool get_caps(HANDLE pad, HIDP_CAPS& caps) {
    HIDD_ATTRIBUTES attrs{};
    attrs.Size = sizeof(attrs);
    if (!HidD_GetAttributes(pad, &attrs) || attrs.VendorID != kSony ||
        (attrs.ProductID != kDualSense && attrs.ProductID != kEdge)) return false;
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (!HidD_GetPreparsedData(pad, &preparsed)) return false;
    const bool ok = HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(preparsed);
    // Gamepad collection only. Reject keyboards, audio and vendor-specific auxiliary collections.
    return ok && caps.UsagePage == 1 && caps.Usage == 5 &&
           (caps.InputReportByteLength == 64 || caps.InputReportByteLength == 78);
}
bool full_report(const unsigned char* data, size_t n, bool bt) {
    return data && ((!bt && n == 64 && data[0] == 0x01) ||
                    (bt && n == 78 && data[0] == 0x31));
}
bool stopped(HANDLE stop) { return WaitForSingleObject(stop, 0) != WAIT_TIMEOUT; }
struct Attached {
    unsigned long long id = 0;
    ~Attached() { if (id) { ncg_detach(id); health.store(1, std::memory_order_release); } }
};
unsigned long long next_id = 0; // only the worker touches it; start/stop is serialized
bool serve(const PadPath& candidate, HANDLE stop) {
    Handle pad(CreateFileW(candidate.path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED, nullptr));
    HIDP_CAPS caps{};
    if (!pad || !get_caps(pad.value, caps)) return false;
    const bool bt = caps.InputReportByteLength == 78;
    if (!ncg_enabled() || stopped(stop)) return false;
    // Request 0x05 once. This also enables full sensor reports on BT. Read only:
    // do not write pairing, vibration, trigger, speaker, or light settings.
    std::vector<unsigned char> feature;
    if (caps.FeatureReportByteLength >= 35 && caps.FeatureReportByteLength <= 4096) {
        feature.resize(caps.FeatureReportByteLength);
        feature[0] = 0x05;
        if (!HidD_GetFeature(pad.value, feature.data(), static_cast<ULONG>(feature.size())) ||
            feature[0] != 0x05) feature.clear();
    }
    if (!ncg_enabled() || stopped(stop)) return false;
    Handle ready(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!ready) return false;
    std::array<unsigned char, 78> report{};
    Attached connection;
    ULONGLONG last_full = GetTickCount64();
    for (;;) {
        if (!ncg_enabled() || stopped(stop)) break;
        ResetEvent(ready.value);
        OVERLAPPED ov{};
        ov.hEvent = ready.value;
        DWORD n = 0;
        if (!ReadFile(pad.value, report.data(), caps.InputReportByteLength, nullptr, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) break;
            HANDLE wait[] = {stop, ready.value};
            for (;;) {
                const DWORD result = WaitForMultipleObjects(2, wait, FALSE, kPollMs);
                if (result == WAIT_OBJECT_0 + 1) break;
                if (result != WAIT_TIMEOUT || !ncg_enabled() || GetTickCount64() - last_full >= kQuietMs) {
                    // Cancellation is not completion. Keep buffers and OVERLAPPED alive until it finishes.
                    CancelIoEx(pad.value, &ov);
                    GetOverlappedResult(pad.value, &ov, &n, TRUE);
                    return connection.id != 0;
                }
            }
        }
        if (!GetOverlappedResult(pad.value, &ov, &n, TRUE) || n == 0) break;
        if (!ncg_enabled() || stopped(stop)) break;
        if (full_report(report.data(), n, bt)) {
            last_full = GetTickCount64();
            if (!connection.id) {
                connection.id = ++next_id;
                ncg_attach(connection.id, feature.empty() ? report.data() : feature.data(), feature.size());
                health.store(bt ? 3 : 2, std::memory_order_release);
            }
            ncg_report(connection.id, report.data(), n, bt);
        } else if (GetTickCount64() - last_full >= kQuietMs) {
            if (!connection.id) health.store(4, std::memory_order_release);
            break;
        }
    }
    return connection.id != 0;
}

DWORD WINAPI worker(void* data) {
    const HANDLE stop = static_cast<HANDLE>(data);
    try {
        while (!stopped(stop)) {
            if (ncg_enabled()) {
                if (!health.load(std::memory_order_acquire)) health.store(1, std::memory_order_release);
                // One physical connection only. Do not consume reports from a second device
                // or change ownership while a valid connection is live.
                for (const auto& candidate : enumerate()) {
                    if (!ncg_enabled() || stopped(stop)) break;
                    if (serve(candidate, stop)) break;
                }
            }
            if (!ncg_enabled()) health.store(0, std::memory_order_release);
            if (WaitForSingleObject(stop, kRetryMs) != WAIT_TIMEOUT) break;
        }
    } catch (...) {
        // Fail inactive on allocation failure or unexpected exception, not inside the game.
    }
    health.store(0, std::memory_order_release);
    return 0;
}

SRWLOCK lifecycle = SRWLOCK_INIT;
HANDLE thread = nullptr;
HANDLE stop_event = nullptr;
}

unsigned char sensor_health() { return health.load(std::memory_order_acquire); }

bool sensor_present_hint() noexcept { try { return !enumerate().empty(); } catch (...) { return false; } }

void sensor_start() {
    AcquireSRWLockExclusive(&lifecycle);
    if (!thread) {
        stop_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (stop_event) {
            thread = CreateThread(nullptr, 0, worker, stop_event, 0, nullptr);
            if (!thread) { CloseHandle(stop_event); stop_event = nullptr; }
        }
    }
    ReleaseSRWLockExclusive(&lifecycle);
}

void sensor_stop() {
    // Call only outside the loader lock, with no Rust motion/state lock held.
    AcquireSRWLockExclusive(&lifecycle);
    if (thread) {
        SetEvent(stop_event);
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
        CloseHandle(stop_event);
        thread = nullptr;
        stop_event = nullptr;
    }
    ReleaseSRWLockExclusive(&lifecycle);
}

