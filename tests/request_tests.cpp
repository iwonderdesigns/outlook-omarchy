#include "notificationactions.h"
#include "reminder.h"
#include "request.h"
#include <QtTest>

class Requests : public QObject {
    Q_OBJECT
private slots:
    void pushOptions() {
        QStringList args{"calendar"};
        QVERIFY(!takePushOption(args).has_value());
        QCOMPARE(args, QStringList{"calendar"});
        args.prepend("--no-web-push");
        QCOMPARE(takePushOption(args), std::optional<bool>(false));
        QCOMPARE(Request::parse(args).url.path(), "/calendar/");
        args = {"--web-push", "compose", "--body", "--no-web-push"};
        QCOMPARE(takePushOption(args), std::optional<bool>(true));
        QCOMPARE(Request::parse(args).url.query(), "body=--no-web-push");
    }
    void destinations() {
        QCOMPARE(Request::parse({}).url, QUrl("https://outlook.office.com/mail/"));
        QCOMPARE(Request::parse({"calendar"}).url.path(), "/calendar/");
        QVERIFY(Request::parse({"compose"}).compose);
    }
    void encoding() {
        auto mail = Request::parse({"mailto:a+b@example.com?Subject=R%26D%20%2B%205%25&body=Hi%0A%C3%A9"});
        auto cli = Request::parse({"compose", "--to", "a+b@example.com", "--subject", "R&D + 5%", "--body", "Hi\né"});
        QVERIFY(mail.compose);
        QCOMPARE(mail.url, cli.url);
        QCOMPARE(mail.url.query(QUrl::FullyEncoded), "body=Hi%0A%C3%A9&subject=R%26D%20%2B%205%25&to=a%2Bb%40example.com");
    }
    void recipients() {
        auto req = Request::parse({"mailto:a@b?to=c@d&cc=e@f&bcc=g@h&attach=file:///tmp/x"});
        QCOMPARE(req.url.query(QUrl::FullyEncoded), "bcc=g%40h&cc=e%40f&to=a%40b%2Cc%40d");
    }
    void calendarDetails() {
        const QDateTime now(QDate(2026, 12, 22), QTime(9, 45));
        auto event = Reminder::parse("Weekly sync", "Weekly sync", "10:00 AM Room A & B");
        QVERIFY(event.valid());
        QCOMPARE(event.details(now), "Start time: 10:00 AM\nRoom A & B");
        QCOMPARE(event.buttons().size(), 8);
        for (int minutes : {5, 10, 15}) {
            const auto key = QString("snooze-%1").arg(minutes);
            QVERIFY(event.buttons().contains(key));
            QCOMPARE(Reminder::snoozeMinutes(key), minutes);
        }
        QCOMPARE(Reminder::snoozeMinutes("snooze-1"), 0);
        QCOMPARE(Reminder::snoozeMinutes("default"), 0);
        event.start = now.addSecs(900);
        event.end = event.start.addSecs(1800);
        QVERIFY(event.details(now).contains("in 15 min"));
        QVERIFY(event.details(now).contains(" – "));
        QVERIFY(event.details(now.addSecs(600)).contains("in 5 min"));
        QVERIFY(!event.details(event.start).contains("in 15 min"));
        QVERIFY(Reminder::parse("Call", "Call", "11:00 AM ").valid());
        QVERIFY(Reminder::parse("Call", "Call", "17:30").valid());
        QVERIFY(!Reminder::parse("Call", "Call", "99:99").valid());
        auto mail = Reminder::parse("Alex", "10:00 meeting", "10:00 meeting");
        QVERIFY(!mail.valid());
        QCOMPARE(mail.buttons(), QStringList({"default", "Open"}));
    }
    void notificationClicks() {
        struct Alert {
            Reminder reminder;
            int clicks = 0;
            int closes = 0;
            void click() { ++clicks; }
            void close() { ++closes; }
        };
        NotificationActions<Alert> actions;
        auto mail = std::make_shared<Alert>();
        auto reminder = std::make_shared<Alert>();
        reminder->reminder = Reminder::parse("Call", "Call", "10:00 AM");
        actions.track(19, mail);
        actions.track(20, reminder);
        int focused = 0;
        auto focus = [&] { ++focused; };
        QVERIFY(!actions.snooze(19));
        auto held = actions.snooze(20);
        QCOMPARE(held, reminder);
        actions.close(20);
        QCOMPARE(reminder->closes, 0);
        QVERIFY(!actions.snooze(20));
        actions.track(21, held);
        actions.invoke(21, "default", focus);
        QCOMPARE(reminder->clicks, 1);
        QCOMPARE(mail->clicks, 0);
        actions.close(21);
        actions.invoke(21, "default", focus);
        actions.invoke(19, "dismiss", focus);
        QCOMPARE(focused, 1);
        QCOMPARE(reminder->closes, 1);
        actions.invoke(19, "default", focus);
        QCOMPARE(mail->clicks, 1);
        QCOMPARE(focused, 2);
        QVERIFY(actions.forget(19));
        actions.close(19);
        QCOMPARE(mail->closes, 0);
    }
    void notificationOrigins() {
        QVERIFY(outlookOrigin(QUrl("https://outlook.cloud.microsoft/mail/")));
        QVERIFY(outlookOrigin(QUrl("https://outlook.cloud.microsoft:443")));
        QVERIFY(outlookOrigin(QUrl("https://outlook.office365.com")));
        QVERIFY(!outlookOrigin(QUrl("https://outlook.cloud.microsoft.example.org")));
        QVERIFY(!outlookOrigin(QUrl("https://other.cloud.microsoft")));
        QVERIFY(!outlookOrigin(QUrl("https://outlook.cloud.microsoft:8443")));
        QVERIFY(!outlookOrigin(QUrl("http://outlook.cloud.microsoft")));
    }
    void reject() {
        for (QString input : {"https://example.org", "mailto://bad", "mailto:x?subject=a%0Ab",
                              "mailto:x?subject=a&subject=b", "mailto:x%ZZ", "unknown"})
            QVERIFY(Request::parse({input}).url.isEmpty());
        QVERIFY(Request::parse({"compose", "--to"}).url.isEmpty());
        QVERIFY(!outlookOrigin(QUrl("https://outlook.office.com.example.org")));
        QVERIFY(!outlookOrigin(QUrl("http://outlook.office.com")));
        QVERIFY(outlookOrigin(QUrl("https://outlook.office.com/mail/")));
    }
};
QTEST_GUILESS_MAIN(Requests)
#include "request_tests.moc"
