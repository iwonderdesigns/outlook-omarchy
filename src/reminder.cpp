#include "reminder.h"
#include <QLocale>
#include <QRegularExpression>

static constexpr int intervals[] = {5, 10, 15};

Reminder Reminder::parse(const QString &title, const QString &tag, const QString &body)
{
    // Outlook tags reminders with the event title and mail with the subject.
    if (tag.isEmpty() || tag != title || body.trimmed() == tag)
        return {};
    static const QRegularExpression pattern(
        R"(^((?:[01]?\d|2[0-3]):[0-5]\d(?:\s*[AP]M\b)?)(?:\s+(.+))?$)",
        QRegularExpression::CaseInsensitiveOption);
    auto match = pattern.match(body.simplified());
    if (!match.hasMatch())
        return {};
    auto location = match.captured(2);
    if (location == "undefined" || location == "null")
        location.clear();
    return {match.captured(1), location, {}, {}};
}

QString Reminder::details(const QDateTime &now) const
{
    QString line = "Start time: " + time;
    if (start.isValid()) {
        const auto locale = QLocale::system();
        line = start.date() == now.date() ? "Today" : locale.toString(start.date(), "ddd, MMM d");
        line += " · " + locale.toString(start.time(), QLocale::ShortFormat);
        if (end > start && end.date() == start.date())
            line += " – " + locale.toString(end.time(), QLocale::ShortFormat);
        const auto seconds = now.secsTo(start);
        if (seconds > 0 && seconds <= 3600)
            line += QString(" · in %1 min").arg((seconds + 59) / 60);
    }
    if (!location.isEmpty())
        line += "\n" + location;
    return line;
}

QStringList Reminder::buttons() const
{
    QStringList result{"default", "Open"};
    if (valid()) {
        for (int minutes : intervals)
            result << QString("snooze-%1").arg(minutes) << QString("Snooze %1m").arg(minutes);
    }
    return result;
}

int Reminder::snoozeMinutes(const QString &key)
{
    for (int minutes : intervals)
        if (key == QString("snooze-%1").arg(minutes))
            return minutes;
    return 0;
}
