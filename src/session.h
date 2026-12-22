#pragma once
#include "traydata.h"
#include <QPointer>
#include <QTimer>
#include <QWebEngineView>

class Session : public QObject {
    Q_OBJECT
public:
    Session();
    void attach(QWebEngineView *view);
    void refresh();
signals:
    void inboxReady(const QList<TrayEntry> &entries);
    void calendarReady(const QList<TrayEntry> &entries);
    void reset();
private:
    QPointer<QWebEngineView> primary;
    QPointer<QWebEngineView> calendar;
    QTimer timer;
    QString script;
    QUrl origin;
    QDate displayedDay;
    QList<TrayEntry> events;
    void scan(QWebEngineView *view);
    void showDay(QDate date);
    void clear();
};
