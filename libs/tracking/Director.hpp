#pragma once

#include "Tracking.hpp"
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace cst {
inline const QRectF WideShot(0,0,1,1);
inline const std::array<QRectF,3> DefaultShots{WideShot, QRectF(0.18,0.11,0.64,0.64), QRectF(0.12,0.12,0.76,0.76)};

inline QJsonArray encodeRect(QRectF area) {
    return {area.x(),area.y(),area.width(),area.height()};
}
inline QRectF decodeRect(const QJsonValue& value, QRectF fallback = WideShot) {
    const auto rect = value.toArray();
    if (rect.size()!=4) return fallback;
    for (const auto& part : rect) if (!part.isDouble() || !std::isfinite(part.toDouble())) return fallback;
    const QRectF area(rect[0].toDouble(),rect[1].toDouble(),rect[2].toDouble(),rect[3].toDouble());
    const auto clipped = area.intersected(WideShot);
    return clipped.width() >= 0.05 && clipped.height() >= 0.05 ? clipped : fallback;
}
inline QRectF decodeShot(const QJsonValue& value, QRectF fallback = WideShot) {
    const auto rect = decodeRect(value,fallback);
    const auto scale = std::clamp(std::min(rect.width(),rect.height()),0.5,1.0);
    return {std::clamp(rect.x(),0.0,1-scale),std::clamp(rect.y(),0.0,1-scale),scale,scale};
}
inline std::optional<Detection> decodeLock(const QJsonValue& value) {
    const auto lock = value.toObject();
    const auto box = decodeRect(lock["box"],{});
    const auto encoded = lock["colors"].toArray();
    if (box.isEmpty() || encoded.size()!=static_cast<int>(ClothingColors{}.size())) return std::nullopt;
    ClothingColors colors{};
    double sum = 0;
    for (int i=0;i<encoded.size();++i) {
        const auto bin = encoded[i].toDouble(-1);
        if (!std::isfinite(bin) || bin<0 || bin>1) return std::nullopt;
        colors[i] = static_cast<float>(bin);
        sum += bin;
    }
    if (sum<0.98 || sum>1.02) return std::nullopt;
    return Detection{box,1.0f,colors};
}
inline QJsonObject encodeLock(const Detection& target) {
    if (!target.clothing) return {};
    QJsonArray colors;
    for (const float bin : *target.clothing) colors.append(bin);
    return {{"box",encodeRect(target.box)},{"colors",colors}};
}

// Looks travel between processes through pipes only, so they never reach the disk.
inline QJsonArray encodeViews(const std::vector<LookPtr>& views) {
    QJsonArray encoded;
    for (const auto& view : views)
        encoded.append(QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(view->data()),sizeof(Look)).toBase64()));
    return encoded;
}
inline std::vector<LookPtr> decodeViews(const QJsonArray& encoded) {
    std::vector<LookPtr> views;
    for (const auto& item : encoded) {
        const auto bytes = QByteArray::fromBase64(item.toString().toLatin1());
        if (bytes.size()!=sizeof(Look)) return {};
        auto look = std::make_shared<Look>();
        std::memcpy(look->data(),bytes.constData(),sizeof(Look));
        const double length = similarity(*look,*look);
        if (!std::isfinite(length) || std::abs(length-1)>0.01) return {};
        views.push_back(std::move(look));
    }
    return views;
}

inline std::optional<int> clapOffset(double visibleMs, double audibleMs) {
    const double offset = visibleMs-audibleMs;
    if (visibleMs<0 || audibleMs<0 || !std::isfinite(offset) || std::abs(offset)>60000) return std::nullopt;
    return static_cast<int>(std::lround(offset));
}
}
