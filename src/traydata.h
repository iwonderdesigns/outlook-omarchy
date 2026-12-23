#pragma once
#include <QDateTime>
#include <functional>
#include <QJsonArray>
#include <QUrl>
#include <QVariantMap>

struct TrayEntry {
    QString label;
    QDateTime time;
    QUrl link;
    QString itemId = {};
    std::function<void()> clickNotification = {};
};

namespace TrayData {
QList<TrayEntry> snapshot(const QVariantMap &snapshot, const QUrl &source);
QString displayText(QString text);
QList<TrayEntry> inbox(const QJsonArray &rows);
QList<TrayEntry> calendar(const QJsonArray &rows);
QList<TrayEntry> nextHour(const QList<TrayEntry> &entries, const QDateTime &now);
QDateTime reminderStart(const QString &clock, const QDateTime &now);
}
