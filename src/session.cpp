#include "session.h"
#include "request.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QWebEngineScript>

Session::Session()
{
    QFile file(":/src/session.js");
    if (file.open(QIODevice::ReadOnly))
        script = QString::fromUtf8(file.readAll());
    else
        qWarning() << "Outlook tray reader unavailable";
    timer.setInterval(120000);
    connect(&timer, &QTimer::timeout, this, &Session::refresh);
}

void Session::clear()
{
    timer.stop();
    origin.clear();
    events.clear();
    misses[0] = misses[1] = 0;
    if (calendar) {
        calendar->deleteLater();
        calendar.clear();
    }
    emit reset();
}

void Session::attach(QWebEngineView *view)
{
    primary = view;
    connect(view, &QWebEngineView::urlChanged, this, [this, view](const QUrl &url) {
        if (primary != view) return;
        if (!outlookOrigin(url)) {
            clear();
            return;
        }
        QTimer::singleShot(2000, view, [this, view] {
            if (view == primary) scan(view);
        });
    });
    connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok) {
        if (!ok || primary != view || !outlookOrigin(view->url())) return;
        const auto site = view->url().adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
        if (site != origin) {
            clear();
            origin = site;
        }
        timer.start();
        refresh();
        QTimer::singleShot(6000, view, [this, view] {
            if (view == primary) scan(view);
        });
    });
    connect(view, &QObject::destroyed, this, [this] {
        if (!primary) clear();
    });
}

void Session::showDay(QDate date)
{
    if (!calendar) {
        // Give Outlook a real layout viewport without mapping a Wayland window.
        auto view = new QWebEngineView(primary->page()->profile());
        calendar = view;
        view->setAttribute(Qt::WA_DontShowOnScreen);
        view->setAttribute(Qt::WA_ShowWithoutActivating);
        view->setAttribute(Qt::WA_QuitOnClose, false);
        view->resize(1240, 1500);
        view->page()->setAudioMuted(true);
        connect(view, &QWebEngineView::loadFinished, this, [this, view](bool ok) {
            if (calendar != view || !ok) return;
            for (int delay : {1800, 7500})
                QTimer::singleShot(delay, view, [this, view] {
                    if (calendar == view) scan(view);
                });
        });
        view->show();
    }
    displayedDay = date;
    QUrl url = origin;
    url.setPath("/calendar/view/day/" + date.toString("yyyy/M/d"));
    calendar->load(url);
}

void Session::refresh()
{
    if (!primary || !outlookOrigin(primary->url()) || origin.isEmpty()) return;
    scan(primary);
    const auto today = QDate::currentDate();
    if (!calendar || displayedDay != today || !outlookOrigin(calendar->url()))
        showDay(today);
    else
        scan(calendar);
}

void Session::selectItem(const TrayEntry &entry, bool calendarItem)
{
    auto fallback = [this, entry] {
        if (!entry.link.isEmpty()) {
            emit openDetail(entry.link);
            return;
        }
        emit selected();
        if (entry.clickNotification)
            entry.clickNotification();
    };
    if (!primary || !outlookOrigin(primary->url()) || script.isEmpty() ||
        (!entry.link.isEmpty() && (entry.itemId.isEmpty() || entry.link.host() != primary->url().host()))) {
        fallback();
        return;
    }
    const QJsonObject target{{"id", entry.itemId}, {"calendar", calendarItem},
                             {"label", entry.label}, {"start", entry.time.toMSecsSinceEpoch()}};
    const auto args = QJsonDocument(target).toJson(QJsonDocument::Compact);
    primary->page()->runJavaScript(script + "(" + QString::fromUtf8(args) + ")",
        QWebEngineScript::ApplicationWorld, [self = QPointer(this), view = primary, fallback](const QVariant &result) {
            if (!self || !view || view != self->primary || !result.isValid()) return;
            if (result.toBool())
                emit self->selected();
            else
                fallback();
        });
}

bool Session::recognize(bool calendarView, bool readable)
{
    // A page can be half rendered while loading. Warn after three misses.
    auto &count = misses[calendarView];
    if (readable) {
        count = 0;
        emit unreadable(calendarView, false);
    } else if (++count == 3) {
        qWarning() << "Outlook layout not recognized:" << (calendarView ? "calendar" : "inbox");
        emit unreadable(calendarView, true);
    }
    return readable;
}

void Session::scan(QWebEngineView *view)
{
    const auto url = view->url();
    if (!outlookOrigin(url) || origin.host() != url.host() || script.isEmpty()) return;
    const bool background = view == calendar;
    const auto day = displayedDay;
    view->page()->runJavaScript(script + "()", QWebEngineScript::ApplicationWorld,
        [self = QPointer(this), view = QPointer(view), url, day, background](const QVariant &value) {
            if (!self || !view || !value.isValid() || view->url() != url ||
                self->origin.host() != url.host()) return;
            const auto snapshot = value.toMap();
            const auto kind = snapshot.value("kind").toString();
            const auto items = TrayData::snapshot(snapshot, url);
            const bool readable = !snapshot.value("unrecognized").toBool();
            if (!background && view == self->primary && kind == "mail") {
                if (!self->recognize(false, readable)) return;
                emit self->inboxReady(items);
            } else if (background && view == self->calendar && kind == "calendar" && day == self->displayedDay) {
                if (!self->recognize(true, readable)) return;
                const auto now = QDateTime::currentDateTime();
                self->events.removeIf([&](const auto &e) {
                    return e.time.date() == day || e.time < now;
                });
                for (const auto &item : items)
                    if (item.time.date() == day && item.time >= now)
                        self->events.append(item);
                emit self->calendarReady(self->events);
                if (day == now.date() && now.addSecs(3600).date() != day)
                    self->showDay(day.addDays(1));
            }
        });
}
