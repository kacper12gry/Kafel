#include "../src/accounts.h"
#include "../src/fingerprint.h"
#include "../src/passwordchange.h"

#include <QtTest>
#include <QImage>

class TestAccounts : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    // atrapa passwd: czyta bez echa i odpowiada jak pam_unix + pam_pwquality
    PasswordChange::Result passwd(const QString &current, const QString &next, int timeout = 5000)
    {
        QFile f(m_dir.filePath("passwd"));
        if (!f.exists() && f.open(QIODevice::WriteOnly))
            f.write(R"(#!/bin/sh
ask() { stty -echo; printf '%s' "$1"; IFS= read -r REPLY; stty echo; echo; }
echo "Changing password for user tester."
ask "Current password: "; [ "$REPLY" = "stare hasło" ] || { sleep 0.1; echo "passwd: Authentication token manipulation error"; exit 10; }
for i in 1 2 3; do
  ask "New password: "; N="$REPLY"
  case "$N" in
    krotkie) echo "BAD PASSWORD: The password is shorter than 8 characters"; continue ;;
    dziwne) echo "BAD PASSWORD: is weird"; continue ;;
    wisi) sleep 20 ;;
    pozno) ask "Retype new password: "; echo "You must wait longer to change your password."; exit 10 ;;
  esac
  ask "Retype new password: "; [ "$REPLY" = "$N" ] || { echo "Sorry, passwords do not match."; exit 10; }
  printf '%s' "$N" > "$(dirname "$0")/nowe"; echo "passwd: all authentication tokens updated successfully."; exit 0
done
exit 10
)");
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        f.close();
        return PasswordChange::run(f.fileName(), {}, current, next, timeout);
    }
private slots:
    void prompts()
    {
        using P = PasswordChange::Prompt;
        QVERIFY(PasswordChange::prompt("Changing password for user x.\nCurrent password: ") == P::Current);
        QVERIFY(PasswordChange::prompt("(current) UNIX password: ") == P::Current);
        QVERIFY(PasswordChange::prompt("\nNew password: ") == P::New && PasswordChange::prompt("Retype new password: ") == P::New);
        QVERIFY(PasswordChange::prompt("Enter new UNIX password: ") == P::New);
        QVERIFY(PasswordChange::prompt("Current password: \n") == P::None && PasswordChange::prompt("passwd: ok") == P::None);
    }
    void changes()
    {
        auto r = passwd("stare hasło", "zażółć gęślą");
        QVERIFY2(r.ok, qPrintable(r.message));
        QFile f(m_dir.filePath("nowe")); QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(f.readAll()), "zażółć gęślą");
        QCOMPARE(passwd("złe", "nowe-haslo").message, "Obecne hasło jest nieprawidłowe.");
        QCOMPARE(passwd("stare hasło", "krotkie").message, "Hasło jest za krótkie – potrzeba co najmniej 8 znaków.");
        QCOMPARE(passwd("stare hasło", "dziwne").message, "System odrzucił hasło: is weird");
        QVERIFY(passwd("stare hasło", "pozno").message.contains("niedawno"));
        QElapsedTimer t; t.start();
        QVERIFY(!passwd("stare hasło", "wisi", 700).ok);
        QVERIFY(t.elapsed() < 3000);
        QVERIFY(!PasswordChange::run("/nie/ma", {}, "a", "b").ok);
    }
    void hashes()
    {
        const QString a = Accounts::hashPassword("tajne"), b = Accounts::hashPassword("tajne");
        QVERIFY2(a.startsWith("$") && a.size() > 40, qPrintable(a));
        QVERIFY(a != b);
    }
    void names()
    {
        Accounts a;
        QCOMPARE(Accounts::suggestName("Łucja Żółć"), "lucja");
        QCOMPARE(Accounts::suggestName(" 3 Ćma2"), "");
        QCOMPARE(Accounts::suggestName("Ćma2 X"), "cma2");
        QVERIFY(a.nameProblem("jan-nowak_2").isEmpty());
        for (const char *bad : { "", "Jan", "2jan", "jan nowak", "żuk", "-x", "root" }) QVERIFY2(!a.nameProblem(bad).isEmpty(), bad);
        QVERIFY(Accounts::passwordProblem("sekret1", "sekret1").isEmpty() && !Accounts::passwordProblem("sekret1", "sekret2").isEmpty() && !Accounts::passwordProblem("abc", "abc").isEmpty());
        QCOMPARE(a.me().value("me").toBool(), true);
    }
    void icons()
    {
        QImage img(1600, 900, QImage::Format_RGB32); img.fill(Qt::red);
        for (int y = 0; y < 900; ++y) for (int x = 700; x < 900; ++x) img.setPixel(x, y, qRgb(0, 255, 0));
        const QString p = m_dir.filePath("a.png"); QVERIFY(img.save(p));
        const QImage out = QImage::fromData(Accounts::squarePng(p));
        QCOMPARE(out.size(), QSize(512, 512));
        QVERIFY(qGreen(out.pixel(256, 256)) > 200 && qRed(out.pixel(5, 256)) > 200);
        QVERIFY(Accounts::squarePng(m_dir.filePath("passwd")).isEmpty());
    }
    void fingers()
    {
        QCOMPARE(Fingerprint::label("left-little-finger"), "lewy mały palec");
        QCOMPARE(Fingerprint::label("right-index-finger"), "prawy palec wskazujący");
        QCOMPARE(Fingerprint::fingers().size(), 10);
        QVERIFY(Fingerprint::statusHint("enroll-finger-not-centered").contains("środek"));
    }
};
QTEST_GUILESS_MAIN(TestAccounts)
#include "tst_accounts.moc"
