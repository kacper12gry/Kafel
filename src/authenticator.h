#pragma once

#include <QObject>

// Uwierzytelnianie hasłem użytkownika przez PAM (ekran blokady). libpam ładowana dynamicznie (dlopen),
// więc nagłówki pam-devel nie są potrzebne. Praca w osobnym wątku – PAM bywa wolny (opóźnienie po błędzie).
class Authenticator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString userName READ userName CONSTANT)
public:
    explicit Authenticator(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool busy() const { return m_busy; }
    QString userName() const { return m_user; }

    Q_INVOKABLE void authenticate(const QString &password);

signals:
    void busyChanged();
    void finished(bool ok);

private:
    static bool tryPam(const QString &service, const QString &user, const QString &password, QString *error);

    bool m_available = false;
    bool m_busy = false;
    QString m_user;
    QString m_service;
};
