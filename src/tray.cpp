#include "tray.h"
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QMessageBox>
#include <QUuid>
#include <algorithm>
#include <sys/stat.h>

Tray::Tray()
{
    boundary.setSingleShot(true);
    boundary.setTimerType(Qt::PreciseTimer);
    connect(&boundary, &QTimer::timeout, this, &Tray::rebuild);
    rebuild();
}

void Tray::listen()
{
    // Only the process that owns our single-instance D-Bus name calls listen().
    auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.startsWith('/')) {
        qWarning() << "No runtime directory for the Omarchy widget";
        return;
    }
    auto path = runtime + "/outlook-omarchy.sock";
    server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server, &QLocalServer::newConnection, this, [this] {
        while (auto peer = server.nextPendingConnection()) {
            peer->setReadBufferSize(256);
            connect(peer, &QLocalSocket::disconnected, peer, &QObject::deleteLater);
            connect(this, &Tray::changed, peer, [peer](const QByteArray &data) {
                if (peer->bytesToWrite() > 262144)
                    peer->abort();
                else
                    peer->write(data);
            });
            connect(peer, &QLocalSocket::readyRead, this, [this, peer] {
                while (peer->canReadLine()) {
                    if (!dispatch(peer->readLine().trimmed())) {
                        peer->abort();
                        return;
                    }
                }
                if (peer->bytesAvailable() >= peer->readBufferSize())
                    peer->abort();
            });
            peer->write(payload);
        }
    });
    struct stat info {};
    if (::lstat(QFile::encodeName(path).constData(), &info) == 0 && S_ISSOCK(info.st_mode))
        QLocalServer::removeServer(path);
    if (!server.listen(path))
        qWarning() << "Omarchy widget unavailable:" << server.errorString();
}

bool Tray::dispatch(const QByteArray &action)
{
    if (action == "open") emit open({});
    else if (action == "inbox" || action == "calendar" || action == "compose")
        emit open({QString::fromLatin1(action)});
    else if (action == "hide") emit hideRequested();
    else if (action == "refresh") {
        if (graph && graph->synced) graph->refresh();
        else emit refreshRequested();
    } else if (action == "connect" && !graph && qEnvironmentVariableIsSet("OUTLOOK_GRAPH_CLIENT_ID"))
        connectAccount();
    else if (action == "disconnect" && graph) disconnectAccount();
    else if (action == "quit") QTimer::singleShot(0, qApp, &QApplication::quit);
    else if (targets.contains(action)) {
        const auto target = targets.value(action);
        emit openItem(target.entry, target.calendar);
    }
    else return false;
    return true;
}

void Tray::clearSession()
{
    mail.clear();
    events.clear();
    sessionMail.clear();
    sessionEvents.clear();
    mailUnreadable = calendarUnreadable = false;
    rebuild();
}

void Tray::setUnreadable(bool calendar, bool state)
{
    auto &flag = calendar ? calendarUnreadable : mailUnreadable;
    if (flag == state) return;
    flag = state;
    // Do not present rows from the last good read as current.
    if (state)
        (calendar ? sessionEvents : sessionMail).clear();
    rebuild();
}

void Tray::updateInbox(const QList<TrayEntry> &items)
{
    sessionMail = items;
    // Once Outlook has rendered a delivery, its linked row replaces the
    // notification. Old notifications must not crowd out the next snapshot.
    mail.removeIf([&](const auto &alert) {
        return alert.time.secsTo(QDateTime::currentDateTime()) > 180 ||
            std::any_of(items.begin(), items.end(), [&](const auto &row) {
                return row.label == alert.label;
            });
    });
    rebuild();
}

void Tray::updateCalendar(const QList<TrayEntry> &items)
{
    sessionEvents = items;
    rebuild();
}

void Tray::received(const QString &title, const QString &message, const Reminder &reminder,
                    std::function<void()> click)
{
    const auto now = QDateTime::currentDateTime();
    if (reminder.valid()) {
        auto start = reminder.start;
        if (!start.isValid()) {
            start = TrayData::reminderStart(reminder.time, now);
            // A clock without a date can only be used for a near-term reminder.
            if (!start.isValid() || start >= now.addSecs(3600))
                return;
        }
        events.removeIf([&](const auto &e) { return e.time == start && e.label == title; });
        events.append({title, start, {}, {}, click});
    } else {
        mail.prepend({title + " — " + message, now, {}, {}, click});
        if (mail.size() > 5)
            mail.removeLast();
    }
    rebuild();
    if (graph && graph->synced)
        graph->refresh();
}

