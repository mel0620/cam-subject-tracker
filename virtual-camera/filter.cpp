#include "frames.hpp"
#include <algorithm>
#include <chrono>
#include <new>
#include <thread>
#include <windows.h>
#include <dshow.h>
#include <streams.h>
#include <ks.h>
#include "identity.hpp"

namespace {
constexpr REFERENCE_TIME Interval = 10000000 / cst::Fps;
HRESULT videoType(CMediaType& media) {
    media.InitMediaType();
    media.SetType(&MEDIATYPE_Video);
    media.SetSubtype(&MEDIASUBTYPE_RGB32);
    media.SetFormatType(&FORMAT_VideoInfo);
    media.SetSampleSize(cst::FrameBytes);
    auto *info = reinterpret_cast<VIDEOINFOHEADER*>(media.AllocFormatBuffer(sizeof(VIDEOINFOHEADER)));
    if (!info) return E_OUTOFMEMORY;
    *info = {};
    info->AvgTimePerFrame = Interval;
    info->dwBitRate = cst::FrameBytes * 8 * cst::Fps;
    auto& b = info->bmiHeader;
    b.biSize = sizeof(b); b.biWidth = cst::Width; b.biHeight = cst::Height;
    b.biPlanes = 1; b.biBitCount = 32; b.biCompression = BI_RGB; b.biSizeImage = cst::FrameBytes;
    return S_OK;
}
bool supported(const AM_MEDIA_TYPE& media) {
    if (media.majortype != MEDIATYPE_Video || media.subtype != MEDIASUBTYPE_RGB32 ||
        media.formattype != FORMAT_VideoInfo || !media.pbFormat || media.cbFormat < sizeof(VIDEOINFOHEADER) ||
        media.bTemporalCompression || !media.bFixedSizeSamples || media.lSampleSize != cst::FrameBytes) return false;
    const auto& v = *reinterpret_cast<const VIDEOINFOHEADER*>(media.pbFormat);
    const auto& b = v.bmiHeader;
    return v.AvgTimePerFrame == Interval && b.biSize == sizeof(b) && b.biWidth == cst::Width &&
           b.biHeight == cst::Height && b.biPlanes == 1 && b.biBitCount == 32 &&
           b.biCompression == BI_RGB && b.biSizeImage == cst::FrameBytes;
}
class OutputPin final : public CSourceStream, public IAMStreamConfig, public IKsPropertySet {
public:
    OutputPin(CSource* filter, HRESULT* hr) : CSourceStream(L"Camera output", hr, filter, L"Capture") {}
    DECLARE_IUNKNOWN;
    STDMETHODIMP NonDelegatingQueryInterface(REFIID id, void** object) override {
        if (id == IID_IAMStreamConfig) return GetInterface(static_cast<IAMStreamConfig*>(this), object);
        if (id == IID_IKsPropertySet) return GetInterface(static_cast<IKsPropertySet*>(this), object);
        return CSourceStream::NonDelegatingQueryInterface(id, object);
    }
    STDMETHODIMP SetFormat(AM_MEDIA_TYPE* media) override {
        if (!media) return E_POINTER;
        return supported(*media) ? S_OK : VFW_E_INVALIDMEDIATYPE;
    }
    STDMETHODIMP GetFormat(AM_MEDIA_TYPE** output) override {
        if (!output) return E_POINTER;
        *output = nullptr;
        CMediaType media;
        HRESULT hr = videoType(media);
        if (FAILED(hr)) return hr;
        *output = CreateMediaType(&media);
        return *output ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetNumberOfCapabilities(int* count, int* size) override {
        if (!count || !size) return E_POINTER;
        *count = 1; *size = sizeof(VIDEO_STREAM_CONFIG_CAPS);
        return S_OK;
    }
    STDMETHODIMP GetStreamCaps(int index, AM_MEDIA_TYPE** media, BYTE* bytes) override {
        if (!media || !bytes) return E_POINTER;
        *media = nullptr;
        if (index != 0) return S_FALSE;
        VIDEO_STREAM_CONFIG_CAPS caps{};
        caps.guid = FORMAT_VideoInfo;
        caps.InputSize = caps.MinCroppingSize = caps.MaxCroppingSize =
            caps.MinOutputSize = caps.MaxOutputSize = SIZE{cst::Width, cst::Height};
        caps.MinFrameInterval = caps.MaxFrameInterval = Interval;
        caps.MinBitsPerSecond = caps.MaxBitsPerSecond = cst::FrameBytes * 8 * cst::Fps;
        std::memcpy(bytes, &caps, sizeof(caps));
        return GetFormat(media);
    }
    STDMETHODIMP Set(REFGUID, DWORD, LPVOID, DWORD, LPVOID, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP QuerySupported(REFGUID set, DWORD id, DWORD* flags) override {
        if (!flags) return E_POINTER;
        if (set != AMPROPSETID_Pin) return E_PROP_SET_UNSUPPORTED;
        if (id != AMPROPERTY_PIN_CATEGORY) return E_PROP_ID_UNSUPPORTED;
        *flags = KSPROPERTY_SUPPORT_GET;
        return S_OK;
    }
    STDMETHODIMP Get(REFGUID set, DWORD id, LPVOID, DWORD, LPVOID data, DWORD size, DWORD* used) override {
        DWORD flags{};
        HRESULT hr = QuerySupported(set, id, &flags);
        if (FAILED(hr)) return hr;
        if (!data && !used) return E_POINTER;
        if (used) *used = sizeof(GUID);
        if (data && size < sizeof(GUID)) return HRESULT_FROM_WIN32(ERROR_MORE_DATA);
        if (data) std::memcpy(data, &PIN_CATEGORY_CAPTURE, sizeof(GUID));
        return S_OK;
    }
protected:
    HRESULT GetMediaType(CMediaType* media) override { return videoType(*media); }
    HRESULT CheckMediaType(const CMediaType* media) override { return supported(*media) ? S_OK : VFW_E_TYPE_NOT_ACCEPTED; }
    HRESULT DecideBufferSize(IMemAllocator* allocator, ALLOCATOR_PROPERTIES* request) override {
        request->cBuffers = std::max(2L, request->cBuffers);
        request->cbBuffer = std::max(static_cast<LONG>(cst::FrameBytes), request->cbBuffer);
        request->cbAlign = std::max(1L, request->cbAlign);
        ALLOCATOR_PROPERTIES actual{};
        HRESULT hr = allocator->SetProperties(request, &actual);
        if (FAILED(hr)) return hr;
        return actual.cbBuffer >= request->cbBuffer && actual.cBuffers >= request->cBuffers ? S_OK : E_FAIL;
    }
    HRESULT OnThreadCreate() override {
        wchar_t channel[96]{};
        const DWORD count = GetEnvironmentVariableW(L"CST_PROBE_CHANNEL", channel, ARRAYSIZE(channel));
        const auto* name = count && count < ARRAYSIZE(channel) ? channel : L"Program";
        try { frames = std::make_unique<cst::ProgramFrames>(name); }
        catch (...) { frames.reset(); }
        if (GetModuleHandleW(L"obs.dll")) {
            try { obsActivity = std::make_unique<cst::ObsActivity>(name, cst::ObsActivity::Role::Report); }
            catch (...) { obsActivity.reset(); }
        }
        start = Clock::now(); next = 0;
        return S_OK;
    }
    HRESULT OnThreadDestroy() override { frames.reset(); obsActivity.reset(); return S_OK; }
    HRESULT FillBuffer(IMediaSample* sample) override {
        using namespace std::chrono;
        const auto elapsed = duration_cast<microseconds>(Clock::now() - start).count();
        const auto index = std::max<LONGLONG>(next, elapsed * cst::Fps / 1000000);
        std::this_thread::sleep_until(start + microseconds(index * 1000000 / cst::Fps));
        BYTE* raw{};
        HRESULT hr = sample->GetPointer(&raw);
        if (FAILED(hr)) return hr;
        if (!raw || sample->GetSize() < static_cast<LONG>(cst::FrameBytes)) return E_FAIL;
        std::span<cst::Pixel> pixels(reinterpret_cast<cst::Pixel*>(raw), cst::Pixels);
        if (frames) frames->copyTo(pixels);
        else cst::standby(pixels);
        auto from = index * 10000000 / cst::Fps, to = (index + 1) * 10000000 / cst::Fps;
        sample->SetTime(&from, &to);
        sample->SetSyncPoint(TRUE);
        sample->SetDiscontinuity(next == 0 || index != next);
        next = index + 1;
        hr = sample->SetActualDataLength(cst::FrameBytes);
        if (SUCCEEDED(hr) && obsActivity) obsActivity->reportFrame();
        return hr;
    }
private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point start;
    LONGLONG next{};
    std::unique_ptr<cst::ProgramFrames> frames;
    std::unique_ptr<cst::ObsActivity> obsActivity;
};
class Camera final : public CSource {
public:
    Camera(IUnknown* outer, HRESULT* result) : CSource(CameraName, outer, CameraId) {
        if (!new(std::nothrow) OutputPin(this, result)) *result = E_OUTOFMEMORY;
    }
};
CUnknown* WINAPI createCamera(IUnknown* outer, HRESULT* result) {
    auto* camera = new(std::nothrow) Camera(outer, result);
    if (!camera) *result = E_OUTOFMEMORY;
    return camera;
}
}
CFactoryTemplate g_Templates[] = {{CameraName, &CameraId, createCamera, nullptr, nullptr}};
int g_cTemplates = 1;
extern "C" BOOL WINAPI DllEntryPoint(HINSTANCE, ULONG, LPVOID);
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    return DllEntryPoint(instance, reason, reserved);
}
