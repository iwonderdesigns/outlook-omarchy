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
    void clearSession();
    void received(const QString &title, const QString &message, const Reminder &reminder);
signals:
    void open(const QStringList &args);
    void openLink(const QUrl &url);
    void hideRequested();
    void refreshRequested();
    void changed(const QByteArray &snapshot);
private:
    QLocalServer server;
    QByteArray payload;
    QHash<QByteArray, QUrl> links;
    QList<TrayEntry> mail, events, sessionMail, sessionEvents;
    Graph *graph = nullptr;
    QTimer boundary;
    void rebuild();
    void connectAccount();
    void disconnectAccount();
};
