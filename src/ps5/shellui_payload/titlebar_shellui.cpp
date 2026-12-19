/*
 * TitleBar ShellUI renderer, adapted from X1NONs/PrefBar.
 * Copyright (C) 2026 porhe911
 * Modifications Copyright (C) 2026 khalifa007 (SimpleFPS)
 * Modifications Copyright (C) 2026 erickdavestech
 *
 * Derived renderer source: X1NONs/PrefBar, GPL-3.0-or-later.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "titlebar_shellui.hpp"
#include "titlebar/shellui_hook_protocol.hpp"
#include "titlebar/icon_copy.hpp"
#include "titlebar/overlay_wire.h"
#include "titlebar/touchpad_toggle.hpp"

extern "C" {
int scePadOpen(int user_id, int type, int index, const void* param);
int scePadClose(int handle);
int scePadGetHandle(int user_id, int type, int index);
int scePadReadState(int handle, void* data);
int sceUserServiceGetForegroundUser(int* user_id);
}

#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace titlebar::ps5::shellui {

namespace {

static_assert(SOL_SOCKET == 0xffff);
static_assert(SO_RCVTIMEO == 0x1006);
static_assert(sizeof(timeval) == 16);

struct MonoDomain;
struct MonoThread;
struct MonoAssembly;
struct MonoImage;
struct MonoClass;
struct MonoMethod;
struct MonoProperty;
struct MonoObject;
struct MonoString;

using mono_get_root_domain_t = MonoDomain* (*)();
using mono_domain_get_t = MonoDomain* (*)();
using mono_thread_attach_t = MonoThread* (*)(MonoDomain*);
using mono_domain_assembly_open_t = MonoAssembly* (*)(MonoDomain*, const char*);
using mono_assembly_get_image_t = MonoImage* (*)(MonoAssembly*);
using mono_class_from_name_t = MonoClass* (*)(MonoImage*, const char*, const char*);
using mono_class_get_method_from_name_t = MonoMethod* (*)(MonoClass*, const char*, int);
using mono_class_get_property_from_name_t = MonoProperty* (*)(MonoClass*, const char*);
using mono_property_get_get_method_t = MonoMethod* (*)(MonoProperty*);
using mono_property_get_set_method_t = MonoMethod* (*)(MonoProperty*);
using mono_runtime_invoke_t = MonoObject* (*)(MonoMethod*, void*, void**, MonoObject**);
using mono_string_new_t = MonoString* (*)(MonoDomain*, const char*);
using mono_object_new_t = MonoObject* (*)(MonoDomain*, MonoClass*);
using mono_runtime_object_init_t = void (*)(MonoObject*);
using mono_object_unbox_t = void* (*)(MonoObject*);
using mono_compile_method_t = void* (*)(MonoMethod*);
using mono_gchandle_new_t = std::uint32_t (*)(MonoObject*, int);
using mono_gchandle_get_target_t = MonoObject* (*)(std::uint32_t);
using mono_gchandle_free_t = void (*)(std::uint32_t);

extern "C" {
MonoDomain* mono_get_root_domain();
MonoDomain* mono_domain_get();
MonoThread* mono_thread_attach(MonoDomain*);
MonoAssembly* mono_domain_assembly_open(MonoDomain*, const char*);
MonoImage* mono_assembly_get_image(MonoAssembly*);
MonoClass* mono_class_from_name(MonoImage*, const char*, const char*);
MonoMethod* mono_class_get_method_from_name(MonoClass*, const char*, int);
MonoProperty* mono_class_get_property_from_name(MonoClass*, const char*);
MonoMethod* mono_property_get_get_method(MonoProperty*);
MonoMethod* mono_property_get_set_method(MonoProperty*);
MonoObject* mono_runtime_invoke(MonoMethod*, void*, void**, MonoObject**);
MonoString* mono_string_new(MonoDomain*, const char*);
MonoObject* mono_object_new(MonoDomain*, MonoClass*);
void mono_runtime_object_init(MonoObject*);
void* mono_object_unbox(MonoObject*);
void* mono_compile_method(MonoMethod*);
std::uint32_t mono_gchandle_new(MonoObject*, int);
MonoObject* mono_gchandle_get_target(std::uint32_t);
void mono_gchandle_free(std::uint32_t);
}

mono_get_root_domain_t mono_get_root_domain_ = mono_get_root_domain;
mono_domain_get_t mono_domain_get_ = mono_domain_get;
mono_thread_attach_t mono_thread_attach_ = mono_thread_attach;
mono_domain_assembly_open_t mono_domain_assembly_open_ =
    mono_domain_assembly_open;
mono_assembly_get_image_t mono_assembly_get_image_ = mono_assembly_get_image;
mono_class_from_name_t mono_class_from_name_ = mono_class_from_name;
mono_class_get_method_from_name_t mono_class_get_method_from_name_ =
    mono_class_get_method_from_name;
mono_class_get_property_from_name_t mono_class_get_property_from_name_ =
    mono_class_get_property_from_name;
mono_property_get_get_method_t mono_property_get_get_method_ =
    mono_property_get_get_method;
mono_property_get_set_method_t mono_property_get_set_method_ =
    mono_property_get_set_method;
mono_runtime_invoke_t mono_runtime_invoke_ = mono_runtime_invoke;
mono_string_new_t mono_string_new_ = mono_string_new;
mono_object_new_t mono_object_new_ = mono_object_new;
mono_runtime_object_init_t mono_runtime_object_init_ =
    mono_runtime_object_init;
mono_object_unbox_t mono_object_unbox_ = mono_object_unbox;
mono_compile_method_t mono_compile_method_ = mono_compile_method;
mono_gchandle_new_t mono_gchandle_new_ = mono_gchandle_new;
mono_gchandle_get_target_t mono_gchandle_get_target_ =
    mono_gchandle_get_target;
mono_gchandle_free_t mono_gchandle_free_ = mono_gchandle_free;

MonoDomain* g_domain{};
MonoImage* g_pui_image{};
std::uint32_t g_game_scene_handle{};

int g_pad_handle = -1;
int g_pad_init_state = 0;
int g_pad_user = -1;
MonoMethod* g_find_scene_method{};
bool g_background_render_mode = false;


using application_update_t = void (*)(MonoObject*);
application_update_t g_application_update_original{};
bool g_hook_install_confirmed = false;
bool g_hook_attempted = false;

std::atomic_bool g_runtime_ready{false};

int g_receiver_fd = -1;

/* ---- TitleBar overlay: rows arrive over loopback UDP from the overlay
 * worker inside the controller. The receiver publishes packets under
 * g_overlay_mutex; the update hook applies them to the UI. */
constexpr std::uint64_t kOverlayStaleMs = 3000;  /* rows go stale when packets stop arriving */
constexpr bool kShowOverlayStatus = true;        /* show a banner when overlay is unavailable */
std::atomic<bool> g_titlebar_overlay_enabled{true}; /* touchpad-controlled visibility */
std::atomic<bool> g_touchpad_close_enabled{false};  /* hold-to-close allowed by the controller */
std::atomic<bool> g_controller_restarted{false};    /* sequence went backwards: new controller */
titlebar::TouchpadHold g_touchpad_hold{};
std::atomic<bool> g_config_overlay_enabled{true};
std::atomic<bool> g_touchpad_toggle_enabled{true};
titlebar::TouchpadTripleClick g_touchpad_triple_click{};
titlebar_wire_t g_overlay_packet{};
pthread_mutex_t g_overlay_mutex = PTHREAD_MUTEX_INITIALIZER;
std::atomic<std::uint64_t> g_overlay_rx_count{0};
std::atomic<std::uint64_t> g_overlay_rx_ms{0};
std::uint64_t g_overlay_applied_count = 0;
bool g_overlay_hidden = false;
std::uint32_t g_overlay_row_handle[TITLEBAR_ROWS]{};
std::uint32_t g_overlay_shadow_handle[TITLEBAR_ROWS]{};
std::uint32_t g_icon_handle = 0;
std::uint32_t g_background_handle = 0;
/* What the background panel was last told, so PUI is only touched on change. */
struct BackgroundState {
    bool known;
    bool shown;
    float x, y, width, height;
    float opacity;
    std::uint64_t applied_ms;
};
BackgroundState g_background_state{};
float g_panel_max_width = 0.0f;   /* widest text seen since the last reset: no pulsing */
struct OverlayLayout {
    int font;
    int requested_font;
    int corner;
    int rows;
    float mx;
    float my;
    float screen_width;
    float screen_height;
    float r;
    float g;
    float b;
    bool shadow;
    bool horizontal;
    bool valid;
    char icon_title[TITLEBAR_TITLE_ID_LEN]{};   /* artwork shown, empty = none */
    bool bg_on{};
    std::uint8_t style{};
    float bar_y{};
    float bar_h{};
    float text_x{};
    float y0{};
    float line_h{};
    float icon_y{};
    float icon_px{};
};
OverlayLayout g_overlay_layout{};
std::atomic<bool> g_overlay_draw_busy{false};   /* the draw routine must never run twice at once */
int g_row_rebuild_count = 0;

struct OverlayDrawGuard {
    explicit OverlayDrawGuard(std::atomic<bool>& f) : flag(f), owns(!f.exchange(true)) {}
    ~OverlayDrawGuard() { if (owns) flag.store(false); }
    std::atomic<bool>& flag;
    bool owns;
};
constexpr const char* kPuiDll =
    "/system_ex/common_ex/lib/Sce.PlayStation.PUI.dll";
constexpr const char* kAppSystemDll =
    "/system_ex/common_ex/lib/Sce.Vsh.ShellUI.AppSystem.dll";
constexpr const char* kCoreDll =
    "/system_ex/common_ex/lib/Sce.PlayStation.Core.dll";

extern "C" __attribute__((naked, noinline, used, aligned(16)))
void titlebar_update_trampoline() {
    __asm__ volatile(
        ".rept 128\n"
        "nop\n"
        ".endr\n"
        "ret\n");
}

void application_update_hook(MonoObject* instance);

constexpr std::size_t kAbsoluteJumpSize = 14;
constexpr std::size_t kAtomicPatchSize = 16;
constexpr std::size_t kTrampolineCapacity = 128;

void encode_absolute_jump(
    std::uint8_t* output,
    const void* destination) noexcept {

    static constexpr std::uint8_t kPrefix[6] = {
        0xff, 0x25, 0x00, 0x00, 0x00, 0x00,
    };
    std::memcpy(output, kPrefix, sizeof(kPrefix));
    const std::uint64_t target =
        reinterpret_cast<std::uint64_t>(destination);
    std::memcpy(output + sizeof(kPrefix), &target, sizeof(target));
}

