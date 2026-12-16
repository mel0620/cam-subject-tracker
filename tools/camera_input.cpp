#include "frames.hpp"
#include "CameraTracking.hpp"
#include "Director.hpp"
#include "audio_devices.hpp"
#include "audio_sync.hpp"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QImage>
#include <QPainter>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <cfgmgr32.h>
#include <initguid.h>
#include <devpkey.h>
#include <wrl/client.h>
#include <cstdio>
#include <iostream>
#include <thread>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
namespace {
void send(const QJsonObject& event) {
    auto line = QJsonDocument(event).toJson(QJsonDocument::Compact);
    std::fwrite(line.constData(), 1, line.size(), stdout); std::puts(""); std::fflush(stdout);
}
void check(HRESULT hr, const char* operation) {
    if (FAILED(hr)) throw std::runtime_error(QString("%1 (0x%2)").arg(operation).arg(DWORD(hr),8,16,QChar('0')).toStdString());
}
QString attribute(IMFAttributes* item, REFGUID key) {
    wchar_t* raw{}; UINT32 len{};
    check(item->GetAllocatedString(key,&raw,&len),"Read device identity");
    QString result = QString::fromWCharArray(raw,len); CoTaskMemFree(raw); return result;
}
ComPtr<IMFAttributes> attributes() {
    ComPtr<IMFAttributes> attr;
    check(MFCreateAttributes(&attr,4),"Create capture attributes"); return attr;
}
struct MediaSource {
    ComPtr<IMFMediaSource> value;
    ~MediaSource() { if (value) value->Shutdown(); }
};
class PickerPreview {
public:
    explicit PickerPreview(QString channel) : channel_(std::move(channel)) {}
    void send(const QImage& source, bool selecting) {
        if (!selecting) {
            if (publisher_) {
                publisher_.reset();
                cst::Frame{}.swap(frame_);
            }
            return;
        }
        if (channel_.isEmpty()) return;
        if (!publisher_) {
            try {
                publisher_ = std::make_unique<cst::Publisher>((channel_+".selection").toStdWString());
                frame_.resize(cst::Pixels);
            } catch (const std::exception&) {
                publisher_.reset();
                return;
            }
        }
        QImage preview(reinterpret_cast<uchar*>(frame_.data()),cst::Width,cst::Height,QImage::Format_RGB32);
        cst::renderCameraFrame(source,QRectF(QPointF(0,0),QSizeF(source.size())),preview);
        publisher_->publish(frame_);
    }
private:
    QString channel_;
    std::unique_ptr<cst::Publisher> publisher_;
    cst::Frame frame_;
};
std::optional<DEVINST> videoDeviceNode(const QString& link) {
    WCHAR instance[MAX_DEVICE_ID_LEN]{};
    ULONG bytes=sizeof(instance); DEVPROPTYPE type{};
    if (CM_Get_Device_Interface_PropertyW(reinterpret_cast<PCWSTR>(link.utf16()),&DEVPKEY_Device_InstanceId,
            &type,reinterpret_cast<PBYTE>(instance),&bytes,0)!=CR_SUCCESS || type!=DEVPROP_TYPE_STRING) return {};
    DEVINST node{};
    if (CM_Locate_DevNodeW(&node,instance,CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS) return {};
    return node;
}
QString hardwareKey(DEVINST node) {
    WCHAR instance[MAX_DEVICE_ID_LEN]{};
    ULONG bytes{};
    DEVPROPTYPE type{};
    for (int depth=0;depth<3;++depth) {
        if (CM_Get_Device_IDW(node,instance,MAX_DEVICE_ID_LEN,0)!=CR_SUCCESS) break;
        auto id=QString::fromWCharArray(instance).toUpper();
        if (id.startsWith("USB\\VID_") && !id.section('\\',1,1).contains("&MI_")) {
            ULONG caps{}; bytes=sizeof(caps);
            if (CM_Get_DevNode_PropertyW(node,&DEVPKEY_Device_Capabilities,&type,
                reinterpret_cast<PBYTE>(&caps),&bytes,0)==CR_SUCCESS && (caps & CM_DEVCAP_UNIQUEID))
                return id;
            break;
        }
        DEVINST parent{}; if (CM_Get_Parent(&parent,node,0)!=CR_SUCCESS) break;
        node=parent;
    }
    return {};
}
// The controller sends a locked subject's views as one line when it replaces a worker.
std::vector<cst::LookPtr> readViews(const QString& option) {
    if (option!="--views") return {};
    std::string line;
    std::getline(std::cin,line);
    return cst::decodeViews(QJsonDocument::fromJson(QByteArray::fromStdString(line)).array());
}
void sendReport(QJsonObject report, cst::CameraTracking& tracking) {
    if (auto views=tracking.takeViews()) report["lockViews"]=*views;
    send(report);
}
void run(const QStringList& args) {
    if (args.value(1)=="--find-clap") {
        bool valid{};
        const auto mark=args.value(3).toLongLong(&valid);
        if (!valid || mark<0 || mark>2147483647) throw std::runtime_error("Enter a valid video time in milliseconds.");
        send(findClapPeak(args.value(2),mark));
        return;
    }
    if (args.value(1)=="--list-audio") {
        QJsonArray audio;
        for (const auto& endpoint : cst::captureEndpoints())
            audio.append(QJsonObject{{"name",endpoint.name}});
        send({{"audio",audio}});
        return;
    }
    const bool testPicker = args.value(1)=="--pick-image";
    if (testPicker || args.value(1)=="--track-image") {
        const QImage image(args.value(2));
        if (image.isNull()) throw std::runtime_error("Cannot load tracking test image");
        cst::CameraTracking tracking(args.value(3));
        tracking.restoreViews(readViews(args.value(6)));
        cst::VideoQualityFilter quality;
        const auto limit=cst::TrackingClock::now()+std::chrono::seconds(testPicker ? 15 : 5);
        const auto channel=args.value(5);
        std::unique_ptr<cst::Publisher> publisher;
        if (!channel.isEmpty()) publisher=std::make_unique<cst::Publisher>(channel.toStdWString());
        PickerPreview picker(channel);
        cst::Frame frame(cst::Pixels);
        QImage output(reinterpret_cast<uchar*>(frame.data()),cst::Width,cst::Height,QImage::Format_RGB32);
        QJsonObject report;
        bool confirmed=false;
        unsigned renderCount{};
        for (;;) {
            auto crop=tracking.process(image);
            report=tracking.report(crop,image.size(),QSize(cst::Width,cst::Height));
            report["cropCenterX"]=crop.center().x()/image.width();
            report["cropCenterY"]=crop.center().y()/image.height();
            if (!report["trackingError"].toString().isEmpty()) break;
            cst::renderCameraFrame(image,crop,output);
            quality.apply(frame,output.size(),crop,tracking.quality());
            if (publisher) publisher->publish(frame);
            if (testPicker) {
                if (renderCount++%5==0) {
                    picker.send(image,tracking.picking());
                    sendReport(report,tracking);
                }
                if (cst::TrackingClock::now()>=limit) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(33));
                continue;
            }
            if (!confirmed && report["zoom"].toDouble()>1.35) {
                if (!args.value(4).isEmpty() && !output.mirrored(false,true).save(args[4]))
                    throw std::runtime_error("Cannot save test output");
                send(report);
                confirmed=true;
                if (!publisher) return;
            }
            if (!confirmed && cst::TrackingClock::now()>=limit) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }
        send(report);
        throw std::runtime_error("Tracking test did not acquire a person and zoom");
    }
    auto filter = attributes();
    check(filter->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID),"Select video devices");
    IMFActivate** items{}; UINT32 count{};
    check(MFEnumDeviceSources(filter.Get(),&items,&count),"Enumerate cameras");
    std::vector<ComPtr<IMFActivate>> devices(count);
    for (UINT32 i=0;i<count;++i) devices[i].Attach(items[i]);
    CoTaskMemFree(items);
    QJsonArray list;
    ComPtr<IMFActivate> chosen;
    const bool listDevices = args.value(1)=="--list";
    const auto audio = listDevices ? cst::captureEndpoints() : std::vector<cst::AudioEndpoint>{};
    for (auto& dev : devices) {
        auto name = attribute(dev.Get(),MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME);
        if (!name.compare("Cam Subject Tracker Camera",Qt::CaseInsensitive)) continue;
        auto link = attribute(dev.Get(),MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
        if (listDevices) {
            const auto node = videoDeviceNode(link);
            list.append(QJsonObject{{"name",name},{"link",link},{"hardwareKey",node ? hardwareKey(*node) : QString{}},
                {"audioInputs",QJsonArray::fromStringList(node ? cst::matchingAudioInputs(*node,audio) : QStringList{})}});
        }
        if (!link.compare(args.value(2),Qt::CaseInsensitive)) chosen = dev;
    }
    if (listDevices) { send({{"devices",list}}); return; }
    if (args.size()<5 || args[1]!="--capture") throw std::runtime_error("Expected --capture symbolic-link channel mode-id");
    if (!chosen) throw std::runtime_error("Preferred camera is absent");
    if (auto parent = args.value(5).toULong()) {
        HANDLE owner = OpenProcess(SYNCHRONIZE,FALSE,parent);
        if (!owner) throw std::runtime_error("Camera controller unavailable");
        std::thread([owner] { WaitForSingleObject(owner,INFINITE); ExitProcess(0); }).detach();
    }
    MediaSource source;
    check(chosen->ActivateObject(IID_PPV_ARGS(&source.value)), "Open camera: check camera privacy settings or other applications");
    auto settings = attributes();
    check(settings->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE),"Enable RGB conversion");
    ComPtr<IMFSourceReader> reader;
    check(MFCreateSourceReaderFromMediaSource(source.value.Get(),settings.Get(),&reader),"Create source reader");
    constexpr DWORD stream = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    ComPtr<IMFMediaType> best;
    double bestScore = 1e20;
    QString selected;
    QJsonArray modes;
    for (DWORD i=0;;++i) {
        ComPtr<IMFMediaType> type;
        HRESULT hr = reader->GetNativeMediaType(stream,i,&type);
        if (hr==MF_E_NO_MORE_TYPES) break;
        check(hr,"Read camera modes");
        UINT32 w{},h{},n{},d{}; GUID sub{};
        if (FAILED(MFGetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,&w,&h)) ||
            FAILED(MFGetAttributeRatio(type.Get(),MF_MT_FRAME_RATE,&n,&d)) || !d || !n ||
            FAILED(type->GetGUID(MF_MT_SUBTYPE,&sub))) continue;
        QString format = QString::fromLatin1(reinterpret_cast<const char*>(&sub.Data1),4);
        for (auto& c : format) if (!c.isPrint()) c = QChar('.');
        QString id = QString("%1x%2/%3/%4/%5").arg(w).arg(h).arg(n).arg(d).arg(sub.Data1);
        modes.append(QJsonObject{{"id",id},{"name",QString("%1 × %2 · %3 fps · %4").arg(w).arg(h).arg(double(n)/d,0,'g',4).arg(format)}});
        double score = std::abs(double(w)-1920)+std::abs(double(h)-1080)+20*std::abs(double(n)/d-30);
        if (args[4]!="auto" && id!=args[4]) continue;
        if (score < bestScore) { best=type; bestScore=score; selected=id; }
    }
    send({{"modes",modes},{"selected",selected}});
    if (!best) throw std::runtime_error("Requested camera format unavailable");
    check(reader->SetCurrentMediaType(stream,nullptr,best.Get()),"Select native format");
    ComPtr<IMFMediaType> rgb;
    check(MFCreateMediaType(&rgb),"Create RGB type");
    check(rgb->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video),"Set video type");
    check(rgb->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32),"Set RGB32");
    check(reader->SetCurrentMediaType(stream,nullptr,rgb.Get()),"Negotiate RGB32");
    ComPtr<IMFMediaType> actual; check(reader->GetCurrentMediaType(stream,&actual),"Get output format");
    UINT32 w{},h{}; check(MFGetAttributeSize(actual.Get(),MF_MT_FRAME_SIZE,&w,&h),"Read frame size");
    if (!w || !h || w>8192 || h>8192) throw std::runtime_error("Unsupported frame dimensions");
    LONG stride = static_cast<LONG>(MFGetAttributeUINT32(actual.Get(),MF_MT_DEFAULT_STRIDE,0));
    if (!stride) check(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1,w,&stride),"Get RGB stride");
    cst::Publisher output(args[3].toStdWString());
    cst::Frame frame(cst::Pixels);
    PickerPreview picker(args[3]);
    QImage top(w,h,QImage::Format_RGB32);
    cst::CameraTracking tracking(args.value(7));
    tracking.restoreViews(readViews(args.value(8)));
    cst::VideoQualityFilter quality;
    unsigned frames{};
    for (;;) {
        DWORD flags{}; LONGLONG timestamp{}; ComPtr<IMFSample> sample;
        check(reader->ReadSample(stream,0,nullptr,&flags,&timestamp,&sample),"Read camera sample");
        if (flags & (MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))
            throw std::runtime_error("Capture ended or the camera format changed");
        if (!sample) continue;
        ComPtr<IMFMediaBuffer> buffer; check(sample->ConvertToContiguousBuffer(&buffer),"Access frame");
        ComPtr<IMF2DBuffer> plane; BYTE* raw{}; LONG pitch{}; DWORD length{};
        bool twoD = SUCCEEDED(buffer.As(&plane)) && SUCCEEDED(plane->Lock2D(&raw,&pitch));
        if (!twoD) {
            check(buffer->Lock(&raw,nullptr,&length),"Lock video buffer");
            pitch = stride;
            if ((h-1)*std::abs(static_cast<long long>(pitch))+w*4ULL>length) {
                buffer->Unlock(); throw std::runtime_error("Incomplete RGB sample");
            }
            if (pitch<0) raw -= static_cast<ptrdiff_t>(h-1)*pitch;
        }
        if (!raw || std::abs(static_cast<long long>(pitch))<w*4ULL) {
            if (twoD) plane->Unlock2D(); else buffer->Unlock();
            throw std::runtime_error("Invalid video stride");
        }
        for (UINT32 y=0;y<h;++y) std::memcpy(top.scanLine(y),raw+static_cast<ptrdiff_t>(y)*pitch,w*4);
        if (twoD) plane->Unlock2D(); else buffer->Unlock();
        const auto crop=tracking.process(top);
        if (w==cst::Width && h==cst::Height && crop.size()==QSizeF(top.size())) {
            for (UINT32 y=0;y<h;++y) std::memcpy(frame.data()+(h-1-y)*w,top.constScanLine(y),w*4);
        } else {
            QImage dib(reinterpret_cast<uchar*>(frame.data()),cst::Width,cst::Height,QImage::Format_RGB32);
            cst::renderCameraFrame(top,crop,dib);
        }
        quality.apply(frame,QSize(cst::Width,cst::Height),crop,tracking.quality());
        if (++frames>=3 && output.publish(frame) && (frames==3 || frames%5==0)) {
            // This separate channel is read by the local picker only.
            picker.send(top,tracking.picking());
            auto report=tracking.report(crop,top.size(),QSize(cst::Width,cst::Height));
            report["frames"]=int(frames);
            report["timestamp"]=double(timestamp);
            sendReport(report,tracking);
        }
        if (args.value(6).toUInt() && frames>=args[6].toUInt()) return;
    }
}
}
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"Initialize COM");
        check(MFStartup(MF_VERSION),"Initialize Media Foundation");
        run(app.arguments()); MFShutdown(); CoUninitialize(); return 0;
    } catch (const std::exception& e) { send({{"error",QString::fromLocal8Bit(e.what())}}); return 1; }
}
