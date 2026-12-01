#include "frames.hpp"
#include "protocol.hpp"
#include <windows.h>
#include <sddl.h>
#include <objbase.h>
#include <array>
#include <atomic>
#include <cstring>
#include <stdexcept>
#include <system_error>

namespace cst {
using namespace protocol;
namespace {
struct Close { void operator()(void* h) const { CloseHandle(h); } };
struct Unmap { void operator()(void* p) const { UnmapViewOfFile(p); } };
struct LocalFreeDeleter { void operator()(void* p) const { LocalFree(p); } };
using Handle = std::unique_ptr<void, Close>;
using View = std::unique_ptr<Ring, Unmap>;
[[noreturn]] void fail(const char* what) {
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), what);
}
std::wstring logonSid() {
    HANDLE raw{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw)) fail("OpenProcessToken");
    Handle token(raw);
    DWORD bytes{};
    GetTokenInformation(token.get(), TokenLogonSid, nullptr, 0, &bytes);
    std::vector<BYTE> storage(bytes);
    if (!GetTokenInformation(token.get(), TokenLogonSid, storage.data(), bytes, &bytes)) fail("GetTokenInformation");
    auto* groups = reinterpret_cast<TOKEN_GROUPS*>(storage.data());
    if (groups->GroupCount != 1) throw std::runtime_error("No unique Windows logon SID");
    PWSTR value{};
    if (!ConvertSidToStringSidW(groups->Groups[0].Sid, &value)) fail("ConvertSidToStringSid");
    std::unique_ptr<void, LocalFreeDeleter> guard(value);
    return value;
}
struct LogonSecurity {
    std::unique_ptr<void, LocalFreeDeleter> descriptor;
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE};
    LogonSecurity() {
        PSECURITY_DESCRIPTOR raw{};
        const auto dacl = L"D:P(A;;GA;;;" + logonSid() + L")";
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(dacl.c_str(), SDDL_REVISION_1, &raw, nullptr))
            fail("IPC permissions");
        descriptor.reset(raw);
        attributes.lpSecurityDescriptor = raw;
    }
};
struct Objects {
    std::wstring base;
    Handle mapping;
    View view;
    std::array<Handle, Slots> locks;
    explicit Objects(const std::wstring& channel) : base(objectPrefix(channel)) {}
    std::wstring lockName(unsigned i) const { return base + L".Slot" + std::to_wstring(i); }
};
struct Unlock { HANDLE mutex; ~Unlock() { ReleaseMutex(mutex); } };
bool acquired(DWORD result) { return result == WAIT_OBJECT_0 || result == WAIT_ABANDONED; }
}
std::wstring protocol::objectPrefix(const std::wstring& channel) {
    return L"Local\\CamSubjectTracker.1." + logonSid() + L"." + channel;
}
struct Publisher::State : Objects {
    Handle lease;
    std::uint64_t epoch{}, sequence{};
    explicit State(const std::wstring& channel) : Objects(channel) {
        LogonSecurity security;
        // Only the producer holds a lease handle. A crash closes it in the kernel.
        lease.reset(CreateMutexW(&security.attributes, FALSE, (base + L".Producer").c_str()));
        if (!lease) fail("Create producer lease");
        if (GetLastError() == ERROR_ALREADY_EXISTS) throw std::runtime_error("Another test-pattern publisher is running");
        mapping.reset(CreateFileMappingW(INVALID_HANDLE_VALUE, &security.attributes, PAGE_READWRITE, 0,
                                         sizeof(Ring), (base + L".Frames").c_str()));
        if (!mapping) fail("Create frame mapping");
        view.reset(static_cast<Ring*>(MapViewOfFile(mapping.get(), FILE_MAP_WRITE, 0, 0, sizeof(Ring))));
        if (!view) fail("Map frame ring");
        InterlockedExchange64(&view->latest, 0);
        for (unsigned i = 0; i < Slots; ++i) {
            locks[i].reset(CreateMutexW(&security.attributes, FALSE, lockName(i).c_str()));
            if (!locks[i]) fail("Create slot mutex");
        }
        GUID id{};
        if (FAILED(CoCreateGuid(&id))) throw std::runtime_error("Cannot generate producer epoch");
        std::memcpy(&epoch, &id, sizeof(epoch));
    }
    ~State() { if (view) InterlockedExchange64(&view->latest, 0); }
};
struct Reader::State : Objects {
    using Objects::Objects;
    ULONGLONG retryAt{};
    bool connect() {
        if (view) return true;
        auto now = GetTickCount64();
        if (now < retryAt) return false;
        retryAt = now + 200;
        mapping.reset(OpenFileMappingW(FILE_MAP_READ, FALSE, (base + L".Frames").c_str()));
        if (!mapping) return false;
        for (unsigned i = 0; i < Slots; ++i) {
            locks[i].reset(OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, lockName(i).c_str()));
            if (!locks[i]) return false;
        }
        view.reset(static_cast<Ring*>(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, sizeof(Ring))));
        return view != nullptr;
    }
};
Publisher::Publisher(const std::wstring& channel) : s(std::make_unique<State>(channel)) {}
Publisher::~Publisher() = default;
bool Publisher::publish(std::span<const Pixel> pixels) {
    if (pixels.size() != Pixels) return false;
    auto next = s->sequence + 1;
    unsigned i = static_cast<unsigned>(next % Slots);
    if (!acquired(WaitForSingleObject(s->locks[i].get(), 0))) return false;
    Unlock release{s->locks[i].get()};
    auto& slot = s->view->slots[i];
    slot.magic = 0;
    slot.version = Version;
    slot.width = Width; slot.height = Height; slot.stride = Width * 4;
    slot.bitCount = 32; slot.bytes = FrameBytes; slot.producerPid = GetCurrentProcessId();
    std::memcpy(slot.image, pixels.data(), FrameBytes);
    slot.info = {s->epoch, next, GetTickCount64()};
    slot.magic = Magic;
    InterlockedExchange64(&s->view->latest, static_cast<LONG64>(next));
    s->sequence = next;
    return true;
}
Reader::Reader(const std::wstring& channel) : s(std::make_unique<State>(channel)) {}
Reader::~Reader() = default;
ReadResult Reader::read(std::span<Pixel> pixels, FrameInfo& info) {
    if (pixels.size() != Pixels || !s->connect()) return ReadResult::unavailable;
    // On Windows x64 an aligned 64-bit acquire load needs no write access to the mapping.
    const auto latest = std::atomic_ref<LONG64>(s->view->latest).load(std::memory_order_acquire);
    if (latest <= 0) return ReadResult::unavailable;
    const unsigned i = static_cast<unsigned>(latest % Slots);
    auto result = WaitForSingleObject(s->locks[i].get(), 2);
    if (result == WAIT_TIMEOUT) return ReadResult::busy;
    if (!acquired(result)) return ReadResult::unavailable;
    Unlock release{s->locks[i].get()};
    const auto& slot = s->view->slots[i];
    auto now = GetTickCount64();
    if (slot.magic != Magic || slot.version != Version || slot.width != Width || slot.height != Height ||
        slot.stride != Width * 4 || slot.bitCount != 32 || slot.bytes != FrameBytes ||
        slot.info.sequence != static_cast<std::uint64_t>(latest) || slot.info.tick > now ||
        now - slot.info.tick > FreshMs) return ReadResult::unavailable;
    std::memcpy(pixels.data(), slot.image, FrameBytes);
    info = slot.info;
    return ReadResult::live;
}
ProgramFrames::ProgramFrames(const std::wstring& channel) : reader_(channel), last_(Pixels) {}
void ProgramFrames::copyTo(std::span<Pixel> pixels) {
    if (pixels.size() != Pixels) return;
    if (reader_.read(pixels, info_) == ReadResult::live) {
        std::memcpy(last_.data(), pixels.data(), FrameBytes);
        hasFrame_ = true;
        return;
    }
    const auto now=GetTickCount64();
    if (hasFrame_ && now - info_.tick <= FreshMs) {
        std::memcpy(pixels.data(), last_.data(), FrameBytes);
    } else {
        hasFrame_ = false;
        standby(pixels);
    }
}

