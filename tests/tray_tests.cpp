#include "tray.h"
#include <QJsonObject>
#include <QtTest>

class TrayTests : public QObject {
    Q_OBJECT
private slots:
    void sessionLinks() {
        const QUrl source("https://outlook.cloud.microsoft/mail/?old=1#part");
        const QVariantMap row{{"id", "a/b+?"}, {"label", "Alex — Review"}, {"start", 1797926400000LL}};
        QVariantMap data{{"kind", "mail"}, {"items", QVariantList{row}}};
        auto entries = TrayData::snapshot(data, source);
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().itemId, "a/b+?");
        QCOMPARE(entries.first().link.toEncoded(), "https://outlook.cloud.microsoft/mail/id/a%2Fb%2B%3F");
        QVERIFY(TrayData::snapshot(data, QUrl("https://example.org")).isEmpty());
        data["kind"] = "calendar";
        entries = TrayData::snapshot(data, QUrl("https://outlook.office.com/calendar/view/day"));
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().time.toMSecsSinceEpoch(), 1797926400000LL);
        QVERIFY(entries.first().link.path().startsWith("/calendar/item/"));
    }
    void rollingHour() {
        QDateTime now(QDate(2026, 12, 22), QTime(23, 40));
        const QList<TrayEntry> items{
            {"Later", now.addSecs(3599), {}}, {"Past", now.addSecs(-1), {}},
            {"Boundary", now.addSecs(3600), {}}, {"Now", now, {}}
        };
        const auto matches = TrayData::nextHour(items, now);
        QCOMPARE(matches.size(), 2);
        QCOMPARE(matches[0].label, "Now");
        QCOMPARE(matches[1].label, "Later");
        QCOMPARE(TrayData::reminderStart("12:10 AM", now), now.addSecs(1800));
        QCOMPARE(TrayData::reminderStart("23:55", now), now.addSecs(900));
        QVERIFY(!TrayData::reminderStart("invalid", now).isValid());
    }
    void graphCalendar() {
        const QJsonObject event{{"subject", "Meet"},
             {"start", QJsonObject{{"dateTime", "2026-12-22T12:00:00.0000000"}, {"timeZone", "UTC"}}},
             {"webLink", "https://outlook.office365.com/owa/?itemid=123"}};
        auto cancelled = event, allDay = event, declined = event;
        cancelled["isCancelled"] = true;
        allDay["isAllDay"] = true;
        declined["responseStatus"] = QJsonObject{{"response", "declined"}};
        auto entries = TrayData::calendar({event, cancelled, allDay, declined});
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().time.toUTC().toString(Qt::ISODate), "2026-12-22T12:00:00Z");
        QCOMPARE(entries.first().link.host(), "outlook.office365.com");
    }
    void graphMail() {
        const QJsonObject item{{"subject", "R&D\nsummary"},
             {"from", QJsonObject{{"emailAddress", QJsonObject{{"name", "Alex"}}}}},
             {"webLink", "https://outlook.office.com.example.org/"}};
        auto entries = TrayData::inbox({item, item, item, item, item, item});
        QCOMPARE(entries.size(), 5);
        QVERIFY(entries.first().link.isEmpty());
        QCOMPARE(TrayData::displayText(entries.first().label), "Alex — R&D summary");
    }
    void popup() {
        Tray tray;
        QSignalSpy open(&tray, &Tray::open);
        QSignalSpy hide(&tray, &Tray::hideRequested);
        QSignalSpy refresh(&tray, &Tray::refreshRequested);
        QVERIFY(tray.dispatch("open"));
        QCOMPARE(open.takeFirst().first().toStringList(), QStringList{});
        QVERIFY(tray.dispatch("hide"));
        QCOMPARE(hide.count(), 1);
        QVERIFY(tray.dispatch("refresh"));
        QCOMPARE(refresh.count(), 1);
        QVERIFY(!tray.dispatch("https://example.org"));
        QVERIFY(!tray.dispatch("open; quit"));
        QSignalSpy items(&tray, &Tray::openItem);
        int clicked = -1;
        for (int i = 0; i < 7; ++i)
            tray.received("Alex", QString::number(i), {}, [&, i] { clicked = i; });
        Reminder event{"12:00", {}, QDateTime::currentDateTime().addSecs(1800), {}};
        tray.received("Design review", "", event);
        tray.received("Design review", "", event);
        auto data = QJsonDocument::fromJson(tray.snapshot()).object();
        auto messages = data["mail"].toArray();
        QCOMPARE(messages.size(), 5);
        QCOMPARE(messages.first().toObject()["label"].toString(), "Alex — 6");
        QCOMPARE(data["events"].toArray().size(), 1);
        QVERIFY(tray.dispatch(data["events"].toArray().first().toObject()["action"].toString().toLatin1()));
        auto selected = items.takeFirst();
        QVERIFY(selected.last().toBool());
        QCOMPARE(selected.first().value<TrayEntry>().label, "Design review");
        auto alert = messages.at(1).toObject()["action"].toString().toLatin1();
        QVERIFY(tray.dispatch(alert));
        selected = items.takeFirst();
        QVERIFY(!selected.last().toBool());
        auto entry = selected.first().value<TrayEntry>();
        QVERIFY(entry.clickNotification);
        entry.clickNotification();
        QCOMPARE(clicked, 5);
        QVERIFY(open.isEmpty());
        QVERIFY(tray.dispatch("calendar"));
        QCOMPARE(open.takeFirst().first().toStringList(), QStringList{"calendar"});

        tray.clearSession();
        const QUrl link("https://outlook.cloud.microsoft/mail/id/123");
        tray.updateInbox({{"Taylor — <img src='file:///secret'>", {}, link}});
        QVERIFY(!tray.dispatch(alert));
        QVERIFY(!tray.snapshot().contains("outlook.cloud.microsoft"));
        QCOMPARE(tray.snapshot().count('\n'), 1);
        auto row = QJsonDocument::fromJson(tray.snapshot()).object()["mail"].toArray().first().toObject();
        auto handle = row["action"].toString().toLatin1();
        QCOMPARE(handle.size(), 32);
        QVERIFY(tray.dispatch(handle));
        QCOMPARE(items.first().first().value<TrayEntry>().link, link);
        tray.clearSession();
        QVERIFY(!tray.dispatch(handle));
        QVERIFY(!tray.snapshot().contains("Taylor"));

        tray.updateInbox({{"Taylor — Hello", {}, link}});
        tray.setUnreadable(false, true);
        data = QJsonDocument::fromJson(tray.snapshot()).object();
        QVERIFY(data["inboxChanged"].toBool());
        QVERIFY(!data["calendarChanged"].toBool());
        QVERIFY(data["mail"].toArray().isEmpty());
        tray.setUnreadable(false, false);
        QVERIFY(!QJsonDocument::fromJson(tray.snapshot()).object()["inboxChanged"].toBool());
    }
};
QTEST_MAIN(TrayTests)
#include "tray_tests.moc"