bool prepare_trampoline(
    const std::uint8_t* original,
    std::size_t original_size,
    const void* continuation) noexcept {

    if (!original || original_size == 0 ||
        original_size + (continuation ? kAbsoluteJumpSize : 0) >
            kTrampolineCapacity) {
        return false;
    }

    auto* trampoline = reinterpret_cast<std::uint8_t*>(
        &titlebar_update_trampoline);
    std::memcpy(trampoline, original, original_size);
    std::size_t written = original_size;
    if (continuation) {
        encode_absolute_jump(trampoline + written, continuation);
        written += kAbsoluteJumpSize;
    }

    __builtin___clear_cache(
        reinterpret_cast<char*>(trampoline),
        reinterpret_cast<char*>(trampoline + written));
    return true;
}

std::size_t decode_relocatable_instruction(
    const std::uint8_t* code,
    std::size_t available) noexcept {

    if (!code || available == 0)
        return 0;

    std::size_t cursor = 0;
    bool rex_w = false;
    bool operand16 = false;

    while (cursor < available) {
        const std::uint8_t byte = code[cursor];
        if (byte == 0x66) {
            operand16 = true;
            ++cursor;
            continue;
        }
        if (byte == 0x67) {

            return 0;
        }
        if (byte == 0xf0 || byte == 0xf2 || byte == 0xf3 ||
            byte == 0x2e || byte == 0x36 || byte == 0x3e ||
            byte == 0x26 || byte == 0x64 || byte == 0x65) {
            ++cursor;
            continue;
        }
        if (byte >= 0x40 && byte <= 0x4f) {
            rex_w = (byte & 0x08U) != 0;
            ++cursor;
            continue;
        }
        break;
    }

    if (cursor >= available)
        return 0;

    const std::uint8_t opcode = code[cursor++];

    if ((opcode >= 0x50 && opcode <= 0x5f) || opcode == 0x90)
        return cursor;

    if (opcode == 0x68) {
        const std::size_t immediate = operand16 ? 2U : 4U;
        return cursor + immediate <= available
            ? cursor + immediate
            : 0;
    }
    if (opcode == 0x6a)
        return cursor + 1U <= available ? cursor + 1U : 0;

    if (opcode >= 0xb8 && opcode <= 0xbf) {
        const std::size_t immediate = rex_w ? 8U : (operand16 ? 2U : 4U);
        return cursor + immediate <= available
            ? cursor + immediate
            : 0;
    }

    if (opcode == 0xe8 || opcode == 0xe9 || opcode == 0xeb ||
        (opcode >= 0x70 && opcode <= 0x7f) ||
        (opcode >= 0xe0 && opcode <= 0xe3)) {
        return 0;
    }

    std::size_t immediate = 0;
    bool has_modrm = false;

    switch (opcode) {
    case 0x01: case 0x03: case 0x09: case 0x0b:
    case 0x21: case 0x23: case 0x29: case 0x2b:
    case 0x31: case 0x33: case 0x39: case 0x3b:
    case 0x63: case 0x85: case 0x87: case 0x89:
    case 0x8b: case 0x8d:
        has_modrm = true;
        break;
    case 0x80: case 0x82: case 0x83: case 0xc6:
        has_modrm = true;
        immediate = 1;
        break;
    case 0x81: case 0xc7:
        has_modrm = true;
        immediate = operand16 ? 2U : 4U;
        break;
    case 0x0f: {
        if (cursor >= available)
            return 0;
        const std::uint8_t second = code[cursor++];
        if (second >= 0x80 && second <= 0x8f)
            return 0;
        if (second == 0x1e || second == 0x1f ||
            second == 0xb6 || second == 0xb7 ||
            second == 0xbe || second == 0xbf) {
            has_modrm = true;
            break;
        }
        return 0;
    }
    default:
        return 0;
    }

    if (!has_modrm || cursor >= available)
        return 0;

    const std::uint8_t modrm = code[cursor++];
    const std::uint8_t mod = static_cast<std::uint8_t>(modrm >> 6);
    const std::uint8_t rm = static_cast<std::uint8_t>(modrm & 7U);

    if (mod != 3 && rm == 4) {
        if (cursor >= available)
            return 0;
        const std::uint8_t sib = code[cursor++];
        const std::uint8_t base = static_cast<std::uint8_t>(sib & 7U);
        if (mod == 0 && base == 5) {
            if (cursor + 4U > available)
                return 0;
            cursor += 4U;
        }
    } else if (mod == 0 && rm == 5) {

        return 0;
    }

    if (mod == 1) {
        if (cursor + 1U > available)
            return 0;
        cursor += 1U;
    } else if (mod == 2) {
        if (cursor + 4U > available)
            return 0;
        cursor += 4U;
    }

    if (cursor + immediate > available)
        return 0;
    return cursor + immediate;
}

std::size_t native_patch_length(
    const std::uint8_t* code) noexcept {

    std::size_t length = 0;
    while (length < kAbsoluteJumpSize) {
        const std::size_t decoded = decode_relocatable_instruction(
            code + length,
            kAtomicPatchSize - length);
        if (decoded == 0)
            return 0;
        length += decoded;
    }

    return length <= kAtomicPatchSize ? length : 0;
}

template <typename T>
bool write_exact_file(
    const char* path,
    const T& value) noexcept {

    FILE* fp = std::fopen(path, "wb");
    if (!fp)
        return false;

    const bool complete =
        std::fwrite(&value, 1, sizeof(value), fp) == sizeof(value) &&
        std::fflush(fp) == 0;
    const bool closed = std::fclose(fp) == 0;
    return complete && closed;
}

template <typename T>
bool read_exact_file(const char* path, T& value) noexcept {
    FILE* fp = std::fopen(path, "rb");
    if (!fp)
        return false;

    const std::size_t count = std::fread(&value, 1, sizeof(value), fp);
    std::fclose(fp);
    return count == sizeof(value);
}

bool publish_hook_request(
    std::uint8_t* method,
    const std::array<std::uint8_t, kAtomicPatchSize>& expected,
    const std::array<std::uint8_t, kAtomicPatchSize>& desired,
    std::size_t displaced_size,
    application_update_t original_call,
    std::uint64_t& nonce) noexcept {

    ShellUiHookRequest request{};
    request.pid = getpid();
    request.method_address =
        reinterpret_cast<std::uint64_t>(method);
    request.hook_address =
        reinterpret_cast<std::uint64_t>(&application_update_hook);
    request.original_call_address =
        reinterpret_cast<std::uint64_t>(original_call);
    request.displaced_size = static_cast<std::uint32_t>(displaced_size);
    std::memcpy(request.expected, expected.data(), expected.size());
    std::memcpy(request.desired, desired.data(), desired.size());
    request.nonce = request.method_address ^ request.hook_address ^
        request.original_call_address ^
        (static_cast<std::uint64_t>(request.pid) << 32U) ^
        0x8d4f23a76c19e502ULL;
    if (request.nonce == 0)
        request.nonce = 1;
    request.checksum = shellui_hook_request_checksum(request);
    nonce = request.nonce;

    return write_exact_file(
        kShellUiHookRequestPath,
        request);
}

bool wait_for_native_hook_ack(
    pid_t pid,
    std::uint64_t nonce,
    ShellUiHookAck& ack) noexcept;

void log_line(const char* fmt, ...);
MonoImage* open_image(const char* path);

bool probe_hook_bytes(
    std::uint8_t* method,
    std::array<std::uint8_t, kAtomicPatchSize>& expected) noexcept {

    const std::array<std::uint8_t, kAtomicPatchSize> empty{};
    std::uint64_t nonce = 0;
    record_stage("hook_probe_request");
    if (!publish_hook_request(
            method,
            empty,
            empty,
            0,
            nullptr,
            nonce)) {
        log_line(
            "Application.Update probe publish failed method=%p",
            static_cast<void*>(method));
        return false;
    }

    ShellUiHookAck ack{};
    record_stage("hook_probe_ack_wait");
    if (!wait_for_native_hook_ack(getpid(), nonce, ack)) {
        log_line(
            "Application.Update probe timeout method=%p nonce=0x%llx",
            static_cast<void*>(method),
            static_cast<unsigned long long>(nonce));
        return false;
    }

    if (ack.phase != static_cast<std::uint8_t>(ShellUiHookAckPhase::Probe) ||
        ack.status != static_cast<std::int32_t>(ShellUiHookStatus::Success) ||
        ack.verified == 0 || ack.detached == 0 || ack.auth_restored == 0) {
        log_line(
            "Application.Update probe failed method=%p status=%d "
            "read_rc=%d verified=%u detached=%u auth_restored=%u phase=%u",
            static_cast<void*>(method),
            ack.status,
            ack.read_rc,
            static_cast<unsigned>(ack.verified),
            static_cast<unsigned>(ack.detached),
            static_cast<unsigned>(ack.auth_restored),
            static_cast<unsigned>(ack.phase));
        return false;
    }

    std::memcpy(expected.data(), ack.observed, expected.size());
    return true;
}

bool wait_for_native_hook_ack(
    pid_t pid,
    std::uint64_t nonce,
    ShellUiHookAck& ack) noexcept {

    for (int attempt = 0; attempt < 1000; ++attempt) {
        ShellUiHookAck candidate{};
        if (read_exact_file(kShellUiHookAckPath, candidate) &&
            candidate.magic == kShellUiHookAckMagic &&
            candidate.version == kShellUiHookProtocolVersion &&
            candidate.pid == pid &&
            candidate.nonce == nonce &&
            candidate.checksum == shellui_hook_ack_checksum(candidate)) {
            ack = candidate;
            return true;
        }
        usleep(20000);
    }
    return false;
}

enum class MainThreadGuardResult {
    Installed,
    Unsupported,
    Failed,
};

bool publish_main_thread_guard_request(
    std::uint8_t* method,
    const std::array<std::uint8_t, kAtomicPatchSize>& expected,
    std::uint64_t& nonce) noexcept {

    ShellUiHookRequest request{};
    request.pid = getpid();
    request.method_address = reinterpret_cast<std::uint64_t>(method);
    request.hook_address = request.method_address;
    request.original_call_address = 0;
    request.displaced_size = 1;
    std::memcpy(request.expected, expected.data(), expected.size());
    std::memcpy(request.desired, expected.data(), expected.size());
    request.desired[0] = 0xc3;
    request.nonce = request.method_address ^
        (static_cast<std::uint64_t>(request.pid) << 32U) ^
        0x6d9bc2f1a54837e0ULL;
    if (request.nonce == 0)
        request.nonce = 1;
    request.checksum = shellui_hook_request_checksum(request);
    nonce = request.nonce;
    return write_exact_file(kShellUiHookRequestPath, request);
}

