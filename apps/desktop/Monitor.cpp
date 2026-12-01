#include "Monitor.hpp"
#include "test_pattern.hpp"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QStandardPaths>
#include <windows.h>

namespace {
bool installed() {
    constexpr auto key = L"CLSID\\{860BB310-5D01-11D0-BD3B-00A0C911CE86}\\Instance\\{61C3D992-B10C-4BC2-A019-3C74CE38B78A}";
    DWORD size{};
    return RegGetValueW(HKEY_CLASSES_ROOT, key, L"CLSID", RRF_RT_REG_SZ, nullptr, nullptr, &size) == ERROR_SUCCESS;
}
}
Monitor::Monitor(QQuickItem* parent) : QQuickPaintedItem(parent), registered_(installed()) {
    cst::standby(frame_);
    channel_ = qEnvironmentVariable("CST_PROBE_CHANNEL", "Program").toStdWString();
    try { reader_ = std::make_unique<cst::Reader>(channel_); }
    catch (const std::exception& e) { message_ = QString::fromLocal8Bit(e.what()); }
    try { consumerActivity_ = std::make_unique<cst::ConsumerActivity>(channel_, cst::ConsumerActivity::Role::Watch); }
    catch (const std::exception& e) { log("output_status_error", QString::fromLocal8Bit(e.what())); }
    connect(&timer_, &QTimer::timeout, this, &Monitor::refresh);
    timer_.start(125);
}
Monitor::~Monitor() {
    producer_.request_stop();
    if (producer_.joinable()) producer_.join();
}
void Monitor::setSelectionPreview(bool value) {
    if (value==selectionPreview_) return;
    selectionPreview_=value;
    reader_.reset();
    live_=false;
    cst::standby(frame_);
    const auto source=selectionPreview_ ? channel_+L".selection" : channel_;
    try { reader_=std::make_unique<cst::Reader>(source); }
    catch (const std::exception& e) { message_=QString::fromLocal8Bit(e.what()); }
    update();
    emit statusChanged();
}
void Monitor::togglePattern() {
    message_.clear();
    if (publishing()) { producer_.request_stop(); }
    else {
        publishing_ = true;
        producer_ = std::jthread([this](std::stop_token stop) {
            QString error;
            try { cst::publishTestPattern(stop, channel_); }
            catch (const std::exception& e) { error = QString::fromLocal8Bit(e.what()); }
            QMetaObject::invokeMethod(this, [this, error] {
                message_ = error;
                publishing_ = false;
                log(error.isEmpty() ? "test_pattern_stopped" : "publisher_error", error);
                emit statusChanged();
            }, Qt::QueuedConnection);
        });
        log("test_pattern_requested");
    }
    emit statusChanged();
}
void Monitor::refresh() {
    if (!selectionPreview_) {
        const bool connected = consumerActivity_ && consumerActivity_->connected();
        if (connected != outputConnected_) { outputConnected_ = connected; emit statusChanged(); }
        if (++poll_ == 16) {
            poll_ = 0;
            const bool value = installed();
            if (value != registered_) { registered_ = value; emit statusChanged(); }
        }
    }
    if (selectionPreview_ && !isVisible()) {
        if (live_) { live_=false; emit statusChanged(); }
        return;
    }
    cst::FrameInfo info{};
    auto result = reader_ ? reader_->read(frame_, info) : cst::ReadResult::unavailable;
    if (result == cst::ReadResult::busy) return;
    bool live = result == cst::ReadResult::live;
    if (live != live_) {
        live_ = live;
        if (!live_) cst::standby(frame_);
        if (!selectionPreview_) log(live_ ? "signal_live" : "signal_standby");
        emit statusChanged();
        update();
    }
    if (live_) update();
}
void Monitor::paint(QPainter* painter) {
    QImage dib(reinterpret_cast<const uchar*>(frame_.data()), cst::Width, cst::Height, QImage::Format_RGB32);
    painter->translate(0, height());
    painter->scale(1, -1);
    painter->drawImage(boundingRect(), dib);
}
void Monitor::log(const QString& event, const QString& detail) const {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!QDir().mkpath(dir)) return;
    QFile file(dir + "/events.jsonl");
    if (file.size() > 1024 * 1024) {
        QFile::remove(dir + "/events.previous.jsonl");
        file.rename(dir + "/events.previous.jsonl");
        file.setFileName(dir + "/events.jsonl");
    }
    if (!file.open(QIODevice::Append)) return;
    QJsonObject entry{{"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}, {"event", event}};
    if (!detail.isEmpty()) entry.insert("detail", detail);
    file.write(QJsonDocument(entry).toJson(QJsonDocument::Compact) + '\n');
}
