#pragma once
#include "frames.hpp"
#include <thread>
#include <QQuickPaintedItem>
#include <QTimer>

class Monitor : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(bool live READ live NOTIFY statusChanged)
    Q_PROPERTY(bool publishing READ publishing NOTIFY statusChanged)
    Q_PROPERTY(QString message READ message NOTIFY statusChanged)
    Q_PROPERTY(bool registered READ registered NOTIFY statusChanged)
    Q_PROPERTY(bool outputConnected READ outputConnected NOTIFY statusChanged)
    Q_PROPERTY(bool selectionPreview READ selectionPreview WRITE setSelectionPreview NOTIFY statusChanged)
public:
    explicit Monitor(QQuickItem *parent = nullptr);
    ~Monitor() override;
    bool live() const { return live_; }
    bool registered() const { return registered_; }
    bool outputConnected() const { return outputConnected_; }
    bool publishing() const { return publishing_; }
    QString message() const { return message_; }
    bool selectionPreview() const { return selectionPreview_; }
    void setSelectionPreview(bool value);
    Q_INVOKABLE void togglePattern();
    void paint(QPainter *painter) override;
signals:
    void statusChanged();
private:
    void refresh();
    void log(const QString& event, const QString& detail = {}) const;
    QTimer timer_;
    std::jthread producer_;
    std::unique_ptr<cst::Reader> reader_;
    std::unique_ptr<cst::ConsumerActivity> consumerActivity_;
    cst::Frame frame_ = cst::Frame(cst::Pixels);
    bool live_{}, registered_{}, publishing_{}, outputConnected_{};
    std::wstring channel_;
    QString message_;
    int poll_{};
    bool selectionPreview_{};
};