MainThreadGuardResult install_main_thread_guard() {
    record_stage("legacy_guard_lookup");

    MonoImage* core = open_image(kCoreDll);
    if (!core) {
        log_line("legacy guard: core image unavailable");
        return MainThreadGuardResult::Failed;
    }

    MonoClass* diagnostics = mono_class_from_name_(
        core,
        "Sce.PlayStation.Core.Runtime",
        "Diagnostics");
    MonoMethod* check = diagnostics
        ? mono_class_get_method_from_name_(
              diagnostics,
              "CheckRunningOnMainThread",
              0)
        : nullptr;
    if (!check) {
        log_line("legacy guard: CheckRunningOnMainThread unavailable");
        return MainThreadGuardResult::Failed;
    }

    record_stage("legacy_guard_compile");
    auto* address = static_cast<std::uint8_t*>(mono_compile_method_(check));
    if (!address) {
        log_line("legacy guard: compile failed");
        return MainThreadGuardResult::Failed;
    }

    std::array<std::uint8_t, kAtomicPatchSize> expected{};
    record_stage("legacy_guard_probe");
    if (!probe_hook_bytes(address, expected)) {
        log_line("legacy guard: probe failed method=%p",
                 static_cast<void*>(address));
        return MainThreadGuardResult::Failed;
    }

    if (expected[0] == 0xc3) {
        log_line("legacy guard already disabled method=%p",
                 static_cast<void*>(address));
        record_stage("legacy_guard_ready");
        return MainThreadGuardResult::Installed;
    }

    std::uint64_t nonce = 0;
    record_stage("legacy_guard_request");
    if (!publish_main_thread_guard_request(address, expected, nonce)) {
        log_line("legacy guard: request publish failed method=%p",
                 static_cast<void*>(address));
        return MainThreadGuardResult::Failed;
    }

    ShellUiHookAck ack{};
    record_stage("legacy_guard_ack_wait");
    if (!wait_for_native_hook_ack(getpid(), nonce, ack)) {
        log_line("legacy guard: request timeout method=%p",
                 static_cast<void*>(address));
        return MainThreadGuardResult::Failed;
    }

    if (ack.status ==
        static_cast<std::int32_t>(ShellUiHookStatus::UnsupportedFirmware)) {
        log_line("legacy guard unsupported by controller method=%p",
                 static_cast<void*>(address));
        return MainThreadGuardResult::Unsupported;
    }

    if (ack.phase != static_cast<std::uint8_t>(
            ShellUiHookAckPhase::MainThreadGuard) ||
        ack.status != static_cast<std::int32_t>(ShellUiHookStatus::Success) ||
        ack.verified == 0 || ack.detached == 0 || ack.auth_restored == 0) {
        log_line(
            "legacy guard failed method=%p status=%d read_rc=%d write_rc=%d "
            "verified=%u restored=%u detached=%u auth_restored=%u phase=%u",
            static_cast<void*>(address),
            ack.status,
            ack.read_rc,
            ack.write_rc,
            static_cast<unsigned>(ack.verified),
            static_cast<unsigned>(ack.restored),
            static_cast<unsigned>(ack.detached),
            static_cast<unsigned>(ack.auth_restored),
            static_cast<unsigned>(ack.phase));
        return MainThreadGuardResult::Failed;
    }

    log_line(
        "legacy main-thread guard online method=%p stopped_patch=1 "
        "bytes_changed=1 verified=1",
        static_cast<void*>(address));
    record_stage("legacy_guard_ready");
    return MainThreadGuardResult::Installed;
}

void log_line(const char* fmt, ...) {
    FILE* fp = std::fopen(
        "/system_tmp/titlebar_shellui.log", "a");
    if (!fp)
        return;

    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(fp, fmt, ap);
    va_end(ap);
    std::fputc('\n', fp);
    std::fclose(fp);
}

MonoImage* open_image(const char* path) {
    if (!g_domain || !mono_domain_assembly_open_ || !mono_assembly_get_image_)
        return nullptr;

    MonoAssembly* assembly = mono_domain_assembly_open_(g_domain, path);
    return assembly ? mono_assembly_get_image_(assembly) : nullptr;
}

MonoObject* invoke(
    MonoMethod* method,
    MonoObject* instance,
    void** args = nullptr) {

    if (!method || !mono_runtime_invoke_)
        return nullptr;

    MonoObject* exception = nullptr;
    MonoObject* result = mono_runtime_invoke_(
        method,
        instance,
        args,
        &exception);

    return exception ? nullptr : result;
}

MonoMethod* property_getter(MonoClass* klass, const char* name) {
    if (!klass)
        return nullptr;
    MonoProperty* property =
        mono_class_get_property_from_name_(klass, name);
    return property ? mono_property_get_get_method_(property) : nullptr;
}

MonoMethod* property_setter(MonoClass* klass, const char* name) {
    if (!klass)
        return nullptr;
    MonoProperty* property =
        mono_class_get_property_from_name_(klass, name);
    return property ? mono_property_get_set_method_(property) : nullptr;
}

bool read_float_property(
    MonoClass* klass,
    MonoObject* instance,
    const char* name,
    float* value) {
    if (!klass || !instance || !value || !mono_object_unbox_)
        return false;
    MonoMethod* getter = property_getter(klass, name);
    MonoObject* boxed = getter ? invoke(getter, instance) : nullptr;
    void* raw = boxed ? mono_object_unbox_(boxed) : nullptr;
    if (!raw)
        return false;
    float candidate = 0.0f;
    std::memcpy(&candidate, raw, sizeof(candidate));
    if (!(candidate >= 0.0f && candidate <= 16384.0f))
        return false;
    *value = candidate;
    return true;
}

bool read_widget_dimensions(MonoObject* root, float* width, float* height) {
    if (!g_pui_image || !mono_class_from_name_)
        return false;
    MonoClass* widget = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "Widget");
    return read_float_property(widget, root, "Width", width) &&
           read_float_property(widget, root, "Height", height) &&
           *width >= 640.0f && *height >= 480.0f;
}

bool set_property_object(
    MonoClass* klass,
    MonoObject* instance,
    const char* name,
    MonoObject* value);

bool set_label_font(MonoClass* label_class, MonoObject* label, MonoObject* font) {
    return label_class && label && font &&
           set_property_object(label_class, label, "Font", font);
}

float estimated_label_width(const char* text, int font_px) {
    return text
        ? static_cast<float>(std::strlen(text)) *
              static_cast<float>(font_px) * 0.62f
        : 0.0f;
}

MonoObject* managed_target(std::uint32_t handle) {
    return handle != 0 && mono_gchandle_get_target_
        ? mono_gchandle_get_target_(handle)
        : nullptr;
}

bool replace_managed_handle(
    std::uint32_t& handle,
    MonoObject* object) {

    if (!object || !mono_gchandle_new_ || !mono_gchandle_get_target_)
        return false;

    if (handle != 0 && managed_target(handle) == object)
        return true;

    if (handle != 0 && mono_gchandle_free_)
        mono_gchandle_free_(handle);

    handle = mono_gchandle_new_(object, 1);
    return handle != 0 && managed_target(handle) == object;
}

void release_managed_handle(std::uint32_t& handle) {
    if (handle != 0 && mono_gchandle_free_)
        mono_gchandle_free_(handle);
    handle = 0;
}

MonoObject* get_root_widget() {
    MonoObject* game_scene = managed_target(g_game_scene_handle);
    if (!game_scene)
        return nullptr;

    MonoClass* scene = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI.UI2",
        "Scene");
    MonoMethod* getter = property_getter(scene, "RootWidget");
    return getter ? invoke(getter, game_scene) : nullptr;
}

bool remove_child(MonoObject* root, MonoObject* child) {
    if (!root || !child || !g_pui_image || !mono_runtime_invoke_)
        return false;

    MonoClass* klass = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI.UI2",
        "Widget");
    MonoMethod* method = klass
        ? mono_class_get_method_from_name_(klass, "RemoveChild", 1)
        : nullptr;
    if (!method)
        return false;

    void* args[1] = {child};
    MonoObject* exception = nullptr;
    mono_runtime_invoke_(method, root, args, &exception);
    return exception == nullptr;
}

void remove_and_release_handle(MonoObject* root, std::uint32_t& handle) {
    if (handle != 0) {
        MonoObject* target = managed_target(handle);
        if (target && root) {
            remove_child(root, target);
        }
        release_managed_handle(handle);
    }
}

bool set_label_text(MonoObject* label, const char* text);   /* defined below */

/* Removing a widget does not visibly erase it on every firmware: on 13.40 the old copy stayed on
 * screen with frozen text. A label with empty text draws nothing, so blank before dropping. */
void titlebar_blank_rows() {
    for (auto h : g_overlay_row_handle) {
        MonoObject* old = managed_target(h);
        if (old) set_label_text(old, "");
    }
    for (auto h : g_overlay_shadow_handle) {
        MonoObject* old = managed_target(h);
        if (old) set_label_text(old, "");
    }
}

std::uint64_t titlebar_now_ms();              /* defined with the packet intake */
void remove_icon(MonoObject* root);          /* defined with the artwork code */
void retire_background(MonoObject* root);    /* defined with the background code */

void titlebar_remove_rows(MonoObject* root) {
    static int logged = 0;
    if (logged++ < 10)
        log_line("titlebar: rows released (scene change)");
    titlebar_blank_rows();
    for (auto& h : g_overlay_row_handle)
        remove_and_release_handle(root, h);
    for (auto& h : g_overlay_shadow_handle)
        remove_and_release_handle(root, h);
    remove_icon(root);
    retire_background(root);
    g_overlay_layout.valid = false;
    g_overlay_applied_count = 0;
    g_overlay_hidden = false;
}

void titlebar_release_rows() {
    titlebar_blank_rows();
    for (auto& h : g_overlay_row_handle)
        release_managed_handle(h);
    for (auto& h : g_overlay_shadow_handle)
        release_managed_handle(h);
    release_managed_handle(g_icon_handle);
    release_managed_handle(g_background_handle);
    g_background_state = BackgroundState{};
    g_panel_max_width = 0.0f;
    g_overlay_layout.valid = false;
    g_overlay_applied_count = 0;
    g_overlay_hidden = false;
}

