#pragma once

#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class AppModel;

// Uprawnienia programów z Flatpaka: to, co program ma od wydawcy (metadata), zmienione przez pliki „overrides” – te same,
// których używa `flatpak override --user` i Flatseal. Zmieniamy tylko własne wpisy w pliku użytkownika, reszta zostaje.
// Osobno zgody portalu (kamera, położenie…), których program dostaje dopiero po zapytaniu: org.freedesktop.impl.portal.PermissionStore.
class FlatpakAccess : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)          // { id, name, icon, summary }
    Q_PROPERTY(bool storeReady READ storeReady NOTIFY consentsChanged)  // portal zgód odpowiada
    Q_PROPERTY(int revision READ revision NOTIFY consentsChanged)       // rośnie po odczycie zgód (do wiązań z consents())
public:
    // plik klucz=wartość z zachowaniem wierszy, których nie rozumiemy
    struct KeyFile {
        QStringList lines;
        static KeyFile parse(const QString &text) { return { text.isEmpty() ? QStringList() : text.split(QLatin1Char('\n')) }; }
        QStringList list(const QString &group, const QString &key) const;
        void setList(const QString &group, const QString &key, const QStringList &values);     // pusta = usuń klucz, a pustą grupę razem z nim
        QString text() const;
    };

    explicit FlatpakAccess(AppModel *names = nullptr, QObject *parent = nullptr);

    QVariantList apps() const { return m_apps; }
    bool storeReady() const { return m_storeReady; }
    int revision() const { return m_revision; }

    Q_INVOKABLE void refresh();
    // [{ key, label, detail, on, changed }]
    Q_INVOKABLE QVariantList permissions(const QString &id) const;
    Q_INVOKABLE QStringList folders(const QString &id) const;           // pozostałe katalogi, do których ma dostęp
    Q_INVOKABLE bool set(const QString &id, const QString &key, bool on);
    Q_INVOKABLE bool reset(const QString &id);                          // nasze przełączniki jak u wydawcy
    // [{ key, label, state: ask | allow | deny }]
    Q_INVOKABLE QVariantList consents(const QString &id) const;
    Q_INVOKABLE void setConsent(const QString &id, const QString &key, const QString &state);

    static bool granted(const QList<KeyFile> &layers, const QString &key, const QString &token);
    static QString consentState(const QString &key, const QStringList &stored);

signals:
    void appsChanged();
    void consentsChanged();
    void failed(const QString &message);

private:
    QList<KeyFile> layers(const QString &id, bool own) const;           // od wydawcy do użytkownika; own – z plikiem tego programu
    QString overridePath(const QString &id) const;
    bool write(const QString &id, const KeyFile &file);
    void loadConsents();

    AppModel *m_names;
    QString m_userDir, m_systemDir;
    QVariantList m_apps;
    QMap<QString, QMap<QString, QStringList>> m_consents;               // klucz → program → zapis portalu
    bool m_storeReady = false;
    int m_revision = 0;
};
