#pragma once
#include "graph.h"
#include "reminder.h"
#include <QLocalServer>
#include <QTimer>

class Tray : public QObject {
    Q_OBJECT
public:
    Tray();
    void listen();
    QByteArray snapshot() const { return payload; }
    bool dispatch(const QByteArray &action);
    void updateInbox(const QList<TrayEntry> &items);
    void updateCalendar(const QList<TrayEntry> &items);
    void setUnreadable(bool calendar, bool state);
    void clearSession();
    void received(const QString &title, const QString &message, const Reminder &reminder,
                  std::function<void()> click = {});
signals:
    void open(const QStringList &args);
    void openItem(const TrayEntry &entry, bool calendar);
    void hideRequested();
    void refreshRequested();
    void changed(const QByteArray &snapshot);
private:
    QLocalServer server;
    QByteArray payload;
    struct Target {
        TrayEntry entry;
        bool calendar;
    };
    QHash<QByteArray, Target> targets;
    QList<TrayEntry> mail, events, sessionMail, sessionEvents;
    bool mailUnreadable = false, calendarUnreadable = false;
    Graph *graph = nullptr;
    QTimer boundary;
    void rebuild();
    void connectAccount();
    void disconnectAccount();
};
