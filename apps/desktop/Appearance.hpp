#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>

class Appearance final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
public:
    explicit Appearance(const QString& settingsFile, const QString& previewTheme = {})
        : settings_(settingsFile,QSettings::IniFormat),
          persistent_(previewTheme.isEmpty()),
          theme_(normalized(persistent_ ? settings_.value("theme").toString() : previewTheme)) {}

    QString theme() const { return theme_; }
    void setTheme(const QString& value) {
        const auto next = normalized(value);
        if (next == theme_) return;
        theme_ = next;
        if (persistent_) {
            settings_.setValue("theme", theme_);
            settings_.sync();
        }
        emit themeChanged();
    }
signals:
    void themeChanged();
private:
    static QString normalized(const QString& value) {
        static const QStringList names{"slate", "midnight", "light", "warm"};
        return names.contains(value) ? value : names.front();
    }

    QSettings settings_;
    bool persistent_;
    QString theme_;
};