bool refresh_game_scene() {
    if (!g_domain || !g_find_scene_method || !mono_string_new_)
        return false;

    MonoDomain* active_domain = mono_domain_get_();
    MonoString* game_path = mono_string_new_(
        active_domain ? active_domain : g_domain,
        "Game");
    void* find_args[1] = {game_path};
    MonoObject* game_scene = invoke(
        g_find_scene_method, nullptr, find_args);
    if (!game_scene)
        return false;

    if (managed_target(g_game_scene_handle) != game_scene) {
        MonoObject* old_root = get_root_widget();
        if (old_root) {
            titlebar_remove_rows(old_root);
        } else {
            titlebar_release_rows();
        }
        if (!replace_managed_handle(g_game_scene_handle, game_scene))
            return false;
        log_line(
            "Game ContainerScene refreshed scene=%p handle=%u mode=%s",
            static_cast<void*>(game_scene),
            g_game_scene_handle,
            g_background_render_mode ? "legacy-background" : "update-hook");
    }
    return true;
}

template <typename T>
bool set_property_direct(
    MonoClass* klass,
    MonoObject* instance,
    const char* name,
    T value) {

    MonoMethod* setter = property_setter(klass, name);
    if (!setter)
        return false;

    void* thunk = mono_compile_method_(setter);
    if (!thunk)
        return false;

    auto fn = reinterpret_cast<void (*)(MonoObject*, T)>(thunk);
    fn(instance, value);
    return true;
}

bool set_property_object(
    MonoClass* klass,
    MonoObject* instance,
    const char* name,
    MonoObject* value) {

    MonoMethod* setter = property_setter(klass, name);
    if (!setter)
        return false;

    void* args[1] = {value};
    MonoObject* exception = nullptr;
    mono_runtime_invoke_(setter, instance, args, &exception);
    return exception == nullptr;
}

MonoObject* create_font(int size) {
    MonoClass* klass = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI.UI2",
        "UIFont");
    if (!klass)
        return nullptr;

    MonoObject* boxed = mono_object_new_(g_domain, klass);
    if (!boxed)
        return nullptr;

    void* real = mono_object_unbox_(boxed);
    MonoMethod* ctor = mono_class_get_method_from_name_(klass, ".ctor", 3);
    void* thunk = ctor ? mono_compile_method_(ctor) : nullptr;
    if (!real || !thunk)
        return nullptr;

    auto fn = reinterpret_cast<void (*)(void*, int, int, int)>(thunk);
    fn(real, size, 0, 0);
    return reinterpret_cast<MonoObject*>(real);
}

MonoObject* create_color(float r, float g, float b, float a) {
    MonoClass* klass = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI",
        "UIColor");
    if (!klass)
        return nullptr;

    MonoObject* boxed = mono_object_new_(g_domain, klass);
    if (!boxed)
        return nullptr;

    void* real = mono_object_unbox_(boxed);
    MonoMethod* ctor = mono_class_get_method_from_name_(klass, ".ctor", 4);
    void* thunk = ctor ? mono_compile_method_(ctor) : nullptr;
    if (!real || !thunk)
        return nullptr;

    auto fn = reinterpret_cast<void (*)(void*, float, float, float, float)>(thunk);
    fn(real, r, g, b, a);
    return reinterpret_cast<MonoObject*>(real);
}

MonoObject* create_label(
    const char* name,
    float x,
    float y,
    const char* text,
    MonoObject* font,
    int horizontal_alignment,
    float r,
    float g,
    float b,
    float a) {

    MonoClass* klass = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI.UI2",
        "Label");
    if (!klass)
        return nullptr;

    MonoObject* label = mono_object_new_(g_domain, klass);
    if (!label)
        return nullptr;

    mono_runtime_object_init_(label);

    MonoString* mono_name = mono_string_new_(g_domain, name);
    MonoString* mono_text = mono_string_new_(g_domain, text);
    MonoObject* color = create_color(r, g, b, a);

    bool ok = true;
    ok &= set_property_direct(klass, label, "Name", mono_name);
    ok &= set_property_direct(klass, label, "X", x);
    ok &= set_property_direct(klass, label, "Y", y);
    ok &= set_property_direct(klass, label, "Text", mono_text);
    ok &= set_property_object(klass, label, "Font", font);
    ok &= set_property_direct(
        klass, label, "HorizontalAlignment", horizontal_alignment);
    ok &= set_property_direct(klass, label, "VerticalAlignment", 0);
    ok &= set_property_object(klass, label, "TextColor", color);
    ok &= set_property_direct(klass, label, "FitWidthToText", true);
    ok &= set_property_direct(klass, label, "FitHeightToText", true);

    return ok ? label : nullptr;
}

bool append_child(MonoObject* root, MonoObject* child) {
    MonoClass* klass = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI.UI2",
        "Widget");
    MonoMethod* method = klass
        ? mono_class_get_method_from_name_(klass, "AppendChild", 1)
        : nullptr;
    if (!method || !root || !child)
        return false;

    void* args[1] = {child};
    MonoObject* exception = nullptr;
    mono_runtime_invoke_(method, root, args, &exception);
    return exception == nullptr;
}

/* ---- game artwork (icon0.png) ----
 * ShellUI cannot read /data, and loading a file it cannot read can hang the console. So the
 * renderer copies the icon itself into a directory it has just proven writable, checks the PNG
 * signature, and only ever hands that verified copy to ImageBox.LoadAsync.
 * Technique credit: ps5-dualsense-overlay / ps5-hud-dualsense-overlay by erickdavestech. */
char g_icon_staged[TITLEBAR_TITLE_ID_LEN]{};   /* title whose copy is on disk now */
char g_icon_failed[TITLEBAR_TITLE_ID_LEN]{};   /* title we already failed to stage */
char g_icon_path[96]{};
char g_icon_uri[112]{};
char g_icon_stale[96]{};                       /* previous copy, deleted after its widget is gone */

/* One attempt per title; true once a verified copy of its icon is on disk. */
bool stage_icon(const char* title_id) {
    if (!titlebar::icon_title_ok(title_id, sizeof(g_icon_staged)))
        return false;
    if (std::strcmp(g_icon_staged, title_id) == 0)
        return true;
    if (std::strcmp(g_icon_failed, title_id) == 0)
        return false;

    if (g_icon_path[0]) {   /* the previous title's copy is dropped after its widget is removed */
        std::memcpy(g_icon_stale, g_icon_path, sizeof(g_icon_stale));
        g_icon_path[0] = g_icon_uri[0] = g_icon_staged[0] = '\0';
    }

    char src[2][96];
    std::snprintf(src[0], sizeof(src[0]), "/user/appmeta/%s/icon0.png", title_id);
    std::snprintf(src[1], sizeof(src[1]), "/user/app/%s/sce_sys/icon0.png", title_id);
    static const char* const kDirs[] = {"/Temp", "/download"};   /* not /system_tmp: it is tiny */
    char dst[96];
    for (const char* dir : kDirs) {
        std::snprintf(dst, sizeof(dst), "%s/tb_%s.png", dir, title_id);
        for (const auto& source : src) {
            if (!titlebar::copy_png(source, dst))
                continue;
            std::memcpy(g_icon_path, dst, sizeof(g_icon_path));
            std::snprintf(g_icon_uri, sizeof(g_icon_uri), "file://%s", dst);
            std::memcpy(g_icon_staged, title_id, sizeof(g_icon_staged));
            log_line("titlebar: artwork staged %s from %s", dst, source);
            return true;
        }
    }
    std::memcpy(g_icon_failed, title_id, sizeof(g_icon_failed));
    log_line("titlebar: artwork unavailable for %s (icon unreadable from ShellUI or no writable dir)",
             title_id);
    return false;
}

MonoObject* create_icon(float x, float y, float size, const char* uri) {
    MonoClass* klass = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "ImageBox");
    if (!klass)
        return nullptr;
    MonoObject* box = mono_object_new_(g_domain, klass);
    if (!box)
        return nullptr;
    mono_runtime_object_init_(box);

    bool ok = true;
    ok &= set_property_direct(klass, box, "Name",
                              mono_string_new_(g_domain, "id_titlebar_icon"));
    ok &= set_property_direct(klass, box, "X", x);
    ok &= set_property_direct(klass, box, "Y", y);
    ok &= set_property_direct(klass, box, "Width", size);
    ok &= set_property_direct(klass, box, "Height", size);
    MonoMethod* load = mono_class_get_method_from_name_(klass, "LoadAsync", 1);
    if (!ok || !load)
        return nullptr;

    void* args[1] = {mono_string_new_(g_domain, uri)};
    MonoObject* exception = nullptr;
    mono_runtime_invoke_(load, box, args, &exception);
    return exception ? nullptr : box;
}

/* Removing a widget does not reliably erase it on every firmware, so hide it first. */
void set_icon_visible(bool visible) {
    MonoObject* box = managed_target(g_icon_handle);
    if (!box)
        return;
    MonoClass* klass = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "ImageBox");
    if (klass)
        (void)set_property_direct(klass, box, "Visible", visible);
}

void remove_icon(MonoObject* root) {
    set_icon_visible(false);
    remove_and_release_handle(root, g_icon_handle);
    if (g_icon_stale[0]) {
        std::remove(g_icon_stale);
        g_icon_stale[0] = '\0';
    }
}

/* ---- background panel ----
 * A PUI Panel with a black BackgroundColor sits behind the icon and text. Which appearance
 * properties exist differs between firmware builds, so they are best-effort; only geometry is
 * required. Technique follows PrefBar's background panel. */
bool bg_has_setter(MonoClass* primary, MonoClass* fallback, const char* name) {
    return property_setter(primary, name) != nullptr ||
           (fallback && fallback != primary && property_setter(fallback, name) != nullptr);
}

template <typename T>
bool bg_set(MonoClass* primary, MonoClass* fallback, MonoObject* o, const char* name, T value) {
    return set_property_direct(primary, o, name, value) ||
           (fallback && fallback != primary && set_property_direct(fallback, o, name, value));
}

bool bg_set_object(MonoClass* primary, MonoClass* fallback, MonoObject* o,
                   const char* name, MonoObject* value) {
    return set_property_object(primary, o, name, value) ||
           (fallback && fallback != primary && set_property_object(fallback, o, name, value));
}

MonoObject* create_background_panel(float opacity) {
    MonoClass* klass = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "Panel");
    MonoClass* widget = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "Widget");
    if (!klass)
        return nullptr;
    MonoObject* panel = mono_object_new_(g_domain, klass);
    if (!panel)
        return nullptr;
    mono_runtime_object_init_(panel);

    (void)bg_set(klass, widget, panel, "Name", mono_string_new_(g_domain, "id_titlebar_background"));
    const bool geometry =
        bg_set(klass, widget, panel, "X", 0.0f) && bg_set(klass, widget, panel, "Y", 0.0f) &&
        bg_set(klass, widget, panel, "Width", 1.0f) && bg_set(klass, widget, panel, "Height", 1.0f);
    if (!geometry)
        return nullptr;

    /* Prefer BackgroundOpacity; otherwise fold the opacity into the colour's alpha. */
    const bool has_opacity = bg_has_setter(klass, widget, "BackgroundOpacity");
    MonoObject* black = create_color(0.0f, 0.0f, 0.0f, has_opacity ? 1.0f : opacity);
    if (black)
        (void)bg_set_object(klass, widget, panel, "BackgroundColor", black);
    if (has_opacity)
        (void)bg_set(klass, widget, panel, "BackgroundOpacity", opacity);
    (void)bg_set(klass, widget, panel, "BackgroundStyle", 1);
    return panel;
}

