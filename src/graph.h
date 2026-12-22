#pragma once
#include "traydata.h"
#include <QNetworkAccessManager>
#include <QTimer>

class Graph : public QObject {
    Q_OBJECT
public:
    explicit Graph(QObject *parent);
    void start(const QString &clientId, const QString &tenant);
    void refresh();
    QList<TrayEntry> mail;
    QList<TrayEntry> events;
    bool synced = false;
    bool busy = false;
signals:
    void signIn(const QString &code);
    void updated();
    void failed(const QString &message);
private:
    QNetworkAccessManager network;
    QTimer timer;
    QString appId, endpoint, deviceCode, refreshToken;
    QByteArray token;
    QDateTime deadline;
    int interval = 5;
    void authorize(const QString &grant);
    void schedulePoll();
    void read(const QString &path, bool calendar, QList<TrayEntry> batch = {});
};
