#pragma once
#include "notificationactions.h"
#include "reminder.h"
#include <QWebEngineNotification>
#include <memory>
#include <functional>

class QWebEnginePage;

class Notifications : public QObject {
    Q_OBJECT
public:
    Notifications();
    void present(std::unique_ptr<QWebEngineNotification> notification, QWebEnginePage *page);
signals:
    void activated();
    void received(const QString &title, const QString &message, const Reminder &reminder,
                  std::function<void()> click);
private slots:
    void action(uint id, const QString &key);
    void closed(uint id, uint reason);
private:
    struct Alert {
        std::shared_ptr<QWebEngineNotification> web;
        Reminder reminder;
        uint desktopId = 0;
        bool cancelled = false;
        void close() { web->close(); }
        void click() { web->click(); }
    };
    using Item = std::shared_ptr<Alert>;
    void deliver(Item item, bool repeated = false);
    NotificationActions<Alert> actions;
};