/* Place and show/hide the panel. Hiding also collapses it and zeroes opacity, so a firmware that
 * ignores one of the three still draws nothing. Only changed values are sent to PUI. */
bool update_background(MonoObject* panel, bool show, float x, float y, float w, float h,
                       float opacity) {
    MonoClass* klass = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "Panel");
    MonoClass* widget = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "Widget");
    if (!panel || !klass)
        return false;
    if (!show) {
        x = 0.0f; y = 0.0f; w = 1.0f; h = 1.0f; opacity = 0.0f;
    }
    BackgroundState& st = g_background_state;
    /* Re-send everything about once a second so a panel PUI reset repairs itself. */
    const std::uint64_t now_ms = titlebar_now_ms();
    const bool first = !st.known || now_ms - st.applied_ms >= 1000U;
    const bool geometry_changed = first || st.x != x || st.y != y || st.width != w || st.height != h;
    const bool opacity_changed = first || st.opacity != opacity;
    const bool visibility_changed = first || st.shown != show;
    if (!geometry_changed && !opacity_changed && !visibility_changed)
        return true;

    const auto set_visibility = [&]() {
        bool ok = false;
        ok |= bg_set(klass, widget, panel, "BackgroundVisibility", show);
        ok |= bg_set(klass, widget, panel, "Visible", show);
        return ok;
    };
    bool geometry_ok = true;
    if (!show && visibility_changed)
        (void)set_visibility();
    if (opacity_changed) {
        if (bg_has_setter(klass, widget, "BackgroundOpacity")) {
            (void)bg_set(klass, widget, panel, "BackgroundOpacity", opacity);
        } else {
            MonoObject* color = create_color(0.0f, 0.0f, 0.0f, opacity);
            if (color)
                (void)bg_set_object(klass, widget, panel, "BackgroundColor", color);
        }
    }
    if (geometry_changed) {
        geometry_ok &= bg_set(klass, widget, panel, "X", x);
        geometry_ok &= bg_set(klass, widget, panel, "Y", y);
        geometry_ok &= bg_set(klass, widget, panel, "Width", w);
        geometry_ok &= bg_set(klass, widget, panel, "Height", h);
    }
    if (show && visibility_changed)
        (void)set_visibility();
    st = BackgroundState{true, show, x, y, w, h, opacity, now_ms};
    return geometry_ok;
}

/* Never drop the panel while it is still drawn: removal does not visibly erase widgets on every
 * firmware, so hide it first. */
void retire_background(MonoObject* root) {
    MonoObject* panel = managed_target(g_background_handle);
    if (panel) {
        g_background_state = BackgroundState{};   /* force every property out */
        (void)update_background(panel, false, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f);
    }
    remove_and_release_handle(root, g_background_handle);
    g_background_state = BackgroundState{};
    g_panel_max_width = 0.0f;
}

bool set_label_text(MonoObject* label, const char* text) {
    if (!label)
        return false;

    MonoClass* klass = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI.UI2",
        "Label");
    MonoString* mono_text = mono_string_new_(g_domain, text);
    return set_property_direct(klass, label, "Text", mono_text);
}

std::uint64_t titlebar_now_ms() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000u +
           static_cast<std::uint64_t>(ts.tv_nsec) / 1000000u;
}

/* receiver thread: validate, sanitise, publish */
void titlebar_ingest(const unsigned char* buf, long n) {
    static int rejected = 0;
    static int accepted = 0;
    if (n != static_cast<long>(sizeof(titlebar_wire_t))) {
        if (rejected++ < 5)
            log_line("titlebar: rx rejected size=%ld want=%lu", n,
                     static_cast<unsigned long>(sizeof(titlebar_wire_t)));
        return;
    }
    titlebar_wire_t pkt;
    std::memcpy(&pkt, buf, sizeof(pkt));
    if (!titlebar_wire_valid(&pkt, static_cast<std::size_t>(n))) {
        if (rejected++ < 5)
            log_line("titlebar: rx rejected invalid packet");
        return;
    }
    ++accepted;
    if (accepted <= 3 || accepted % 120 == 0)
        log_line("titlebar: rx ok #%d seq=%llu rows=%d",
                 accepted, static_cast<unsigned long long>(pkt.sequence), pkt.rows);
    for (int i = 0; i < TITLEBAR_ROWS; ++i) {
        char* t = pkt.text[i];
        t[TITLEBAR_ROW_LEN - 1] = '\0';
        for (char* c = t; *c; ++c) {
            const unsigned char u = static_cast<unsigned char>(*c);
            if (u < 0x20 || u > 0x7e)
                *c = ' ';   /* labels are single-line ASCII */
        }
    }
    pthread_mutex_lock(&g_overlay_mutex);
    g_overlay_packet = pkt;
    pthread_mutex_unlock(&g_overlay_mutex);
    g_config_overlay_enabled.store((pkt.flags & TITLEBAR_WIRE_FLAG_OVERLAY_ENABLED) != 0);
    g_touchpad_toggle_enabled.store((pkt.flags & TITLEBAR_WIRE_FLAG_TOUCHPAD_TOGGLE) != 0);
    g_touchpad_close_enabled.store((pkt.options & TITLEBAR_WIRE_OPT_TOUCHPAD_CLOSE) != 0);
    /* Sequence numbers restart at 1 in a new controller: undo a previous close/hide. */
    static std::uint64_t last_sequence = 0;
    if (pkt.sequence < last_sequence)
        g_controller_restarted.store(true);
    last_sequence = pkt.sequence;
    g_overlay_rx_ms.store(titlebar_now_ms());
    g_overlay_rx_count.fetch_add(1);
}

