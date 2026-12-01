#include "frames.hpp"
#include "identity.hpp"
#include "protocol.hpp"
#include <windows.h>
#include <dshow.h>
#include <wrl/client.h>
#include <atomic>
#include <array>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr, const char* action) {
    if (SUCCEEDED(hr)) return;
    std::ostringstream msg; msg << action << " (HRESULT 0x" << std::hex << static_cast<unsigned>(hr) << ")";
    throw std::runtime_error(msg.str());
}
struct Com {
    Com() { check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "COM startup"); }
    ~Com() { CoUninitialize(); }
};
template<class T> ComPtr<T> make(REFCLSID id) {
    ComPtr<T> value;
    check(CoCreateInstance(id, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&value)), "Create COM object");
    return value;
}
std::filesystem::path sibling(const wchar_t* filename) {
    wchar_t path[32768]{};
    if (!GetModuleFileNameW(nullptr, path, ARRAYSIZE(path))) throw std::runtime_error("Missing application path");
    return std::filesystem::path(path).parent_path() / filename;
}
ComPtr<IBaseFilter> registeredFilter() {
    auto devices = make<ICreateDevEnum>(CLSID_SystemDeviceEnum);
    ComPtr<IEnumMoniker> list;
    HRESULT hr = devices->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &list, 0);
    check(hr, "Enumerate video capture category");
    if (!list) return {};
    ComPtr<IMoniker> item;
    while (list->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        ComPtr<IPropertyBag> bag;
        if (FAILED(item->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&bag)))) continue;
        VARIANT name{}; VariantInit(&name);
        bool match = SUCCEEDED(bag->Read(L"FriendlyName", &name, nullptr)) &&
            name.vt == VT_BSTR && std::wstring_view(name.bstrVal) == CameraName;
        VariantClear(&name);
        if (!match) continue;
        ComPtr<IBaseFilter> result;
        check(item->BindToObject(nullptr, nullptr, IID_PPV_ARGS(&result)), "Bind registered camera");
        CLSID cls{}; check(result->GetClassID(&cls), "Read camera class ID");
        if (cls != CameraId) throw std::runtime_error("Unexpected class ID for camera name");
        return result;
    }
    return {};
}
ComPtr<IBaseFilter> localFilter(HMODULE dll) {
    using GetFactory = HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, LPVOID*);
    auto factoryFn = reinterpret_cast<GetFactory>(GetProcAddress(dll, "DllGetClassObject"));
    if (!factoryFn) throw std::runtime_error("Filter class factory missing");
    ComPtr<IClassFactory> factory;
    check(factoryFn(CameraId, IID_PPV_ARGS(&factory)), "Get filter class factory");
    ComPtr<IBaseFilter> filter;
    check(factory->CreateInstance(nullptr, IID_PPV_ARGS(&filter)), "Create local filter");
    return filter;
}
// The SDK no longer ships qedit.h. These are the two system Sample Grabber
// interface ABIs. The probe uses them only as an independent DirectShow sink.
struct __declspec(uuid("0579154A-2B53-4994-B0D0-E773148EFF85")) GrabCallback : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SampleCB(double, IMediaSample*) = 0;
    virtual HRESULT STDMETHODCALLTYPE BufferCB(double, BYTE*, long) = 0;
};
struct __declspec(uuid("6B652FFF-11FE-4FCE-92AD-0266B5D7C78F")) Grabber : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetOneShot(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMediaType(const AM_MEDIA_TYPE*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetConnectedMediaType(AM_MEDIA_TYPE*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBufferSamples(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentBuffer(long*, long*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSample(IMediaSample**) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCallback(GrabCallback*, long) = 0;
};
constexpr GUID GrabId{0xc1f400a0,0x3f08,0x11d3,{0x9f,0x0b,0,0x60,0x08,0x03,0x9e,0x37}};
constexpr GUID NullId{0xc1f400a4,0x3f08,0x11d3,{0x9f,0x0b,0,0x60,0x08,0x03,0x9e,0x37}};
struct Samples final : GrabCallback {
    std::atomic<unsigned> standby{}, live{}, errors{};
    REFERENCE_TIME lastEnd{-1};
    STDMETHODIMP QueryInterface(REFIID id, void** obj) override {
        if (!obj) return E_POINTER;
        *obj = nullptr;
        if (id != IID_IUnknown && id != __uuidof(GrabCallback)) return E_NOINTERFACE;
        *obj = this; AddRef(); return S_OK;
    }
    // Stack lifetime extends past graph shutdown and all COM references.
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP BufferCB(double, BYTE*, long) override { return E_NOTIMPL; }
    STDMETHODIMP SampleCB(double, IMediaSample* sample) override {
        BYTE* bytes{}; REFERENCE_TIME begin{}, end{};
        if (sample->GetActualDataLength() != cst::FrameBytes || FAILED(sample->GetPointer(&bytes)) || !bytes ||
            sample->GetTime(&begin, &end) != S_OK || begin < lastEnd || end <= begin) { ++errors; return S_OK; }
        lastEnd = end;
        const auto* p = reinterpret_cast<const cst::Pixel*>(bytes);
        if (p[cst::Pixels-1] == cst::StandbyColor) ++standby;
        else if (p[cst::Pixels-1] == 0xff303638) ++live;
        else ++errors;
        return S_OK;
    }
};
struct Child {
    PROCESS_INFORMATION pi{};
    ~Child() { stop(); }
    void start(const std::wstring& channel) {
        auto program = sibling(L"test_frame_producer.exe");
        std::wstring command = L"\"" + program.wstring() + L"\" " + channel;
        STARTUPINFOW startup{}; startup.cb = sizeof(startup);
        if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, nullptr, &startup, &pi)) throw std::runtime_error("Cannot start test publisher");
    }
    void stop() {
        if (!pi.hProcess) return;
        TerminateProcess(pi.hProcess, 0);
        WaitForSingleObject(pi.hProcess, 3000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess); pi = {};
    }
};
void awaitFrames(const std::atomic<unsigned>& count, const char* phase) {
    const unsigned before = count.load();
    auto timeout = GetTickCount64() + 5000;
    while (count.load() < before + 5) {
        if (GetTickCount64() > timeout) throw std::runtime_error(std::string("Timed out receiving ") + phase);
        Sleep(20);
    }
}
struct LockedSlots {
    explicit LockedSlots(const std::wstring& channel) {
        const auto base = cst::protocol::objectPrefix(channel);
        for (unsigned i = 0; i < slots.size(); ++i) {
            slots[i] = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE,
                                  (base + L".Slot" + std::to_wstring(i)).c_str());
            if (!slots[i]) { close(); throw std::runtime_error("Cannot open test frame slot"); }
        }
        const auto result = WaitForMultipleObjects(static_cast<DWORD>(slots.size()), slots.data(), TRUE, 500);
        if (result != WAIT_OBJECT_0 && !(result >= WAIT_ABANDONED_0 && result < WAIT_ABANDONED_0 + slots.size())) {
            close(); throw std::runtime_error("Cannot hold test frame slots");
        }
    }
    ~LockedSlots() {
        for (auto slot : slots) ReleaseMutex(slot);
        close();
    }
    LockedSlots(const LockedSlots&) = delete;
    LockedSlots& operator=(const LockedSlots&) = delete;
private:
    std::array<HANDLE,cst::protocol::Slots> slots{};
    void close() { for (auto slot : slots) if (slot) CloseHandle(slot); }
};
void runGraph(IBaseFilter* source, bool simulate, const std::wstring& channel) {
    Samples samples;
    auto graph = make<IGraphBuilder>(CLSID_FilterGraph);
    auto builder = make<ICaptureGraphBuilder2>(CLSID_CaptureGraphBuilder2);
    check(builder->SetFiltergraph(graph.Get()), "Set capture graph");
    auto tap = make<IBaseFilter>(GrabId), sink = make<IBaseFilter>(NullId);
    check(graph->AddFilter(source, CameraName), "Add source");
    check(graph->AddFilter(tap.Get(), L"Probe"), "Add sample grabber");
    check(graph->AddFilter(sink.Get(), L"Sink"), "Add renderer");
    ComPtr<IAMStreamConfig> config;
    check(builder->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, source, IID_PPV_ARGS(&config)), "Find capture capabilities");
    int formats{}, size{};
    check(config->GetNumberOfCapabilities(&formats, &size), "Get capture capability count");
    if (formats != 1 || size != sizeof(VIDEO_STREAM_CONFIG_CAPS)) throw std::runtime_error("Unexpected capture capabilities");
    VIDEO_STREAM_CONFIG_CAPS caps{};
    AM_MEDIA_TYPE* unsupported{};
    if (config->GetStreamCaps(1, &unsupported, reinterpret_cast<BYTE*>(&caps)) != S_FALSE || unsupported)
        throw std::runtime_error("Unexpected second capture mode");
    AM_MEDIA_TYPE* fmt{}; check(config->GetStreamCaps(0, &fmt, reinterpret_cast<BYTE*>(&caps)), "Get capture mode");
    bool valid = fmt && fmt->formattype == FORMAT_VideoInfo && fmt->cbFormat >= sizeof(VIDEOINFOHEADER) &&
        fmt->subtype == MEDIASUBTYPE_RGB32 && fmt->lSampleSize == cst::FrameBytes;
    if (valid) {
        auto* v = reinterpret_cast<VIDEOINFOHEADER*>(fmt->pbFormat);
        valid = v->bmiHeader.biWidth == cst::Width && v->bmiHeader.biHeight == cst::Height &&
                v->AvgTimePerFrame == 10000000 / cst::Fps && SUCCEEDED(config->SetFormat(fmt));
        v->bmiHeader.biWidth--;
        valid = valid && FAILED(config->SetFormat(fmt));
    }
    if (fmt) { CoTaskMemFree(fmt->pbFormat); if (fmt->pUnk) fmt->pUnk->Release(); CoTaskMemFree(fmt); }
    if (!valid) throw std::runtime_error("Camera format negotiation failed");
    ComPtr<Grabber> grab; check(tap.As(&grab), "Sample Grabber interface");
    check(grab->SetCallback(&samples, 0), "Attach sample callback");
    check(builder->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, source, tap.Get(), sink.Get()), "Connect graph");
    ComPtr<IMediaControl> control; check(graph.As(&control), "Graph control");
    std::unique_ptr<cst::ConsumerActivity> activity;
    if (simulate) {
        activity = std::make_unique<cst::ConsumerActivity>(channel, cst::ConsumerActivity::Role::Watch);
        if (activity->connected()) throw std::runtime_error("Idle capture graph reported active");
    }
    check(control->Run(), "Run graph");
    try {
        if (simulate) {
            awaitFrames(samples.standby, "initial standby");
            if (!activity->connected()) throw std::runtime_error("Active DirectShow graph was not detected");
            Child child; child.start(channel);
            awaitFrames(samples.live, "test pattern");
            const auto before = samples.standby.load();
            {
                LockedSlots blocked(channel);
                awaitFrames(samples.live, "uninterrupted video while frame slots are busy");
            }
            if (samples.standby != before) throw std::runtime_error("Live video flashed standby during slot contention");
            child.stop();
            awaitFrames(samples.standby, "standby after process termination");
            child.start(channel); awaitFrames(samples.live, "replacement publisher");
        } else {
            auto deadline = GetTickCount64() + 5000;
            while (samples.live + samples.standby < 15 && GetTickCount64() < deadline) Sleep(20);
        }
    } catch (...) { control->Stop(); throw; }
    check(control->Stop(), "Stop graph");
    if (activity) {
        const auto deadline = GetTickCount64() + 1000;
        while (activity->connected() && GetTickCount64() < deadline) Sleep(25);
        if (activity->connected()) throw std::runtime_error("Stopped capture graph still reported active");
    }
    if (samples.errors || samples.live + samples.standby < 10) throw std::runtime_error("Invalid or missing video samples");
    std::cout << "{\"format\":\"RGB32 1920x1080 30fps\",\"liveFrames\":" << samples.live
              << ",\"standbyFrames\":" << samples.standby << ",\"sampleErrors\":" << samples.errors << "}\n";
}
}
int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 3 && std::wstring_view(argv[1]) == L"--output-connected") {
            cst::ConsumerActivity activity(argv[2], cst::ConsumerActivity::Role::Watch);
            return activity.connected() ? 0 : 1;
        }
        if (argc == 3 && std::wstring_view(argv[1]) == L"--hold-slots") {
            LockedSlots blocked(argv[2]);
            std::cout << "Frame slots locked" << std::endl;
            Sleep(240);
            return 0;
        }
        Com com;
        if (argc != 2) throw std::runtime_error("Usage: virtual_cam_probe --registered | --absent | --self-test | --hold-slots channel | --output-connected channel");
        const std::wstring mode(argv[1]);
        if (mode == L"--self-test") {
            std::wstring channel = L"Probe." + std::to_wstring(GetCurrentProcessId());
            SetEnvironmentVariableW(L"CST_PROBE_CHANNEL", channel.c_str());
            HMODULE dll = LoadLibraryW(sibling(L"CamSubjectCamera.dll").c_str());
            if (!dll) throw std::runtime_error("Cannot load adjacent camera DLL");
            runGraph(localFilter(dll).Get(), true, channel);
            FreeLibrary(dll);
        } else {
            if (mode != L"--absent" && mode != L"--registered") throw std::runtime_error("Unknown probe mode");
            auto filter = registeredFilter();
            if (mode == L"--absent") return filter ? 1 : 0;
            if (!filter) throw std::runtime_error("Cam Subject Tracker Camera missing from video capture category");
            runGraph(filter.Get(), false, {});
        }
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
