#pragma once
#include <QDateTime>
#include <QStringList>

struct Reminder {
    QString time;
    QString location;
    QDateTime start;
    QDateTime end;

    static Reminder parse(const QString &title, const QString &tag, const QString &body);
    bool valid() const { return !time.isEmpty(); }
    QString details(const QDateTime &now) const;
    QStringList buttons() const;
    static int snoozeMinutes(const QString &key);
};