/* update hook: only touches widgets when something changed */
void titlebar_draw_text() {
    if (!g_runtime_ready.load())
        return;
    OverlayDrawGuard guard(g_overlay_draw_busy);
    if (!guard.owns)
        return;
    static bool announced = false;
    if (!announced) {
        announced = true;
        log_line("titlebar: draw loop active (status banner %s)",
                 kShowOverlayStatus ? "on" : "off");
    }

    const std::uint64_t count = g_overlay_rx_count.load();
    const bool have_data = count != 0;
    const bool stale = !have_data ||
        (titlebar_now_ms() - g_overlay_rx_ms.load()) > kOverlayStaleMs;
    if (count == g_overlay_applied_count && stale == g_overlay_hidden)
        return;

    titlebar_wire_t pkt;
    if (have_data) {
        pthread_mutex_lock(&g_overlay_mutex);
        pkt = g_overlay_packet;
        pthread_mutex_unlock(&g_overlay_mutex);
    } else {
        std::memset(&pkt, 0, sizeof(pkt));
        /* same layout and colour as titlebar's defaults, so the first real packet only
         * changes text instead of forcing the labels to be rebuilt */
        pkt.corner = TITLEBAR_CORNER_TL;
        pkt.rows = 3;
        pkt.font_size = 26;
        pkt.margin_x = 24.0f;
        pkt.margin_y = 24.0f;
        pkt.r = 0.95f; pkt.g = 0.95f; pkt.b = 0.95f; pkt.a = 1.0f;
    }

    /* with no fresh data show one status line instead of stale numbers */
    const char* banner = nullptr;
    const bool overlay_visible = g_titlebar_overlay_enabled &&
        g_config_overlay_enabled.load();
    if (overlay_visible && stale && kShowOverlayStatus) {
        banner = have_data ? "TitleBar: overlay data is stale"
                           : "TitleBar renderer ready - waiting for overlay";
    }

    if (!refresh_game_scene()) {
        static int skipped = 0;
        if (skipped++ < 5)
            log_line("titlebar: draw skipped - game scene unavailable");
        return;
    }
    MonoObject* root = get_root_widget();
    if (!root) {
        static int no_root = 0;
        if (no_root++ < 5)
            log_line("titlebar: draw skipped - root widget unavailable");
        return;
    }

    /* The bar style is a one-line layout whatever the horizontal setting says. */
    const std::uint8_t style = pkt.style;
    const bool bar = style == TITLEBAR_STYLE_BAR;
    const bool vertical_icon = style == TITLEBAR_STYLE_VERTICAL;
    const bool horizontal = bar || (pkt.flags & TITLEBAR_WIRE_FLAG_HORIZONTAL) != 0;
    const int corner = pkt.corner;
    const int rows = pkt.rows;
    const int requested_font = pkt.font_size;
    int font_px = requested_font;
    const std::uint8_t horizontal_gap_mode =
        pkt.flags & TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_MASK;
    const std::uint8_t horizontal_alignment_mode = bar
        ? static_cast<std::uint8_t>(TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT)
        : static_cast<std::uint8_t>(pkt.flags & TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_MASK);
    const float horizontal_gap_scale =
        horizontal_gap_mode == TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_SHORT ? 0.35f :
        horizontal_gap_mode == TITLEBAR_WIRE_FLAG_HORIZONTAL_GAP_LONG ? 1.15f : 0.72f;

    /* PUI root dimensions share the coordinate system used by our labels.
     * Use live values where exposed; retain a guarded legacy fallback otherwise. */
    float screen_width = 1920.0f;
    float screen_height = 1080.0f;
    static bool geometry_warning_logged = false;
    if (!read_widget_dimensions(root, &screen_width, &screen_height)) {
        screen_width = 1920.0f;
        screen_height = 1080.0f;
        if (!geometry_warning_logged) {
            log_line("titlebar: PUI root dimensions unavailable; using 1920x1080 fallback");
            geometry_warning_logged = true;
        }
    } else {
        geometry_warning_logged = false;
    }

    const float mx = pkt.margin_x < screen_width - 10.0f
        ? pkt.margin_x : screen_width - 10.0f;
    const float my = pkt.margin_y < screen_height - 10.0f
        ? pkt.margin_y : screen_height - 10.0f;

    /* Bottom anchoring reserves one line in horizontal mode. */
    const int layout_rows = (corner == TITLEBAR_CORNER_BL)
        ? (horizontal ? 1 : rows)
        : 0;
    /* Artwork: stacked layouts and the bar style (a square icon does not fit a plain one-line row). */
    const bool bg_on = pkt.background_opacity > 0 && style != TITLEBAR_STYLE_PLAIN;
    char icon_title[TITLEBAR_TITLE_ID_LEN]{};
    if ((!horizontal || bar) && pkt.title_id[0] && stage_icon(pkt.title_id))
        std::memcpy(icon_title, pkt.title_id, sizeof(icon_title));
    unsigned why = 0;
    if (!g_overlay_layout.valid) why |= 1u;
    if (g_overlay_layout.requested_font != requested_font) why |= 2u;
    if (g_overlay_layout.corner != corner) why |= 4u;
    if (g_overlay_layout.rows != layout_rows) why |= 8u;
    if (g_overlay_layout.mx != mx || g_overlay_layout.my != my) why |= 16u;
    if (g_overlay_layout.r != pkt.r || g_overlay_layout.g != pkt.g ||
        g_overlay_layout.b != pkt.b) why |= 64u;
    const bool want_shadow = (pkt.flags & TITLEBAR_WIRE_FLAG_TEXT_SHADOW) != 0;
    if (g_overlay_layout.shadow != want_shadow) why |= 128u;
    if (g_overlay_layout.horizontal != horizontal) why |= 256u;
    if (std::strcmp(g_overlay_layout.icon_title, icon_title) != 0) why |= 1024u;
    if (g_overlay_layout.bg_on != bg_on) why |= 2048u;
    if (g_overlay_layout.style != style) why |= 4096u;
    if (g_overlay_layout.screen_width != screen_width ||
        g_overlay_layout.screen_height != screen_height) why |= 512u;
    MonoObject* labels[TITLEBAR_ROWS]{};
    MonoObject* shadows[TITLEBAR_ROWS]{};
    if (!why) {
        for (int i = 0; i < TITLEBAR_ROWS; ++i) {
            labels[i] = managed_target(g_overlay_row_handle[i]);
            if (want_shadow) shadows[i] = managed_target(g_overlay_shadow_handle[i]);
            if (!labels[i] || (want_shadow && !shadows[i])) {
                why |= 32u;
                break;
            }
        }
    }
    const bool rebuild = why != 0;

    if (rebuild) {
        titlebar_blank_rows();
        for (auto& h : g_overlay_row_handle)
            remove_and_release_handle(root, h);
        for (auto& h : g_overlay_shadow_handle)
            remove_and_release_handle(root, h);
        remove_icon(root);
        retire_background(root);
        MonoObject* font = create_font(font_px);
        if (!font) {
            log_line("titlebar: UIFont create failed");
            return;
        }
        const float line_h = static_cast<float>(font_px) * 1.3f;
        float y0 = (corner == TITLEBAR_CORNER_BL)
            ? screen_height - my - line_h * static_cast<float>(layout_rows)
            : my;
        const float gap = static_cast<float>(font_px) * 0.6f;
        const float vgap = static_cast<float>(font_px) * 0.4f;
        float bar_y_used = 0.0f;
        float bar_h_used = 0.0f;
        if (bar) {
            /* Full-width strip flush with the top (or bottom) edge; text is centred in it. */
            const float bar_icon = icon_title[0] ? line_h * 1.5f : 0.0f;
            const float content_h = bar_icon > line_h ? bar_icon : line_h;
            bar_h_used = content_h + static_cast<float>(font_px);
            bar_y_used = (corner == TITLEBAR_CORNER_BL) ? screen_height - bar_h_used : 0.0f;
            y0 = bar_y_used + (bar_h_used - line_h) * 0.5f;
        }
        if (bg_on) {
            MonoObject* panel = create_background_panel(
                static_cast<float>(pkt.background_opacity) / 100.0f);
            if (panel && append_child(root, panel)) {
                if (replace_managed_handle(g_background_handle, panel))
                    g_background_state = BackgroundState{};
                else
                    (void)remove_child(root, panel);
            } else {
                static int bg_failures = 0;
                if (bg_failures++ < 3)
                    log_line("titlebar: background Panel could not be created; text only");
            }
        }
        float text_x = mx;
        float icon_px_used = 0.0f;
        float icon_y_used = 0.0f;
        if (icon_title[0]) {
            const float icon_px = bar ? line_h * 1.5f : line_h * static_cast<float>(TITLEBAR_ROWS);
            float icon_y;
            if (bar)
                icon_y = bar_y_used + (bar_h_used - icon_px) * 0.5f;
            else if (vertical_icon)   /* above the text: top corner, or just over a bottom-anchored block */
                icon_y = (corner == TITLEBAR_CORNER_BL) ? y0 - vgap - icon_px : my;
            else
                icon_y = (corner == TITLEBAR_CORNER_BL) ? screen_height - my - icon_px : my;
            MonoObject* icon = create_icon(mx, icon_y, icon_px, g_icon_uri);
            if (icon && append_child(root, icon)) {
                if (replace_managed_handle(g_icon_handle, icon)) {
                    if (vertical_icon) {
                        if (corner != TITLEBAR_CORNER_BL)
                            y0 = my + icon_px + vgap;   /* info goes below the icon */
                    } else {
                        text_x = mx + icon_px + gap;
                    }
                    icon_px_used = icon_px;
                    icon_y_used = icon_y;
                }
                else
                    (void)remove_child(root, icon);
            } else {
                log_line("titlebar: artwork widget could not be created");
            }
        }
        int created = 0;
        for (int i = 0; i < TITLEBAR_ROWS; ++i) {
            char id[32];
            std::snprintf(id, sizeof(id), "id_titlebar_row%d", i);
            if (want_shadow) {
                char shadow_id[40];
                std::snprintf(shadow_id, sizeof(shadow_id), "id_titlebar_shadow%d", i);
                MonoObject* shadow = create_label(
                    shadow_id, text_x + 1.5f, y0 + (horizontal ? 0.0f : line_h * static_cast<float>(i)) + 1.5f,
                    "", font, 0, 0.0f, 0.0f, 0.0f, 0.82f);
                if (shadow && append_child(root, shadow) &&
                    replace_managed_handle(g_overlay_shadow_handle[i], shadow)) {
                    shadows[i] = shadow;
                } else {
                    shadows[i] = nullptr;
                }
            }
            MonoObject* label = create_label(
                id, text_x, y0 + (horizontal ? 0.0f : line_h * static_cast<float>(i)), "", font, 0,
                pkt.r, pkt.g, pkt.b, pkt.a);
            if (label && append_child(root, label) &&
                replace_managed_handle(g_overlay_row_handle[i], label) &&
                (!want_shadow || shadows[i])) {
                labels[i] = label;
                ++created;
            } else {
                labels[i] = nullptr;
            }
        }
        ++g_row_rebuild_count;
        log_line("titlebar: rows built #%d why=0x%x created=%d/%d font=%d corner=%d rows=%d",
                 g_row_rebuild_count, why, created, TITLEBAR_ROWS, font_px, corner, rows);
        g_overlay_layout = OverlayLayout{
            font_px, requested_font, corner, layout_rows, mx, my,
            screen_width, screen_height, pkt.r, pkt.g, pkt.b,
            want_shadow, horizontal, created == TITLEBAR_ROWS};
        std::memcpy(g_overlay_layout.icon_title, icon_title, sizeof(icon_title));
        g_overlay_layout.bg_on = bg_on;
        g_overlay_layout.style = style;
        g_overlay_layout.bar_y = bar_y_used;
        g_overlay_layout.bar_h = bar_h_used;
        g_overlay_layout.text_x = text_x;
        g_overlay_layout.y0 = y0;
        g_overlay_layout.line_h = line_h;
        g_overlay_layout.icon_px = icon_px_used;
        g_overlay_layout.icon_y = icon_y_used;
    }
    set_icon_visible(overlay_visible && !stale);

    int applied = 0;
    MonoClass* label_class = mono_class_from_name_(
        g_pui_image, "Sce.PlayStation.PUI.UI2", "Label");
    const char* row_text[TITLEBAR_ROWS]{};
    float row_width[TITLEBAR_ROWS]{};
    int horizontal_items = 0;
    float horizontal_text_width = 0.0f;
    static bool width_warning_logged = false;

    /* FitWidthToText updates Label.Width when Text changes. Measure through
     * PUI instead of assuming every glyph is 0.62 em wide. */
    for (int i = 0; i < TITLEBAR_ROWS; ++i) {
        if (!labels[i])
            continue;
        const char* text = "";
        if (overlay_visible && banner)
            text = (i == 0) ? banner : "";
        else if (overlay_visible && !stale && i < rows)
            text = pkt.text[i];
        row_text[i] = text;

        if (want_shadow && shadows[i])
            (void)set_label_text(shadows[i], text);
        if (set_label_text(labels[i], text))
            ++applied;

        if ((horizontal || bg_on) && text[0]) {
            float measured = 0.0f;
            if (!read_float_property(label_class, labels[i], "Width", &measured) ||
                measured <= 0.0f) {
                measured = estimated_label_width(text, g_overlay_layout.font);
                if (!width_warning_logged) {
                    log_line("titlebar: PUI Label.Width unavailable; using guarded width estimate");
                    width_warning_logged = true;
                }
            }
            row_width[i] = measured;
            if (horizontal) {
                horizontal_text_width += measured;
                ++horizontal_items;
            }
        }
    }

    int effective_font = g_overlay_layout.font > 0
        ? g_overlay_layout.font : requested_font;
    if (horizontal && horizontal_items > 0) {
        const float current_gap_total =
            static_cast<float>(horizontal_items - 1) *
            static_cast<float>(effective_font) * horizontal_gap_scale;
        const float current_total = horizontal_text_width + current_gap_total;
        const float requested_total = current_total *
            static_cast<float>(requested_font) / static_cast<float>(effective_font);
        const float available_width = screen_width > 2.0f * mx
            ? screen_width - 2.0f * mx : 0.0f;
        int fitted_font = requested_font;
        if (requested_total > available_width && requested_total > 0.0f) {
            fitted_font = static_cast<int>(
                static_cast<float>(requested_font) * available_width / requested_total);
            if (fitted_font < 10)
                fitted_font = 10;
        }

        if (fitted_font != effective_font) {
            MonoObject* fit_font = create_font(fitted_font);
            if (fit_font && label_class) {
                bool font_applied = true;
                for (int i = 0; i < TITLEBAR_ROWS; ++i) {
                    if (labels[i] &&
                        !set_label_font(label_class, labels[i], fit_font))
                        font_applied = false;
                    if (want_shadow && shadows[i] &&
                        !set_label_font(label_class, shadows[i], fit_font))
                        font_applied = false;
                }
                if (font_applied) {
                    effective_font = fitted_font;
                    g_overlay_layout.font = effective_font;
                    horizontal_text_width = 0.0f;
                    for (int i = 0; i < TITLEBAR_ROWS; ++i) {
                        if (!labels[i] || !row_text[i] || !row_text[i][0])
                            continue;
                        (void)set_label_text(labels[i], row_text[i]);
                        float measured = 0.0f;
                        if (!read_float_property(
                                label_class, labels[i], "Width", &measured) ||
                            measured <= 0.0f) {
                            measured = estimated_label_width(
                                row_text[i], effective_font);
                        }
                        row_width[i] = measured;
                        horizontal_text_width += measured;
                    }
                } else {
                    log_line("titlebar: could not apply fitted font to every horizontal label");
                }
            } else {
                log_line("titlebar: fitted UIFont creation failed size=%d", fitted_font);
            }
        }
    }

    float bg_left = 0.0f;
    float bg_width = 0.0f;
    if (horizontal) {
        const float horizontal_gap =
            static_cast<float>(effective_font) * horizontal_gap_scale;
        const float horizontal_total_width = horizontal_text_width +
            static_cast<float>(horizontal_items > 0 ? horizontal_items - 1 : 0) *
                horizontal_gap;
        float horizontal_x = mx;
        if (horizontal_alignment_mode == TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_RIGHT) {
            horizontal_x = screen_width - mx - horizontal_total_width;
        } else if (horizontal_alignment_mode != TITLEBAR_WIRE_FLAG_HORIZONTAL_ALIGN_LEFT) {
            horizontal_x = (screen_width - horizontal_total_width) * 0.5f;
        }
        if (horizontal_x < mx)
            horizontal_x = mx;
        if (bar)
            horizontal_x = g_overlay_layout.text_x;   /* right after the icon */
        bg_left = horizontal_x;
        bg_width = horizontal_total_width;

        for (int i = 0; i < TITLEBAR_ROWS; ++i) {
            if (!labels[i])
                continue;
            if (label_class) {
                (void)set_property_direct(label_class, labels[i], "X", horizontal_x);
                if (want_shadow && shadows[i])
                    (void)set_property_direct(
                        label_class, shadows[i], "X", horizontal_x + 1.5f);
            }
            if (row_text[i] && row_text[i][0])
                horizontal_x += row_width[i] + horizontal_gap;
        }
    }

    /* Background panel: bounds come from the computed layout, not from PUI getters that may
     * lag behind the text just assigned. */
    if (MonoObject* panel = managed_target(g_background_handle)) {
        const bool show_bg = bg_on && overlay_visible && !stale;
        if (!overlay_visible)
            g_panel_max_width = 0.0f;
        float left = 0.0f, right = 0.0f, top = 0.0f, bottom = 0.0f;
        bool have = false;
        const float y0 = g_overlay_layout.y0;
        const float line_h = g_overlay_layout.line_h;
        if (horizontal) {
            if (horizontal_items > 0) {
                left = bg_left; right = bg_left + bg_width;
                top = y0; bottom = y0 + line_h;
                have = true;
            }
        } else {
            float widest = 0.0f;
            for (int i = 0; i < TITLEBAR_ROWS; ++i)
                if (labels[i] && row_text[i] && row_text[i][0] && row_width[i] > widest)
                    widest = row_width[i];
            if (widest > g_panel_max_width)
                g_panel_max_width = widest;
            if (g_panel_max_width > 0.0f) {
                left = mx;
                right = g_overlay_layout.text_x + g_panel_max_width;
                top = y0;
                bottom = y0 + line_h * static_cast<float>(rows);
                if (g_overlay_layout.icon_px > 0.0f && right < mx + g_overlay_layout.icon_px)
                    right = mx + g_overlay_layout.icon_px;   /* vertical style: icon wider than the text */
                if (g_overlay_layout.icon_px > 0.0f) {
                    if (g_overlay_layout.icon_y < top) top = g_overlay_layout.icon_y;
                    if (g_overlay_layout.icon_y + g_overlay_layout.icon_px > bottom)
                        bottom = g_overlay_layout.icon_y + g_overlay_layout.icon_px;
                }
                have = true;
            }
        }
        const float pad_x = static_cast<float>(effective_font) * 0.55f;
        const float pad_y = static_cast<float>(effective_font) * 0.35f;
        float px = 0.0f, py = 0.0f, pw = 1.0f, ph = 1.0f;
        if (show_bg && have && bar) {
            px = 0.0f;
            py = g_overlay_layout.bar_y;
            pw = screen_width;
            ph = g_overlay_layout.bar_h;
        } else if (show_bg && have) {
            px = left > pad_x ? left - pad_x : 0.0f;
            py = top > pad_y ? top - pad_y : 0.0f;
            const float pr = right + pad_x < screen_width ? right + pad_x : screen_width;
            const float pb = bottom + pad_y < screen_height ? bottom + pad_y : screen_height;
            pw = pr > px ? pr - px : 1.0f;
            ph = pb > py ? pb - py : 1.0f;
        }
        const bool ok = update_background(
            panel, show_bg && have, px, py, pw, ph,
            static_cast<float>(pkt.background_opacity) / 100.0f);
        static bool bg_warned = false;
        if (!ok && !bg_warned) {
            log_line("titlebar: background Panel properties unavailable; text overlay continues");
            bg_warned = true;
        }
    }

    static int logged = 0;
    if (logged++ < 5)
        log_line("titlebar: text applied rows=%d/%d count=%llu stale=%d banner=%d",
                 applied, TITLEBAR_ROWS, static_cast<unsigned long long>(count),
                 stale ? 1 : 0, banner ? 1 : 0);
    g_overlay_applied_count = count;
    g_overlay_hidden = stale;
}

