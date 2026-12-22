#pragma once

#include <QHash>
#include <QString>
#include <memory>

// Keep each browser notification alive until the desktop or Outlook closes it.
template<class Notification>
class NotificationActions {
    QHash<uint, std::shared_ptr<Notification>> active;
public:
    void track(uint id, std::shared_ptr<Notification> item) {
        active.insert(id, std::move(item));
    }

    bool forget(uint id) {
        return active.remove(id);
    }

    std::shared_ptr<Notification> snooze(uint id) {
        auto item = active.value(id);
        if (!item || !item->reminder.valid())
            return {};
        return active.take(id);
    }

    void close(uint id) {
        if (auto item = active.take(id))
            item->close();
    }

    template<class Focus>
    void invoke(uint id, const QString &key, Focus focus) {
        auto item = active.value(id);
        if (item && key == "default") {
            focus();
            item->click();
        }
    }
};