struct ConsumerActivity::State {
    std::wstring name;
    Role role;
    Handle mapping;
    std::unique_ptr<LONG64, Unmap> tick;

    State(const std::wstring& channel, Role role)
        : name(objectPrefix(channel) + L".ConsumerActivity"), role(role) {
        if (role == Role::Report) {
            LogonSecurity security;
            mapping.reset(CreateFileMappingW(INVALID_HANDLE_VALUE, &security.attributes, PAGE_READWRITE,
                                             0, sizeof(LONG64), name.c_str()));
            if (mapping) tick.reset(static_cast<LONG64*>(MapViewOfFile(mapping.get(), FILE_MAP_WRITE, 0, 0, sizeof(LONG64))));
        }
    }

    void watch() {
        mapping.reset(OpenFileMappingW(FILE_MAP_READ, FALSE, name.c_str()));
        if (mapping) tick.reset(static_cast<LONG64*>(MapViewOfFile(mapping.get(), FILE_MAP_READ, 0, 0, sizeof(LONG64))));
    }
};
ConsumerActivity::ConsumerActivity(const std::wstring& channel, Role role) : s(std::make_unique<State>(channel, role)) {}
ConsumerActivity::~ConsumerActivity() = default;
bool ConsumerActivity::connected() {
    if (!s->tick && s->role == Role::Watch) s->watch();
    if (!s->tick) return false;
    const auto tick = std::atomic_ref<LONG64>(*s->tick).load(std::memory_order_acquire);
    const auto now = GetTickCount64();
    return tick > 0 && now - static_cast<ULONGLONG>(tick) <= 500;
}
void ConsumerActivity::reportFrame() {
    if (s->tick && s->role == Role::Report) InterlockedExchange64(s->tick.get(), GetTickCount64());
}
}
