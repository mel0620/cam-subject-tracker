#include "audio_devices.hpp"
#include <initguid.h>
#include <devpkey.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <algorithm>

namespace cst {
namespace {
using Microsoft::WRL::ComPtr;

GUID deviceContainer(DEVINST node) {
    GUID result{};
    DEVPROPTYPE type{};
    ULONG bytes = sizeof(result);
    if (CM_Get_DevNode_PropertyW(node, &DEVPKEY_Device_ContainerId, &type,
                                reinterpret_cast<BYTE*>(&result), &bytes, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_GUID) return {};
    return result;
}

GUID endpointContainer(IPropertyStore& properties, const QString& id) {
    const PROPERTYKEY containerKey{DEVPKEY_Device_ContainerId.fmtid,DEVPKEY_Device_ContainerId.pid};
    PROPVARIANT value{};
    GUID container{};
    if (SUCCEEDED(properties.GetValue(containerKey, &value)) && value.vt == VT_CLSID && value.puuid)
        container = *value.puuid;
    PropVariantClear(&value);
    if (container != GUID{}) return container;

    // Audio endpoints are PnP software devices. Their MMDevice ID is the
    // suffix of the endpoint devnode ID.
    auto instance = (QStringLiteral("SWD\\MMDEVAPI\\")+id).toStdWString();
    DEVINST node{};
    if (CM_Locate_DevNodeW(&node, instance.data(), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS)
        return deviceContainer(node);
    return {};
}
}

std::vector<AudioEndpoint> captureEndpoints() {
    std::vector<AudioEndpoint> endpoints;
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&enumerator)))) return endpoints;
    ComPtr<IMMDeviceCollection> devices;
    UINT count{};
    if (FAILED(enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &devices)) ||
        FAILED(devices->GetCount(&count))) return endpoints;
    const PROPERTYKEY friendlyName{DEVPKEY_Device_FriendlyName.fmtid, DEVPKEY_Device_FriendlyName.pid};
    for (UINT i=0; i<count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> properties;
        if (FAILED(devices->Item(i, &device)) || FAILED(device->OpenPropertyStore(STGM_READ, &properties))) continue;
        PROPVARIANT name{};
        AudioEndpoint endpoint;
        if (SUCCEEDED(properties->GetValue(friendlyName, &name)) && name.vt == VT_LPWSTR)
            endpoint.name = QString::fromWCharArray(name.pwszVal);
        PropVariantClear(&name);
        if (endpoint.name.isEmpty()) continue;
        LPWSTR rawId{};
        if (FAILED(device->GetId(&rawId))) continue;
        endpoint.id = QString::fromWCharArray(rawId);
        CoTaskMemFree(rawId);
        endpoint.container = endpointContainer(*properties.Get(), endpoint.id);
        endpoints.push_back(std::move(endpoint));
    }
    return endpoints;
}
QStringList matchingAudioInputs(DEVINST camera, const std::vector<AudioEndpoint>& endpoints) {
    // Internal hardware can share the computer's container. That association
    // cannot identify a microphone belonging to one particular camera.
    constexpr GUID systemContainer{0,0,0,{0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff}};
    const auto container = deviceContainer(camera);
    if (container == GUID{} || container == systemContainer) return {};
    QStringList matches;
    for (const auto& endpoint : endpoints) {
        if (endpoint.container == container && !matches.contains(endpoint.name))
            matches.append(endpoint.name);
    }
    matches.sort(Qt::CaseInsensitive);
    return matches;
}
}
