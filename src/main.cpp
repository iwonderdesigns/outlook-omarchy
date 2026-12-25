#include "session.h"
#include "tray.h"
#include "webauth.h"
#include "notifications.h"
#include "request.h"
#include <QApplication>
#include <QDesktopServices>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QShortcut>
#include <QWebEngineNavigationRequest>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include <QWebEngineScript>
#include <QtDBus>

static const QString service = "local.omarchy.Outlook";
static const char usage[] =
    "Usage: outlook-omarchy [--no-web-push] [inbox | calendar | mailto:ADDRESS]\n"
    "       outlook-omarchy compose [--to ADDRESS] [--cc ADDRESS] [--bcc ADDRESS]\n"
    "                               [--subject TEXT] [--body TEXT]\n"
    "  Web Push via Google Firebase is on by default. Start with --no-web-push to disable it for this session.\n";

static bool external(const QUrl &url)
{
    if (url.scheme() != "https" && url.scheme() != "http")
        return false;
    return !outlookOrigin(url) && url.host() != "login.microsoftonline.com" &&
           url.host() != "login.live.com";
}

static bool allowNotifications(QWebEngineView *view, QWebEnginePermission permission)
{
    if (permission.permissionType() != QWebEnginePermission::PermissionType::Notifications ||
        !outlookOrigin(permission.origin())) {
        permission.deny();
        return false;
    }
    if (permission.state() == QWebEnginePermission::State::Granted)
        return true;
    if (QMessageBox::question(view, "Outlook Omarchy",
            QString("Allow %1 to display desktop notifications?").arg(permission.origin().host()))
            != QMessageBox::Yes) {
        permission.deny();
        return false;
    }
    permission.grant();
    return true;
}

static void testNotification(QWebEngineView *view, bool reminder = false)
{
    auto page = view->page();
    const auto url = page->url();
    if (!outlookOrigin(url)) {
        QMessageBox::information(view, "Outlook Omarchy", "Open your Outlook inbox first.");
        return;
    }
    auto permission = page->profile()->queryPermission(
        url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment),
        QWebEnginePermission::PermissionType::Notifications);
    if (!allowNotifications(view, permission))
        return;

    if (reminder) {
        page->runJavaScript(R"(
            (() => {
                const title = 'Calendar reminder test';
                const time = new Date(Date.now() + 900000).toLocaleTimeString('en-US',
                    {hour: '2-digit', minute: '2-digit'});
                new Notification(title, {tag: title, body: time + ' Example meeting room'});
            })()
        )", QWebEngineScript::ApplicationWorld);
        return;
    }

    // Report only subscription presence. Never put endpoints or keys in a banner.
    const auto probe = QStringLiteral(R"(
        (() => {
            if (typeof Notification === 'undefined' || Notification.permission !== 'granted')
                return false;
            const show = state => new Notification('Outlook Omarchy', {
                body: 'Push ' + state, tag: 'outlook-omarchy-test'
            });
            async function check() {
                if (!%1) return 'off';
                if (!navigator.serviceWorker || !window.PushManager) return 'unavailable';
                const registrations = await navigator.serviceWorker.getRegistrations();
                if (!registrations.length) return 'no worker';
                const subscriptions = await Promise.all(
                    registrations.map(worker => worker.pushManager.getSubscription()));
                return subscriptions.some(Boolean) ? 'subscribed' : 'no subscription';
            }
            Promise.race([check(), new Promise(resolve => setTimeout(() => resolve('timeout'), 2500))])
                .then(show, () => show('check failed'));
            return true;
        })()
    )").arg(page->profile()->isPushServiceEnabled() ? "true" : "false");
    page->runJavaScript(probe, QWebEngineScript::ApplicationWorld, [window = QPointer(view)](const QVariant &result) {
        if (window && result.isValid() && !result.toBool())
            QMessageBox::information(window, "Outlook Omarchy",
                "Notification permission is unavailable. Refresh the inbox and try again.");
    });
}

class Client : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.omarchy.Outlook")
    QWebEngineProfile profile{"Microsoft365"};
    Notifications notifications;
    QPointer<QWebEngineView> primary;
    Tray tray;
    Session session;

    QWebEngineView *window()
    {
        auto view = new QWebEngineView(&profile);
        view->setAttribute(Qt::WA_DeleteOnClose);
        view->resize(1200, 820);
        view->setWindowTitle("Outlook Omarchy");
        connect(view, &QWebEngineView::titleChanged, view, &QWidget::setWindowTitle);
        auto page = view->page();
        connect(page, &QWebEnginePage::webAuthUxRequested, view, [view](auto request) {
            WebAuthDialog::handle(view, request);
        });
        connect(page, &QWebEnginePage::windowCloseRequested, view, [view] { view->close(); });
        connect(page, &QWebEnginePage::permissionRequested, view, [view](QWebEnginePermission p) {
            allowNotifications(view, p);
        });
        new QShortcut(QKeySequence("Ctrl+Alt+R"), view, [view] { testNotification(view, true); });
        new QShortcut(QKeySequence("Ctrl+Alt+N"), view, [view] { testNotification(view); });
        connect(page, &QWebEnginePage::navigationRequested, this, [](QWebEngineNavigationRequest &r) {
            if (r.isMainFrame() && r.navigationType() == QWebEngineNavigationRequest::LinkClickedNavigation
                && external(r.url())) {
                r.reject();
                QDesktopServices::openUrl(r.url());
            }
        });
        connect(page, &QWebEnginePage::newWindowRequested, this, [this](QWebEngineNewWindowRequest &r) {
            if (external(r.requestedUrl())) {
                if (r.isUserInitiated())
                    QDesktopServices::openUrl(r.requestedUrl());
                return;
            }
            auto popup = window();
            r.openIn(popup->page());
            popup->show();
        });
        new QShortcut(QKeySequence::Refresh, view, [view] { view->reload(); });
        new QShortcut(QKeySequence::Close, view, [view] { view->close(); });
        return view;
    }

