#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Portfel haseł KDE (KWallet) w sesji Kafla. Własnego magazynu Kafel nie ma – pilnuje tylko, żeby portfel otwierał się
// razem z logowaniem i żeby programy go znajdowały.
class Wallet : public QObject
{
    Q_OBJECT
    // { installed, enabled, created, login, open: "" | "open" | "closed", command }; login – otwiera się przy logowaniu
    Q_PROPERTY(QVariantMap status READ status NOTIFY changed)
public:
    explicit Wallet(QObject *parent = nullptr) : QObject(parent) {}
    QVariantMap status() const { return m_status; }
    Q_INVOKABLE void refresh();

    // Moduł PAM uruchamia portfel jeszcze przed sesją i zostawia mu hasło; portfel czeka na środowisko sesji (magistrala,
    // ekran). Trzeba je wysłać, zanim ruszy cokolwiek, co może zapytać o hasło – inaczej D-Bus uruchomi drugi, zamknięty portfel.
    static bool sendEnvironment(const QStringList &extra);
    static QByteArray environmentBlock(const QStringList &current, const QStringList &extra);
    // wpis autostartu, który robi to samo (skryptem i socat)
    static bool replacesAutostart(const QString &program) { return program == QLatin1String("pam_kwallet_init"); }

    // Chrome, Edge, VS Code, programy Electron: magazyn wybierają po nazwie pulpitu, a dla nieznanej trzymają hasła jawnie
    // i nie odczytują zapisanych w Plasmie. "" = nic nie dopisuj.
    static QString passwordStoreArgument(const QString &program, const QStringList &arguments);
    static bool isChromium(const QString &program);

signals:
    void changed();

private:
    QVariantMap m_status;
};
