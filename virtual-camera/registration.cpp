#include <windows.h>
#include <dshow.h>
#include <streams.h>
#include "identity.hpp"

namespace {
HRESULT category(bool install) {
    // regsvr32 callers need not have initialized COM.
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return init;
    IFilterMapper2* mapper{};
    HRESULT hr = CoCreateInstance(CLSID_FilterMapper2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mapper));
    if (SUCCEEDED(hr)) {
        if (install) {
            REGPINTYPES type{&MEDIATYPE_Video, &MEDIASUBTYPE_RGB32};
            REGFILTERPINS2 pin{REG_PINFLAG_B_OUTPUT, 1, 1, &type, 0, nullptr, &PIN_CATEGORY_CAPTURE};
            REGFILTER2 filter{};
            filter.dwVersion = 2; filter.dwMerit = MERIT_DO_NOT_USE;
            filter.cPins2 = 1; filter.rgPins2 = &pin;
            hr = mapper->RegisterFilter(CameraId, CameraName, nullptr, &CLSID_VideoInputDeviceCategory, nullptr, &filter);
        } else {
            hr = mapper->UnregisterFilter(&CLSID_VideoInputDeviceCategory, nullptr, CameraId);
            if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) hr = S_OK;
        }
        mapper->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return hr;
}
}
STDAPI DllRegisterServer() {
    HRESULT hr = AMovieDllRegisterServer2(TRUE);
    if (FAILED(hr)) return hr;
    hr = category(true);
    if (FAILED(hr)) AMovieDllRegisterServer2(FALSE);
    return hr;
}
STDAPI DllUnregisterServer() {
    HRESULT first = category(false);
    HRESULT second = AMovieDllRegisterServer2(FALSE);
    return FAILED(first) ? first : second;
}
