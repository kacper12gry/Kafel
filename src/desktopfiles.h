#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

class Launcher;
class QProcess;

// Pliki z katalogu Pulpit na pulpicie. Rysuje je i obsługuje Kafel-Pliki w osobnym procesie (kafel-pliki --desktop), którego
// przezroczyste okno powłoka kładzie na tapecie, pod oknami (qml/DesktopLayer.qml): błąd przy pliku albo zawieszony dysk
// sieciowy nie zatrzymuje pulpitu. Rozmowa: wiersze JSON na jego wejściu i wyjściu (Kafel-Pliki: src/desktoplink.h).
// Bez Kafel-Pliki pulpit jest pusty, jak dotąd.
class DesktopFiles : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool front READ front NOTIFY frontChanged)       // pulpit o coś pyta – ma być nad oknami
public:
    explicit DesktopFiles(Launcher *launcher, QObject *parent = nullptr);
    ~DesktopFiles() override;
    Q_INVOKABLE void setWanted(bool on);
    Q_INVOKABLE bool owns(qint64 pid) const;                    // okno tego procesu
    Q_INVOKABLE void send(const QVariantMap &message);
    bool front() const { return m_front; }

signals:
    void frontChanged();
    void menuWanted(const QVariantMap &menu);                   // { x, y, empty, items }

private:
    void start();
    void stop();
    void read();
    void setFront(bool on);
    static QString program();
    Launcher *m_launcher;
    QProcess *m_process = nullptr;
    QTimer m_again;
    QElapsedTimer m_ran;
    int m_failures = 0;
    bool m_wanted = false, m_front = false;
};