struct pad_state_t {
    std::uint32_t buttons{};
    bool valid{};
};

bool pad_read(pad_state_t* s) {
    s->valid = false;
    static int retry_cooldown = 0;
    static int consecutive_read_failures = 0;

    if (g_pad_init_state != 1) {
        if (++retry_cooldown < 30) {
            return false;
        }
        retry_cooldown = 0;

        int user = -1;
        int rc = sceUserServiceGetForegroundUser(&user);
        if (rc < 0 || user == -1 || static_cast<std::uint32_t>(user) == 0xffffffffu) {
            return false;
        }

        int h = scePadOpen(user, 0, 0, nullptr);
        if (h < 0)
            h = scePadGetHandle(user, 0, 0);

        if (h >= 0) {
            g_pad_handle = h;
            g_pad_user = user;
            g_pad_init_state = 1;
            consecutive_read_failures = 0;
            log_line("pad init: user=0x%x handle OK = 0x%x", user, h);
        } else {
            static int fail_log_count = 0;
            if (++fail_log_count <= 5) {
                log_line("pad init retry: user=0x%x scePadOpen=0x%x", user, h);
            }
            return false;
        }
    }

    static int user_check_counter = 0;
    if (++user_check_counter > 120) {
        user_check_counter = 0;
        int fg_user = -1;
        if (sceUserServiceGetForegroundUser(&fg_user) == 0 &&
            fg_user != -1 && static_cast<std::uint32_t>(fg_user) != 0xffffffffu &&
            fg_user != g_pad_user) {
            log_line("pad: foreground user changed 0x%x -> 0x%x, reopening pad", g_pad_user, fg_user);
            if (g_pad_handle >= 0) {
                scePadClose(g_pad_handle);
            }
            g_pad_handle = -1;
            g_pad_init_state = 0;
            return false;
        }
    }

    unsigned char raw[256];
    std::memset(raw, 0, sizeof raw);
    int read_rc = scePadReadState(g_pad_handle, raw);
    if (read_rc < 0) {
        if (++consecutive_read_failures > 15) {
            log_line("pad: read failed rc=0x%x for 15 frames, resetting handle 0x%x",
                     read_rc, g_pad_handle);
            if (g_pad_handle >= 0) {
                scePadClose(g_pad_handle);
            }
            g_pad_handle = -1;
            g_pad_init_state = 0;
            consecutive_read_failures = 0;
        }
        return false;
    }
    consecutive_read_failures = 0;

    std::uint32_t buttons;
    std::int32_t connected;
    std::memcpy(&buttons, raw + 0x00, 4);
    std::memcpy(&connected, raw + 0x4c, 4);

    if ((buttons & 0x80000000u) || connected == 0) {
        s->buttons = 0;
        s->valid = true;
        return true;
    }

    s->buttons = buttons;
    s->valid = true;
    return true;
}

/* Read the physical touchpad-click bit from the existing ShellUI pad reader.
 * Three press edges in a 1.5-second window toggle only the game-information overlay.
 * visibility is controlled by the publisher while the renderer stays resident. */