void Tray::rebuild()
{
    const auto now = QDateTime::currentDateTime();
    events.removeIf([&](const auto &e) { return e.time < now; });
    const bool synced = graph && graph->synced;
    auto schedule = synced ? graph->events : sessionEvents;
    auto inbox = synced ? graph->mail : sessionMail;
    if (!synced) {
        for (const auto &event : events) {
            if (std::none_of(schedule.begin(), schedule.end(), [&](const auto &existing) {
                    return existing.time == event.time && existing.label == event.label;
                }))
                schedule.append(event);
        }
        // Link matching alerts to their rendered conversation without losing
        // a new arrival while the inbox is still updating.
        for (auto it = mail.crbegin(); it != mail.crend(); ++it) {
            auto match = std::find_if(inbox.begin(), inbox.end(), [&](const auto &row) {
                return row.label == it->label;
            });
            if (match == inbox.end())
                inbox.prepend(*it);
        }
        inbox = inbox.mid(0, 5);
    }
    const auto soon = TrayData::nextHour(schedule, now);
    boundary.stop();
    for (const auto &event : schedule) {
        const auto ms = now.msecsTo(event.time);
        if (ms < 0) continue;
        const int delay = int(qMin<qint64>(86400000, (ms >= 3600000 ? ms - 3600000 : ms) + 100));
        if (!boundary.isActive() || delay < boundary.remainingTime())
            boundary.start(delay);
    }

    // Give the shell opaque handles, never raw URLs or executable commands.
    // Preserve handles for unchanged entries and discard obsolete ones.
    QHash<QByteArray, Target> current;
    auto rows = [&](const QList<TrayEntry> &entries, bool calendar) {
        QJsonArray result;
        for (const auto &entry : entries) {
            QByteArray key;
            for (auto it = targets.cbegin(); it != targets.cend(); ++it) {
                const auto &old = it->entry;
                if (it->calendar == calendar && old.link == entry.link &&
                    old.label == entry.label && old.time == entry.time && !current.contains(it.key())) {
                    key = it.key();
                    break;
                }
            }
            if (key.isEmpty())
                key = QUuid::createUuid().toByteArray(QUuid::Id128);
            current.insert(key, {entry, calendar});
            result.append(QJsonObject{{"label", TrayData::displayText(entry.label)},
                                      {"action", QString::fromLatin1(key)},
                                      {"time", entry.time.isValid() ? entry.time.toMSecsSinceEpoch() : 0}});
            if (result.size() == 24) break;
        }
        return result;
    };
    const auto graphState = graph ? (synced ? "connected" : "pending") :
        (qEnvironmentVariableIsSet("OUTLOOK_GRAPH_CLIENT_ID") ? "available" : "off");
    QJsonObject state{{"mail", rows(inbox, false)}, {"events", rows(soon, true)},
                      {"graph", graphState}, {"inboxRead", synced || !sessionMail.isEmpty()},
                      {"calendarRead", synced || !sessionEvents.isEmpty()},
                      {"inboxChanged", !synced && mailUnreadable},
                      {"calendarChanged", !synced && calendarUnreadable}};
    targets = std::move(current);
    auto data = QJsonDocument(state).toJson(QJsonDocument::Compact) + '\n';
    if (payload != data) {
        payload = data;
        emit changed(payload);
    }
}

void Tray::disconnectAccount()
{
    if (!graph)
        return;
    graph->disconnect(this);
    graph->deleteLater();
    graph = nullptr;
    QTimer::singleShot(0, this, &Tray::rebuild);
}

void Tray::connectAccount()
{
    if (graph)
        return;
    auto id = qEnvironmentVariable("OUTLOOK_GRAPH_CLIENT_ID").trimmed();
    const auto tenant = qEnvironmentVariable("OUTLOOK_GRAPH_TENANT", "organizations").trimmed();
    if (QUuid(id).isNull() || (tenant != "organizations" && QUuid(tenant).isNull())) {
        QMessageBox::warning(nullptr, "Outlook Omarchy", "Use a valid application ID and tenant GUID.");
        return;
    }
    graph = new Graph(this);
    connect(graph, &Graph::updated, this, &Tray::rebuild);
    connect(graph, &Graph::failed, this, [this](const QString &reason) {
        disconnectAccount();
        QMessageBox::warning(nullptr, "Outlook Omarchy", reason);
    });
    connect(graph, &Graph::signIn, this, [this](const QString &code) {
        auto dialog = new QMessageBox(QMessageBox::Information, "Connect Microsoft Graph",
            "Sign in with the same work account as Outlook.<br>"
            "Enter this code at <a href='https://microsoft.com/devicelogin'>microsoft.com/devicelogin</a>"
            "<p><b>" + code.toHtmlEscaped() + "</b></p>", QMessageBox::Cancel);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setTextFormat(Qt::RichText);
        dialog->setTextInteractionFlags(Qt::TextBrowserInteraction);
        connect(dialog, &QMessageBox::finished, graph, [this] { disconnectAccount(); });
        connect(graph, &Graph::updated, dialog, &QObject::deleteLater);
        connect(graph, &QObject::destroyed, dialog, &QObject::deleteLater);
        dialog->show();
    });
    graph->start(id, tenant);
    QTimer::singleShot(0, this, &Tray::rebuild);
}
