#include "audio_sync.hpp"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

using Microsoft::WRL::ComPtr;

QJsonObject findClapPeak(const QString& path, qint64 videoMs) {
    const auto check = [](HRESULT hr, const char* message) {
        if (FAILED(hr)) throw std::runtime_error(message);
    };
    const auto filename=path.toStdWString();
    ComPtr<IMFSourceReader> reader;
    check(MFCreateSourceReaderFromURL(filename.c_str(),nullptr,&reader),
          "Windows could not open this recording. Try an MP4 or enter the audio time manually.");
    constexpr auto audio=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE),"Unable to select the recording's audio.");
    check(reader->SetStreamSelection(audio,TRUE),"The recording has no readable audio track.");
    ComPtr<IMFMediaType> pcm;
    check(MFCreateMediaType(&pcm),"Unable to create the audio format.");
    check(pcm->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio),"Unable to select audio.");
    check(pcm->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_Float),"Unable to select decoded audio.");
    check(reader->SetCurrentMediaType(audio,nullptr,pcm.Get()),"The recording's audio codec could not be decoded.");
    check(reader->GetCurrentMediaType(audio,&pcm),"Unable to read the decoded audio format.");
    const auto channels=MFGetAttributeUINT32(pcm.Get(),MF_MT_AUDIO_NUM_CHANNELS,0);
    const auto rate=MFGetAttributeUINT32(pcm.Get(),MF_MT_AUDIO_SAMPLES_PER_SECOND,0);
    if (!channels || !rate || channels>32 || rate>384000) throw std::runtime_error("Unsupported audio format.");

    const qint64 start=std::max<qint64>(0,videoMs-1500);
    const qint64 end=videoMs+1500;
    PROPVARIANT seek{};
    seek.vt=VT_I8;
    seek.hVal.QuadPart=start*10000;
    check(reader->SetCurrentPosition(GUID_NULL,seek),"Unable to seek to the clap in this recording.");

    double peak=0, peakTime=0, squares=0;
    size_t values=0;
    for (int i=0; i<750; ++i) {
        DWORD flags{};
        LONGLONG timestamp{};
        ComPtr<IMFSample> sample;
        check(reader->ReadSample(audio,0,nullptr,&flags,&timestamp,&sample),"Unable to decode the recording's audio.");
        if (flags & MF_SOURCE_READERF_ERROR) throw std::runtime_error("Audio decoding stopped.");
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) || timestamp/10000>end) break;
        if (!sample) continue;
        ComPtr<IMFMediaBuffer> buffer;
        check(sample->ConvertToContiguousBuffer(&buffer),"Unable to read a decoded audio sample.");
        BYTE* bytes{};
        DWORD length{};
        check(buffer->Lock(&bytes,nullptr,&length),"Unable to read the audio samples.");
        const auto* samples=reinterpret_cast<const float*>(bytes);
        const DWORD frames=length/(channels*sizeof(float));
        for (DWORD frame=0; frame<frames; ++frame) {
            const double time=timestamp/10000.0 + frame*1000.0/rate;
            if (time<start || time>end) continue;
            for (UINT32 channel=0; channel<channels; ++channel) {
                const double level=std::abs(samples[frame*channels+channel]);
                if (!std::isfinite(level)) continue;
                squares+=level*level;
                ++values;
                if (level>peak) { peak=level; peakTime=time; }
            }
        }
        buffer->Unlock();
    }
    const double noise=values ? std::sqrt(squares/values) : 0;
    if (peak<0.012 || peak<noise*3) throw std::runtime_error("No distinct clap peak was found near that time. Enter the audio time manually.");
    return {{"audioMs",std::round(peakTime)},{"peak",peak}};
}
