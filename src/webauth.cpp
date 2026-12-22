#include "webauth.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMetaEnum>
#include <QPushButton>
#include <QVBoxLayout>

WebAuthDialog::WebAuthDialog(QWidget *parent, const QString &site) : QDialog(parent)
{
    setWindowTitle(tr("Outlook Omarchy — Security key"));
    setWindowModality(Qt::WindowModal);
    setMinimumWidth(400);
    auto layout = new QVBoxLayout(this);
    auto origin = new QLabel(this);
    origin->setTextFormat(Qt::PlainText);
    origin->setText(tr("Sign in to %1").arg(site));
    layout->addWidget(origin);
    message = new QLabel(this);
    message->setTextFormat(Qt::PlainText);
    message->setWordWrap(true);
    layout->addWidget(message);
    accounts = new QComboBox(this);
    layout->addWidget(accounts);
    entry = new QLineEdit(this);
    entry->setEchoMode(QLineEdit::Password);
    layout->addWidget(entry);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, this);
    next = buttons->button(QDialogButtonBox::Ok);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (!next->isEnabled())
            return;
        if (current == State::CollectPin && entry->text().isEmpty())
            return;
        next->setEnabled(false);
        if (current == State::CollectPin) {
            const auto pin = entry->text();
            entry->clear();
            emit pinEntered(pin);
        } else if (current == State::SelectAccount) {
            emit accountSelected(accounts->currentText());
        } else if (current == State::RequestFailed) {
            emit retryRequested();
        }
    });
}

void WebAuthDialog::display(State state, const QStringList &names,
                            QWebEngineWebAuthPinRequest pin, const QString &failure)
{
    current = state;
    entry->clear();
    accounts->clear();
    if (state == State::Completed || state == State::Cancelled) {
        accept();
        deleteLater();
        return;
    }

    const bool challenge = state == State::CollectPin && pin.reason == Request::PinEntryReason::Challenge;
    entry->setVisible(challenge);
    accounts->setVisible(state == State::SelectAccount);
    const bool actionable = challenge || (state == State::SelectAccount && !names.isEmpty())
                            || state == State::RequestFailed;
    next->setVisible(actionable);
    next->setEnabled(actionable);
    next->setText(state == State::RequestFailed ? tr("Try again") : tr("Continue"));
    next->setDefault(actionable);

    switch (state) {
    case State::SelectAccount:
        accounts->addItems(names);
        message->setText(tr("Choose an account on your security key."));
        break;
    case State::CollectPin:
        if (!challenge)
            message->setText(tr("Setting or changing a key PIN is unsupported. Cancel and configure the key first."));
        else if (pin.error == Request::PinEntryError::WrongPin)
            message->setText(tr("Incorrect security key PIN. Attempts remaining: %1").arg(pin.remainingAttempts));
        else
            message->setText(tr("Enter your security key PIN. Never enter your Microsoft password here."));
        break;
    case State::RequestFailed:
        message->setText(tr("Security key sign-in failed (%1). Cancel to return to the sign-in page.").arg(failure));
        break;
    case State::FinishTokenCollection:
        message->setText(tr("Touch your security key to finish signing in."));
        break;
    default:
        message->setText(tr("Insert or touch your security key. If your passkey is unavailable, cancel to return to the sign-in page."));
        break;
    }
    adjustSize();
    show();
    if (challenge)
        entry->setFocus();
}

void WebAuthDialog::handle(QWidget *parent, Request *request)
{
    auto dialog = new WebAuthDialog(parent, request->relyingPartyId());
    connect(request, &QObject::destroyed, dialog, &QObject::deleteLater);
    connect(dialog, &QDialog::rejected, request, &Request::cancel);
    connect(dialog, &QDialog::rejected, dialog, &QObject::deleteLater);
    connect(dialog, &WebAuthDialog::accountSelected, request, &Request::setSelectedAccount);
    connect(dialog, &WebAuthDialog::pinEntered, request, &Request::setPin);
    connect(dialog, &WebAuthDialog::retryRequested, request, &Request::retry);
    auto refresh = [dialog, request] {
        switch (auto state = request->state()) {
        case State::SelectAccount:
            dialog->display(state, request->userNames());
            break;
        case State::CollectPin:
            dialog->display(state, {}, request->pinRequest());
            break;
        case State::RequestFailed:
            dialog->display(state, {}, {}, QMetaEnum::fromType<Request::RequestFailureReason>()
                                .valueToKey(int(request->requestFailureReason())));
            break;
        default:
            dialog->display(state);
        }
    };
    connect(request, &Request::stateChanged, dialog, refresh);
    refresh();
}
