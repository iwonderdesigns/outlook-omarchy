#pragma once
#include <QDialog>
#include <QWebEngineWebAuthUxRequest>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

class WebAuthDialog : public QDialog {
    Q_OBJECT
public:
    using Request = QWebEngineWebAuthUxRequest;
    using State = Request::WebAuthUxState;
    WebAuthDialog(QWidget *parent, const QString &site);
    static void handle(QWidget *parent, Request *request);
    void display(State state, const QStringList &names = {},
                 QWebEngineWebAuthPinRequest pin = {}, const QString &failure = {});
signals:
    void accountSelected(const QString &account);
    void pinEntered(const QString &pin);
    void retryRequested();
private:
    QLabel *message;
    QComboBox *accounts;
    QLineEdit *entry;
    QPushButton *next;
    State current = State::NotStarted;
};
