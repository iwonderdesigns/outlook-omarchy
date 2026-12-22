#include "graph.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

Graph::Graph(QObject *parent) : QObject(parent)
{
    network.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    network.setTransferTimeout(20000);
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &Graph::refresh);
}

void Graph::start(const QString &clientId, const QString &tenant)
{
    appId = clientId;
    endpoint = "https://login.microsoftonline.com/" + tenant + "/oauth2/v2.0/";
    authorize("devicecode");
}

void Graph::schedulePoll()
{
    QTimer::singleShot(interval * 1000, this, [this] {
        if (QDateTime::currentDateTimeUtc() >= deadline)
            emit failed("The sign-in code expired. Connect again to request a new one.");
        else
            authorize("device_code");
    });
}

void Graph::authorize(const QString &grant)
{
    const bool initial = grant == "devicecode";
    QNetworkRequest request(QUrl(endpoint + (initial ? "devicecode" : "token")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    QByteArray form = "client_id=" + QUrl::toPercentEncoding(appId);
    if (initial)
        form += "&scope=Mail.ReadBasic%20Calendars.ReadBasic%20offline_access";
    else if (grant == "device_code")
        form += "&grant_type=urn:ietf:params:oauth:grant-type:device_code&device_code=" + QUrl::toPercentEncoding(deviceCode);
    else
        form += "&grant_type=refresh_token&refresh_token=" + QUrl::toPercentEncoding(refreshToken);
    auto reply = network.post(request, form);
    connect(reply, &QNetworkReply::finished, this, [this, reply, initial] {
        reply->deleteLater();
        const auto result = QJsonDocument::fromJson(reply->readAll()).object();
        const auto error = result["error"].toString();
        if (error == "authorization_pending" || error == "slow_down") {
            if (error == "slow_down")
                interval += 5;
            schedulePoll();
        } else if (reply->error() || !error.isEmpty()) {
            emit failed("Microsoft sign-in failed. Check the app registration and device sign-in policy.");
        } else if (initial && !result["device_code"].toString().isEmpty()) {
            deviceCode = result["device_code"].toString();
            interval = qMax(5, result["interval"].toInt(5));
            deadline = QDateTime::currentDateTimeUtc().addSecs(result["expires_in"].toInt(900));
            schedulePoll();
            emit signIn(result["user_code"].toString());
        } else if (!result["access_token"].toString().isEmpty()) {
            deviceCode.clear();
            token = result["access_token"].toString().toUtf8();
            refreshToken = result["refresh_token"].toString(refreshToken);
            deadline = QDateTime::currentDateTimeUtc().addSecs(result["expires_in"].toInt(3600) - 90);
            busy = false;
            refresh();
        } else {
            emit failed("Microsoft did not return a usable sign-in response.");
        }
    });
}

void Graph::refresh()
{
    if (busy || token.isEmpty())
        return;
    timer.stop();
    busy = true;
    if (QDateTime::currentDateTimeUtc() >= deadline) {
        if (refreshToken.isEmpty())
            emit failed("The tray session expired. Connect again to refresh your schedule.");
        else
            authorize("refresh_token");
        return;
    }
    read("https://graph.microsoft.com/v1.0/me/mailFolders/inbox/messages?"
         "$select=subject,from,receivedDateTime,webLink&$orderby=receivedDateTime%20desc&$top=5", false);
}

void Graph::read(const QString &path, bool calendar, QList<TrayEntry> batch)
{
    const QUrl url(path);
    if (url.scheme() != "https" || url.host() != "graph.microsoft.com" ||
        url.port(443) != 443 || !url.userInfo().isEmpty()) {
        emit failed("Unexpected Microsoft Graph page address.");
        return;
    }
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", "Bearer " + token);
    request.setRawHeader("Prefer", "outlook.timezone=\"UTC\"");
    auto reply = network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, calendar, batch]() mutable {
        reply->deleteLater();
        const auto data = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() || !data["value"].isArray()) {
            emit failed("Could not refresh the tray. Check connectivity and delegated Graph permissions.");
            return;
        }
        if (!calendar) {
            mail = TrayData::inbox(data["value"].toArray());
            const auto now = QDateTime::currentDateTimeUtc();
            // Fetch an extra refresh interval so the rolling hour stays populated.
            read("https://graph.microsoft.com/v1.0/me/calendarView?$top=100&"
                 "$select=subject,start,isAllDay,isCancelled,responseStatus,webLink&startDateTime=" +
                 now.toString(Qt::ISODate) + "&endDateTime=" + now.addSecs(3900).toString(Qt::ISODate), true);
            return;
        }
        batch += TrayData::calendar(data["value"].toArray());
        const auto next = data["@odata.nextLink"].toString();
        if (!next.isEmpty()) {
            read(next, true, std::move(batch));
            return;
        }
        events = std::move(batch);
        synced = true;
        busy = false;
        timer.start(180000);
        emit updated();
    });
}
