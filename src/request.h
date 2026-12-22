#pragma once
#include <QUrl>
#include <optional>

struct Request {
    QUrl url;
    bool compose = false;
    static Request parse(const QStringList &args);
};

bool outlookOrigin(const QUrl &url);

std::optional<bool> takePushOption(QStringList &args);
