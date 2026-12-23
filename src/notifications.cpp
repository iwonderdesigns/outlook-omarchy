#include "notifications.h"
#include "request.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QTimer>
#include <QUuid>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QtDBus>

static const QString service = "org.freedesktop.Notifications";
static const QString path = "/org/freedesktop/Notifications";

static void dismiss(uint id)
{
    auto call = QDBusMessage::createMethodCall(service, path, service, "CloseNotification");
    QDBusConnection::sessionBus().asyncCall(call << id);
}

Notifications::Notifications()
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(service, path, service, "ActionInvoked", this, SLOT(action(uint,QString)));
    bus.connect(service, path, service, "NotificationClosed", this, SLOT(closed(uint,uint)));
}

void Notifications::present(std::unique_ptr<QWebEngineNotification> notification, QWebEnginePage *page)
{
    if (!outlookOrigin(notification->origin()))
        return;
    auto item = std::make_shared<Alert>();
    item->web = std::move(notification);
    auto &web = *item->web;
    item->reminder = Reminder::parse(web.title(), web.tag(), web.message());
    connect(&web, &QWebEngineNotification::closed, this, [this, weak = std::weak_ptr(item)] {
        if (auto alert = weak.lock()) {
            alert->cancelled = true;
            if (actions.forget(alert->desktopId))
                dismiss(alert->desktopId);
        }
    }, Qt::QueuedConnection);

    if (!item->reminder.valid() || !page || !outlookOrigin(page->url()) ||
        page->url().host() != web.origin().host()) {
        deliver(item);
        return;
    }

    // Qt exposes title/body/tag but not the service worker's notification data.
    // Ask for dates from just this reminder. Never delay delivery indefinitely.
    const auto key = QUuid::createUuid().toString(QUuid::Id128);
    const auto args = QJsonDocument(QJsonArray{key, web.tag(), web.message()}).toJson(QJsonDocument::Compact);
    const auto lookup = QStringLiteral(R"(
        (([key, tag, body]) => {
            if (!navigator.serviceWorker) return;
            const slot = globalThis[key] = {};
            navigator.serviceWorker.getRegistrations().then(async registrations => {
                const groups = await Promise.all(registrations.map(r => r.getNotifications({tag})));
                const matches = groups.flat().filter(n => n.title === tag && n.body === body && n.data?.StartDate);
                if (matches.length !== 1) return;
                const data = matches[0].data;
                slot.dates = [Date.parse(data.StartDate), Date.parse(data.EndDate) || 0];
            }).catch(() => {});
        })(%1)
    )").arg(QString::fromUtf8(args));
    page->runJavaScript(lookup, QWebEngineScript::ApplicationWorld);
    QTimer::singleShot(450, this, [this, item, page = QPointer(page), key] {
        if (!page) {
            deliver(item);
            return;
        }
        const auto read = QStringLiteral("(() => {const d = globalThis['%1']?.dates; "
                                         "delete globalThis['%1']; return d;})()").arg(key);
        page->runJavaScript(read, QWebEngineScript::ApplicationWorld,
            [self = QPointer(this), item](const QVariant &result) {
                if (!self)
                    return;
                auto dates = result.toList();
                if (dates.value(0).toLongLong() > 0)
                    item->reminder.start = QDateTime::fromMSecsSinceEpoch(dates[0].toLongLong());
                if (dates.value(1).toLongLong() > 0)
                    item->reminder.end = QDateTime::fromMSecsSinceEpoch(dates[1].toLongLong());
                self->deliver(item);
            });
    });
}

void Notifications::deliver(Item item, bool repeated)
{
    if (item->cancelled)
        return;
    const auto &reminder = item->reminder;
    const auto tag = item->web->tag();
    if (!repeated && tag != "outlook-omarchy-test" && tag != "Calendar reminder test" &&
        (reminder.valid() || tag == item->web->message()))
        emit received(item->web->title(), item->web->message(), reminder, [weak = std::weak_ptr(item)] {
            if (auto alert = weak.lock(); alert && !alert->cancelled)
                alert->click();
        });
    const auto body = reminder.valid() ? reminder.details(QDateTime::currentDateTime()) : item->web->message();
    auto call = QDBusMessage::createMethodCall(service, path, service, "Notify");
    call << "Outlook Omarchy" << 0u << "outlook-omarchy" << item->web->title()
         << body.toHtmlEscaped() << reminder.buttons()
         << QVariantMap{{"desktop-entry", "outlook-omarchy"}} << (reminder.valid() ? 30000 : -1);
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, item, repeated] {
        watcher->deleteLater();
        QDBusPendingReply<uint> reply = *watcher;
        if (reply.isError()) {
            qWarning() << reply.error().message();
            item->close();
            return;
        }
        const auto id = reply.value();
        if (item->cancelled) {
            dismiss(id);
            return;
        }
        qInfo() << "Desktop accepted notification" << id;
        item->desktopId = id;
        actions.track(id, item);
        if (!repeated)
            item->web->show();
    });
}

void Notifications::action(uint id, const QString &key)
{
    if (const int minutes = Reminder::snoozeMinutes(key)) {
        // Detach before the desktop closes this banner so the original event
        // stays clickable when it is shown again.
        if (auto item = actions.snooze(id)) {
            item->desktopId = 0;
            dismiss(id);
            qInfo() << "Snoozed reminder for" << minutes << "minutes";
            QTimer::singleShot(std::chrono::minutes(minutes), Qt::PreciseTimer, this,
                               [this, item] { deliver(item, true); });
        }
        return;
    }
    actions.invoke(id, key, [this, id] {
        qInfo() << "Forwarding notification click to Outlook" << id;
        emit activated();
    });
}

void Notifications::closed(uint id, uint)
{
    actions.close(id);
}
