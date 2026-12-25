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
    void selectItem(const TrayEntry &entry, bool calendarItem);
signals:
    void selected();
    void openDetail(const QUrl &link);
    void inboxReady(const QList<TrayEntry> &entries);
    void calendarReady(const QList<TrayEntry> &entries);
    void unreadable(bool calendar, bool state);
    void reset();
private:
    QPointer<QWebEngineView> primary;
    QPointer<QWebEngineView> calendar;
    QTimer timer;
    QString script;
    QUrl origin;
    QDate displayedDay;
    QList<TrayEntry> events;
    int misses[2] = {};
    bool recognize(bool calendar, bool readable);
    void scan(QWebEngineView *view);
    void showDay(QDate date);
    void clear();
};
