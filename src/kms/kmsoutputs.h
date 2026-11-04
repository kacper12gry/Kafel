#pragma once

#include <QObject>

// Rozdzielczość w trybie KMS – ten sam interfejs D-Bus co OutputControl (org.kafel.Output), więc strona
// Ustawienia → Wyświetlacz działa bez zmian. Qt (eglfs_kms) nie zmienia trybu ekranu w trakcie pracy, więc
// wybrany tryb jest zapisywany i stosowany przy następnym logowaniu (konfiguracja eglfs w Kms::prepare).
class KmsOutputs : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kafel.Output")
public:
    explicit KmsOutputs(QObject *parent = nullptr);
    bool start();

public slots:
    QString Describe() const;      // jak OutputControl + "applyOnLogin": true
    bool SetMode(const QString &head, int width, int height, double hz, bool custom);
    void Confirm() {}
    void Revert() {}

signals:
    void modeConfirmed(const QString &head, int width, int height, double hz);
};
