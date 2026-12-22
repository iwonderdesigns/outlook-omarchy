#include "request.h"
#include <QMap>
#include <QUrlQuery>

bool outlookOrigin(const QUrl &url)
{
    return url.isValid() && url.scheme() == "https" && url.port(443) == 443 &&
           (url.host() == "outlook.office.com" || url.host() == "outlook.office365.com" ||
            url.host() == "outlook.cloud.microsoft");
}

Request Request::parse(const QStringList &args)
{
    const QString base = "https://outlook.office.com/";
    if (args.isEmpty() || args == QStringList{"inbox"})
        return {QUrl(base + "mail/")};
    if (args == QStringList{"calendar"})
        return {QUrl(base + "calendar/")};

    QMap<QString, QStringList> fields;
    const QStringList allowed{"to", "cc", "bcc", "subject", "body"};
    if (args.first() == "compose") {
        for (int i = 1; i < args.size(); i += 2) {
            const auto key = args[i].mid(2);
            if (!args[i].startsWith("--") || !allowed.contains(key) || i + 1 >= args.size())
                return {};
            fields[key].append(args[i + 1]);
        }
    } else {
        const QUrl uri(args.first(), QUrl::StrictMode);
        if (args.size() != 1 || !uri.isValid() || uri.scheme() != "mailto" ||
            uri.hasFragment() || args.first().mid(7).startsWith('/'))
            return {};
        if (!uri.path().isEmpty())
            fields["to"].append(uri.path(QUrl::FullyDecoded));
        for (const auto &[name, value] : QUrlQuery(uri).queryItems(QUrl::FullyDecoded)) {
            if (allowed.contains(name.toLower()))
                fields[name.toLower()].append(value);
        }
    }

    QStringList query;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        if ((it.key() == "subject" || it.key() == "body") && it.value().size() > 1)
            return {};
        const QString value = it.value().join(',');
        if (value.contains(QChar::Null) || (it.key() != "body" &&
            (value.contains('\r') || value.contains('\n'))))
            return {};
        query << it.key() + "=" + QUrl::toPercentEncoding(value);
    }
    QUrl url(base + "mail/deeplink/compose");
    url.setQuery(query.join('&'), QUrl::StrictMode);
    return {url, true};
}

std::optional<bool> takePushOption(QStringList &args)
{
    // Keep the original opt-in flag working for existing launch commands.
    if (args.value(0) == "--web-push" || args.value(0) == "--no-web-push")
        return args.takeFirst() == "--web-push";
    return std::nullopt;
}
