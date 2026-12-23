#include "traydata.h"
#include <QTimeZone>
#include "request.h"
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>

QString TrayData::displayText(QString text)
{
    static const QRegularExpression controls("[\\x{202a}-\\x{202e}\\x{2066}-\\x{2069}]");
    text = text.remove(controls).simplified();
    if (text.size() > 160)
        text = text.left(159) + "…";
    return text;
}

static QUrl webLink(const QJsonObject &row)
{
    QUrl link(row["webLink"].toString());
    return outlookOrigin(link) && link.userInfo().isEmpty() ? link : QUrl{};
}

QList<TrayEntry> TrayData::inbox(const QJsonArray &rows)
{
    QList<TrayEntry> entries;
    for (const auto &value : rows) {
        const auto row = value.toObject();
        const auto from = row["from"].toObject()["emailAddress"].toObject();
        auto sender = from["name"].toString();
        if (sender.isEmpty())
            sender = from["address"].toString();
        auto subject = row["subject"].toString();
        entries.append({sender + " — " + (subject.isEmpty() ? "(No subject)" : subject),
                        QDateTime::fromString(row["receivedDateTime"].toString(), Qt::ISODate), webLink(row)});
        if (entries.size() == 5)
            break;
    }
    return entries;
}

QList<TrayEntry> TrayData::calendar(const QJsonArray &rows)
{
    QList<TrayEntry> entries;
    for (const auto &value : rows) {
        const auto row = value.toObject();
        if (row["isCancelled"].toBool() || row["isAllDay"].toBool() ||
            row["responseStatus"].toObject()["response"] == "declined")
            continue;
        const auto start = row["start"].toObject();
        auto stamp = start["dateTime"].toString();
        if (start["timeZone"] == "UTC" && !stamp.endsWith('Z'))
            stamp += 'Z';
        auto time = QDateTime::fromString(stamp, Qt::ISODate);
        if (time.isValid())
            entries.append({row["subject"].toString("Calendar event"), time.toLocalTime(), webLink(row)});
    }
    return entries;
}

QList<TrayEntry> TrayData::nextHour(const QList<TrayEntry> &entries, const QDateTime &now)
{
    QList<TrayEntry> matching;
    for (const auto &entry : entries)
        if (entry.time >= now && entry.time < now.addSecs(3600))
            matching.append(entry);
    std::sort(matching.begin(), matching.end(), [](const auto &a, const auto &b) { return a.time < b.time; });
    return matching;
}

QDateTime TrayData::reminderStart(const QString &clock, const QDateTime &now)
{
    auto time = QTime::fromString(clock.simplified().toUpper(), "h:mm AP");
    if (!time.isValid())
        time = QTime::fromString(clock, "H:mm");
    if (!time.isValid())
        return {};
    QDateTime start(now.date(), time, now.timeRepresentation());
    return start < now ? start.addDays(1) : start;
}

QList<TrayEntry> TrayData::snapshot(const QVariantMap &snapshot, const QUrl &source)
{
    if (!outlookOrigin(source) || !source.userInfo().isEmpty()) return {};
    const auto kind = snapshot.value("kind").toString();
    const bool calendar = kind == "calendar";
    if (!calendar && kind != "mail") return {};
    QList<TrayEntry> items;
    const auto rows = snapshot.value("items").toList();
    for (const auto &value : rows) {
        const auto row = value.toMap();
        auto id = row.value("id").toString();
        const auto title = row.value("label").toString().simplified();
        if (id.isEmpty() || id.size() > 2048 || id == "." || id == ".." || title.isEmpty())
            continue;
        QDateTime time;
        if (calendar) {
            auto stamp = row.value("start").toLongLong();
            if (stamp <= 0) continue;
            time = QDateTime::fromMSecsSinceEpoch(stamp);
        }
        auto link = source.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment);
        const QString path = calendar ? "/calendar/item/" : "/mail/id/";
        link.setPath(path + QUrl::toPercentEncoding(id), QUrl::StrictMode);
        items.append({title, time, link, id});
        if (!calendar && items.size() == 5) break;
    }
    return items;
}
