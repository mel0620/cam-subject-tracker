#include "VideoQuality.hpp"
#include <QSizeF>
#include <algorithm>
#include <cmath>

namespace cst {
namespace {
int clampByte(int value) { return std::clamp(value,0,255); }
int red(std::uint32_t pixel) { return (pixel>>16)&255; }
int green(std::uint32_t pixel) { return (pixel>>8)&255; }
int blue(std::uint32_t pixel) { return pixel&255; }
int luma(int r, int g, int b) { return (54*r+183*g+19*b)>>8; }
std::uint32_t rgb(int r, int g, int b, std::uint32_t reserved) {
    return (reserved&0xff000000u) | (std::uint32_t(r)<<16) | (std::uint32_t(g)<<8) | std::uint32_t(b);
}
QRect contentArea(const QRectF& crop, QSize output) {
    auto scaled = crop.size();
    scaled.scale(QSizeF(output),Qt::KeepAspectRatio);
    const QRectF fit((output.width()-scaled.width())/2,(output.height()-scaled.height())/2,
                     scaled.width(),scaled.height());
    return fit.toRect().intersected(QRect(QPoint{},output));
}
}

VideoQuality VideoQuality::read(const QJsonValue& settings) {
    const auto data = settings.toObject();
    const auto signedValue = [&data](const char* key) { return std::clamp(data[key].toInt(),-100,100); };
    return {data["enabled"].toBool(true), signedValue("brightness"), signedValue("contrast"),
            signedValue("saturation"), signedValue("warmth"),
            std::clamp(data["noiseReduction"].toInt(),0,100), std::clamp(data["sharpness"].toInt(),0,100)};
}
QJsonObject VideoQuality::write() const {
    return {{"enabled",enabled},{"brightness",brightness},{"contrast",contrast},{"saturation",saturation},
            {"warmth",warmth},{"noiseReduction",noiseReduction},{"sharpness",sharpness}};
}
void VideoQualityFilter::configure(const VideoQuality& quality) {
    if (quality==quality_) return;
    if (!quality.enabled || quality_.noiseReduction!=quality.noiseReduction) hasHistory_=false;
    quality_=quality;
    toneActive_=quality.brightness || quality.contrast || quality.warmth;
    if (toneActive_) {
        const double contrast=std::exp2(quality.contrast/100.0);
        const double lift=quality.brightness*0.60;
        const double warmth=quality.warmth*0.30;
        const std::array<double,3> shift{warmth,0,-warmth};
        for (int channel=0;channel<3;++channel) for (int i=0;i<256;++i)
            tones_[channel][i]=clampByte(int(std::lround((i-127.5)*contrast+127.5+lift+shift[channel])));
    }
    if (quality.noiseReduction) {
        const int threshold=8+quality.noiseReduction/5;
        const int blend=quality.noiseReduction*165/100;
        for (int i=0;i<256;++i)
            noiseWeights_[i]=i<threshold ? blend*(threshold-i)/threshold : 0;
    }
}
void VideoQualityFilter::reduceNoise(std::span<std::uint32_t> pixels, int stride, const QRect& area, const QRectF& crop) {
    const auto now=std::chrono::steady_clock::now();
    const bool sameCrop=std::abs(previousCrop_.x()-crop.x())<=0.5 &&
                        std::abs(previousCrop_.y()-crop.y())<=0.5 &&
                        std::abs(previousCrop_.width()-crop.width())<=0.5 &&
                        std::abs(previousCrop_.height()-crop.height())<=0.5;
    const bool blend=hasHistory_ && sameCrop && area==previousArea_ && history_.size()==pixels.size() &&
                     now-previousFrame_<std::chrono::milliseconds(160);
    previousFrame_=now;
    previousCrop_=crop;
    previousArea_=area;
    hasHistory_=true;
    if (!blend) {
        history_.assign(pixels.begin(),pixels.end());
        return;
    }
    for (int y=area.top();y<=area.bottom();++y) {
        auto* row=pixels.data()+y*stride;
        auto* prior=history_.data()+y*stride;
        for (int x=area.left();x<=area.right();++x) {
            const auto sample=row[x];
            const auto old=prior[x];
            const int dr=red(old)-red(sample), dg=green(old)-green(sample), db=blue(old)-blue(sample);
            const int weight=noiseWeights_[std::max({std::abs(dr),std::abs(dg),std::abs(db)})];
            row[x]=prior[x]=rgb(red(sample)+dr*weight/256,green(sample)+dg*weight/256,
                                blue(sample)+db*weight/256,sample);
        }
    }
}
void VideoQualityFilter::collectLuma(std::span<const std::uint32_t> pixels, int stride, const QRect& area) {
    luma_.resize(pixels.size());
    for (int y=area.top();y<=area.bottom();++y) {
        const auto* row=pixels.data()+y*stride;
        auto* levels=luma_.data()+y*stride;
        for (int x=area.left();x<=area.right();++x)
            levels[x]=static_cast<unsigned char>(luma(red(row[x]),green(row[x]),blue(row[x])));
    }
}
void VideoQualityFilter::apply(std::span<std::uint32_t> pixels, QSize size, const QRectF& crop, const VideoQuality& quality) {
    configure(quality);
    if (!quality.enabled || (!toneActive_ && !quality.saturation && !quality.sharpness && !quality.noiseReduction)) return;
    if (size.isEmpty() || crop.isEmpty() || pixels.size()!=size_t(size.width())*size.height()) return;
    const auto area=contentArea(crop,size);
    const int stride=size.width();
    if (quality.noiseReduction) reduceNoise(pixels,stride,area,crop);
    if (!toneActive_ && !quality.saturation && !quality.sharpness) return;
    if (quality.sharpness) collectLuma(pixels,stride,area);
    const int saturation=quality.saturation*256/100;
    for (int y=area.top();y<=area.bottom();++y) {
        auto* row=pixels.data()+y*stride;
        if (!quality.sharpness && !saturation) {
            for (int x=area.left();x<=area.right();++x) {
                const auto pixel=row[x];
                row[x]=rgb(tones_[0][red(pixel)],tones_[1][green(pixel)],tones_[2][blue(pixel)],pixel);
            }
            continue;
        }
        const bool sharpenRow=quality.sharpness && y>area.top() && y<area.bottom();
        for (int x=area.left();x<=area.right();++x) {
            const auto pixel=row[x];
            int r=red(pixel), g=green(pixel), b=blue(pixel);
            if (saturation) {
                const int gray=luma(r,g,b);
                r=clampByte(r+(r-gray)*saturation/256);
                g=clampByte(g+(g-gray)*saturation/256);
                b=clampByte(b+(b-gray)*saturation/256);
            }
            if (sharpenRow && x>area.left() && x<area.right()) {
                const auto* level=luma_.data()+y*stride+x;
                const int edge=4*level[0]-level[-1]-level[1]-level[-stride]-level[stride];
                const int detail=std::clamp(edge*quality.sharpness/600,-40,40);
                r=clampByte(r+detail); g=clampByte(g+detail); b=clampByte(b+detail);
            }
            if (toneActive_) {
                r=tones_[0][r]; g=tones_[1][g]; b=tones_[2][b];
            }
            row[x]=rgb(r,g,b,pixel);
        }
    }
}
}