public:
    explicit Client(bool webPush)
    {
        connect(&session, &Session::inboxReady, &tray, &Tray::updateInbox);
        connect(&session, &Session::calendarReady, &tray, &Tray::updateCalendar);
        connect(&session, &Session::unreadable, &tray, &Tray::setUnreadable);
        connect(&session, &Session::reset, &tray, &Tray::clearSession);
        connect(&tray, &Tray::refreshRequested, &session, &Session::refresh);
        connect(&notifications, &Notifications::received, &session, [this] {
            QTimer::singleShot(2000, &session, &Session::refresh);
        });
        connect(&tray, &Tray::open, this, &Client::Open);
        connect(&tray, &Tray::hideRequested, this, [this] {
            if (primary) {
                qApp->setQuitOnLastWindowClosed(false);
                primary->hide();
            }
        });
        connect(&tray, &Tray::openItem, &session, &Session::selectItem);
        connect(&session, &Session::selected, this, [this] { Open({}); });
        connect(&session, &Session::openDetail, this, [this](const QUrl &link) {
            if (!outlookOrigin(link))
                return;
            auto detail = window();
            detail->load(link);
            detail->show();
            detail->activateWindow();
        });
        connect(&notifications, &Notifications::received, &tray, &Tray::received);
        tray.listen();
        profile.setPushServiceEnabled(webPush);
        profile.setNotificationPresenter([this](auto item) {
            qInfo() << "Notification received:"
                    << ((item->tag() == "outlook-omarchy-test" || item->tag() == "Calendar reminder test")
                        ? "test" : "Outlook");
            notifications.present(std::move(item), primary ? primary->page() : nullptr);
        });
        connect(&notifications, &Notifications::activated, this, [this] { Open({}); });
    }

    ~Client()
    {
        // Pages must be destroyed before their shared profile.
        for (auto widget : QApplication::topLevelWidgets())
            if (auto view = qobject_cast<QWebEngineView *>(widget))
                delete view;
    }

public slots:
    bool Open(const QStringList &args)
    {
        auto request = Request::parse(args);
        if (request.url.isEmpty())
            return false;
        auto view = primary.data();
        if (!view || request.compose) {
            view = window();
            if (!request.compose) {
                primary = view;
                session.attach(view);
            }
            view->load(request.url);
        } else if (!args.isEmpty()) {
            view->load(request.url);
        }
        if (view == primary)
            qApp->setQuitOnLastWindowClosed(true);
        if (view->isMinimized())
            view->showNormal();
        view->show();
        view->raise();
        view->activateWindow();
        return true;
    }
};

int main(int argc, char **argv)
{
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    const auto pushOption = takePushOption(args);
    if (args == QStringList{"--help"} || args == QStringList{"-h"}) {
        QTextStream(stdout) << usage;
        return 0;
    }
    if (Request::parse(args).url.isEmpty()) {
        QTextStream(stderr) << usage;
        return 2;
    }

    int appArgc = 1;
    QApplication app(appArgc, argv);
    app.setDesktopFileName("outlook-omarchy");
    app.setWindowIcon(QIcon::fromTheme("outlook-omarchy", QIcon(":/share/outlook-omarchy.svg")));
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCritical() << "A desktop D-Bus session is required:" << bus.lastError().message();
        return 1;
    }
    if (!bus.registerService(service)) {
        if (pushOption.has_value()) {
            QTextStream(stderr) << "Close all Outlook Omarchy windows before changing Web Push settings.\n";
            return 1;
        }
        auto call = QDBusMessage::createMethodCall(service, "/Outlook", service, "Open");
        QDBusReply<bool> reply = bus.call(call << args);
        if (!reply.isValid())
            qCritical() << reply.error().message();
        return reply.isValid() && reply.value() ? 0 : 1;
    }
    Client client(pushOption.value_or(true));
    if (!bus.registerObject("/Outlook", &client, QDBusConnection::ExportAllSlots))
        return 1;
#ifdef OMARCHY_PACKAGE
    const auto helper = app.applicationDirPath() + "/../share/outlook-omarchy/setup-widget";
    if (!QProcess::startDetached(helper, {}))
        qWarning() << "Could not start Outlook widget setup";
#endif
    client.Open(args);
    return app.exec();
}

#include "main.moc"