void send_control_message(const char* msg, const char* what) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        log_line("input: %s; control socket failed errno=%d", what, errno);
        return;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(TITLEBAR_CONTROL_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const auto sent = sendto(fd, msg, std::strlen(msg), 0,
                             reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (sent != static_cast<ssize_t>(std::strlen(msg)))
        log_line("input: %s; control event send failed errno=%d", what, errno);
    else
        log_line("input: %s; control event queued", what);
    close(fd);
}

void process_titlebar_toggle_input() {
    /* A new controller (sequence restarted) undoes a previous touchpad hide or close. */
    if (g_controller_restarted.exchange(false)) {
        g_titlebar_overlay_enabled = true;
        g_touchpad_triple_click.reset();
        g_touchpad_hold.reset();
        g_overlay_applied_count = UINT64_MAX;
        log_line("input: new controller detected; overlay state reset");
    }

    const bool toggle_on = g_touchpad_toggle_enabled.load();
    const bool close_on = g_touchpad_close_enabled.load();
    if (!toggle_on && !close_on)
        return;
    pad_state_t p{};
    if (!pad_read(&p) || !p.valid)
        return;

    constexpr std::uint32_t kTouchpadClickBit = 0x100000u;
    const bool down = (p.buttons & kTouchpadClickBit) != 0;
    const std::uint64_t now = titlebar_now_ms();

    if (toggle_on && g_touchpad_triple_click.update(down, now)) {
        g_titlebar_overlay_enabled = !g_titlebar_overlay_enabled;
        g_overlay_applied_count = UINT64_MAX; /* force the next render pass to clear/redraw rows */
        if (g_titlebar_overlay_enabled)
            send_control_message("TCTL1:OVERLAY:ON", "triple touchpad click toggled overlay ON");
        else
            send_control_message("TCTL1:OVERLAY:OFF", "triple touchpad click toggled overlay OFF");
    }

    /* Holding the touchpad button for 3 s closes TitleBar: hide at once, then ask the
     * controller to publish its final hidden packets and exit. */
    if (close_on && g_touchpad_hold.update(down, now)) {
        g_titlebar_overlay_enabled = false;
        g_overlay_applied_count = UINT64_MAX;
        send_control_message("TCTL1:CLOSE", "touchpad held: closing TitleBar");
    }
}

void application_update_hook(MonoObject* instance) {
    /*
     * The controller resumes ShellUI right after patching, before this
     * renderer has consumed the hook acknowledgement and set g_runtime_ready.
     * Until then act as a transparent pass-through: touch no pad/UI state and
     * just run the original Application.Update.
     */
    if (!g_runtime_ready.load()) {
        if (g_application_update_original)
            g_application_update_original(instance);
        return;
    }

    process_titlebar_toggle_input();
    titlebar_draw_text();

    if (g_application_update_original)
        g_application_update_original(instance);
}

bool install_update_hook(MonoClass* application_class) {
    record_stage("hook_lookup");
    MonoMethod* update = application_class
        ? mono_class_get_method_from_name_(
              application_class,
              "Update",
              0)
        : nullptr;
    record_stage("hook_compile");
    auto* address = update
        ? static_cast<std::uint8_t*>(mono_compile_method_(update))
        : nullptr;
    if (!address) {
        log_line("Application.Update compile failed");
        return false;
    }

    record_stage("hook_read_start");
    std::array<std::uint8_t, kAtomicPatchSize> expected{};
    if (!probe_hook_bytes(address, expected)) {
        return false;
    }
    record_stage("hook_read_ok");

    static constexpr std::uint8_t kAbsoluteJumpPrefix[6] = {
        0xff, 0x25, 0x00, 0x00, 0x00, 0x00,
    };

    const bool eta_chain =
        std::memcmp(
            expected.data(),
            kAbsoluteJumpPrefix,
            sizeof(kAbsoluteJumpPrefix)) == 0;

    record_stage("hook_prepare");
    std::size_t displaced_size = kAbsoluteJumpSize;
    application_update_t original_call = nullptr;

    if (eta_chain) {
        std::uint64_t previous_destination = 0;
        std::memcpy(
            &previous_destination,
            expected.data() + sizeof(kAbsoluteJumpPrefix),
            sizeof(previous_destination));

        if (previous_destination ==
            reinterpret_cast<std::uint64_t>(&application_update_hook)) {
            if (g_application_update_original &&
                g_hook_install_confirmed) {
                log_line(
                    "Application.Update hook already online method=%p",
                    static_cast<void*>(address));
                return true;
            }
            log_line(
                "Application.Update belongs to another resident renderer "
                "method=%p",
                static_cast<void*>(address));
            return false;
        }

        if (previous_destination < 0x10000ULL ||
            previous_destination >= 0x0000800000000000ULL ||
            previous_destination == reinterpret_cast<std::uint64_t>(address)) {
            log_line(
                "Application.Update etaHEN destination invalid method=%p "
                "destination=%p",
                static_cast<void*>(address),
                reinterpret_cast<void*>(previous_destination));
            return false;
        }

        original_call = reinterpret_cast<application_update_t>(
            previous_destination);
    } else {
        displaced_size = native_patch_length(expected.data());
        if (displaced_size == 0) {
            log_line(
                "Application.Update native prologue rejected "
                "method=%p bytes="
                "%02x%02x%02x%02x%02x%02x%02x%02x"
                "%02x%02x%02x%02x%02x%02x%02x%02x",
                static_cast<void*>(address),
                expected[0], expected[1], expected[2], expected[3],
                expected[4], expected[5], expected[6], expected[7],
                expected[8], expected[9], expected[10], expected[11],
                expected[12], expected[13], expected[14], expected[15]);
            return false;
        }

        record_stage("hook_trampoline");
        if (!prepare_trampoline(
                expected.data(),
                displaced_size,
                address + displaced_size)) {
            log_line(
                "Application.Update trampoline prepare failed method=%p "
                "mode=native-stopped-mdbg displaced=%zu",
                static_cast<void*>(address),
                displaced_size);
            return false;
        }
        original_call = reinterpret_cast<application_update_t>(
            &titlebar_update_trampoline);
    }

    std::array<std::uint8_t, kAtomicPatchSize> desired = expected;
    encode_absolute_jump(
        desired.data(),
        reinterpret_cast<const void*>(&application_update_hook));
    for (std::size_t i = kAbsoluteJumpSize;
         i < displaced_size;
         ++i) {
        desired[i] = 0x90;
    }

    g_application_update_original = original_call;

    std::uint64_t nonce = 0;
    record_stage("hook_request");
    if (!publish_hook_request(
            address,
            expected,
            desired,
            displaced_size,
            original_call,
            nonce)) {
        log_line(
            "Application.Update request publish failed method=%p",
            static_cast<void*>(address));
        return false;
    }

    log_line(
        "Application.Update request ready mode=%s method=%p hook=%p "
        "original=%p displaced=%zu nonce=0x%llx",
        eta_chain ? "etahen-stopped-chain" : "native-stopped-mdbg",
        static_cast<void*>(address),
        reinterpret_cast<void*>(&application_update_hook),
        reinterpret_cast<void*>(original_call),
        displaced_size,
        static_cast<unsigned long long>(nonce));

    ShellUiHookAck ack{};
    record_stage("hook_ack_wait");
    if (!wait_for_native_hook_ack(getpid(), nonce, ack)) {
        log_line(
            "Application.Update request timeout method=%p "
            "nonce=0x%llx",
            static_cast<void*>(address),
            static_cast<unsigned long long>(nonce));
        return false;
    }

    if (ack.status != static_cast<std::int32_t>(
            ShellUiHookStatus::Success) ||
        ack.phase != static_cast<std::uint8_t>(ShellUiHookAckPhase::Patch) ||
        ack.verified == 0 || ack.detached == 0 ||
        ack.auth_restored == 0) {
        log_line(
            "Application.Update request failed method=%p "
            "status=%d read_rc=%d write_rc=%d verified=%u "
            "restored=%u detached=%u auth_restored=%u",
            static_cast<void*>(address),
            ack.status,
            ack.read_rc,
            ack.write_rc,
            static_cast<unsigned>(ack.verified),
            static_cast<unsigned>(ack.restored),
            static_cast<unsigned>(ack.detached),
            static_cast<unsigned>(ack.auth_restored));
        return false;
    }

    log_line(
        "Application.Update hook online method=%p "
        "mode=%s original=%p hook=%p "
        "displaced=%zu stopped_patch=1 verified=1",
        static_cast<void*>(address),
        eta_chain ? "etahen-stopped-chain" : "native-stopped-mdbg",
        reinterpret_cast<void*>(original_call),
        reinterpret_cast<void*>(&application_update_hook),
        displaced_size);
    g_hook_install_confirmed = true;
    record_stage("hook_confirmed");
    return true;
}

}

bool initialize_runtime() {
    if (g_runtime_ready.load())
        return true;

    if (g_hook_attempted)
        return false;

    record_stage("mono_root_call");
    g_domain = mono_get_root_domain_();
    if (!g_domain) {
        log_line("root domain failed");
        return false;
    }
    mono_thread_attach_(g_domain);

    record_stage("mono_attached");

    g_pui_image = open_image(kPuiDll);
    MonoImage* app_system = open_image(kAppSystemDll);
    if (!g_pui_image || !app_system) {
        log_line("managed image open failed pui=%p app=%p",
                 static_cast<void*>(g_pui_image),
                 static_cast<void*>(app_system));
        return false;
    }

    record_stage("managed_images_ready");

    MonoClass* layer_manager = mono_class_from_name_(
        app_system,
        "Sce.Vsh.ShellUI.AppSystem",
        "LayerManager");
    g_find_scene_method = layer_manager
        ? mono_class_get_method_from_name_(
              layer_manager,
              "FindContainerSceneByPath",
              1)
        : nullptr;
    if (!g_find_scene_method) {
        log_line("FindContainerSceneByPath unavailable");
        return false;
    }

    if (!refresh_game_scene()) {
        log_line("Game ContainerScene unavailable at startup; overlay armed and waiting for a game to open");
    }

    record_stage("scene_ready");

    g_hook_attempted = true;
    MonoClass* application_class = mono_class_from_name_(
        g_pui_image,
        "Sce.PlayStation.PUI",
        "Application");
    record_stage("hook_setup");
    if (application_class && install_update_hook(application_class)) {
        g_background_render_mode = false;
        log_line("renderer backend selected mode=application-update-hook");
    } else {
        log_line("Application.Update hook failed or unavailable, falling back to legacy-guard");
        const MainThreadGuardResult guard = install_main_thread_guard();
        if (guard == MainThreadGuardResult::Installed) {
            g_background_render_mode = true;
            log_line(
                "renderer backend selected mode=legacy-background-pui "
                "Application.Update=untouched");
        } else {
            log_line(
                "renderer backend selection failed; fail-closed without "
                "Application.Update write");
            return false;
        }
    }

    g_runtime_ready.store(true);
    log_line(
        "runtime ready pid=%d scene_handle=%u gc_mode=pinned backend=%s",
        getpid(),
        g_game_scene_handle,
        g_background_render_mode
            ? "legacy-background-pui"
            : "application-update-hook");
    return true;
}

bool initialize_receiver() {
    if (g_receiver_fd >= 0)
        return true;

    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        log_line("receiver socket failed");
        return false;
    }

    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    timeval receive_timeout{};
    receive_timeout.tv_sec = 0;
    receive_timeout.tv_usec = 33000;
    if (setsockopt(
            fd,
            SOL_SOCKET,
            SO_RCVTIMEO,
            &receive_timeout,
            sizeof(receive_timeout)) < 0) {
        log_line("receiver timeout setup failed");
        close(fd);
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(TITLEBAR_WIRE_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(
            fd,
            reinterpret_cast<sockaddr*>(&addr),
            sizeof(addr)) < 0) {
        log_line("receiver bind failed port=%u", TITLEBAR_WIRE_PORT);
        close(fd);
        return false;
    }

    g_receiver_fd = fd;
    log_line(
        "receiver ready port=%u mode=persistent-main-thread "
        "timeout_ms=2000 stale=1",
        TITLEBAR_WIRE_PORT);
    return true;
}

[[noreturn]] void run_receiver_loop() {
    for (;;) {
        /* Keep the receive buffer aligned with the wire struct. The extra byte
         * lets the exact-size validator reject oversized datagrams as well. */
        unsigned char buf[sizeof(titlebar_wire_t) + 1U];
        const long n = static_cast<long>(recv(g_receiver_fd, buf, sizeof(buf), 0));
        if (n > 0)
            titlebar_ingest(buf, n);

        if (g_background_render_mode) {
            process_titlebar_toggle_input();
            titlebar_draw_text();
        }
    }
}

}
