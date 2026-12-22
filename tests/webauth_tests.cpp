#include "webauth.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPushButton>
#include <QtTest>

class WebAuthTests : public QObject {
    Q_OBJECT
    using State = WebAuthDialog::State;
private slots:
    void signIn() {
        QPointer<WebAuthDialog> dialog = new WebAuthDialog(nullptr, "example.org");
        auto ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        auto pin = dialog->findChild<QLineEdit *>();
        QSignalSpy selection(dialog, &WebAuthDialog::accountSelected);
        QSignalSpy submission(dialog, &WebAuthDialog::pinEntered);
        dialog->display(State::NotStarted);
        QVERIFY(dialog->isVisible());
        QVERIFY(!ok->isVisible());
        dialog->display(State::SelectAccount, {"first", "second"});
        dialog->findChild<QComboBox *>()->setCurrentIndex(1);
        ok->click();
        QCOMPARE(selection.takeFirst().first().toString(), "second");
        QWebEngineWebAuthPinRequest challenge{};
        challenge.reason = WebAuthDialog::Request::PinEntryReason::Challenge;
        dialog->display(State::CollectPin, {}, challenge);
        QCOMPARE(pin->echoMode(), QLineEdit::Password);
        QVERIFY(pin->isVisible());
        ok->click();
        QCOMPARE(submission.size(), 0);
        pin->setText("1234");
        ok->click();
        QCOMPARE(submission.size(), 1);
        QVERIFY(pin->text().isEmpty());
        dialog->display(State::FinishTokenCollection);
        QVERIFY(!pin->isVisible());
        dialog->display(State::Completed);
        QVERIFY(!dialog->isVisible());
        QTRY_VERIFY(dialog.isNull());
    }
    void retryAndCancel() {
        WebAuthDialog dialog(nullptr, "example.org");
        QSignalSpy retry(&dialog, &WebAuthDialog::retryRequested);
        QSignalSpy cancelled(&dialog, &QDialog::rejected);
        dialog.display(State::RequestFailed, {}, {}, "Timeout");
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(retry.size(), 1);
        QTest::keyClick(&dialog, Qt::Key_Escape);
        QCOMPARE(cancelled.size(), 1);
    }
};
QTEST_MAIN(WebAuthTests)
#include "webauth_tests.moc"
