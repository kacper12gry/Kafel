#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVector>
#include <memory>

// Krótkie dźwięki systemu: własne tony (liczone, bez plików) i pliki WAV wskazane przez programy, wprost do PipeWire.
// Inne formaty (.oga) odtwarza pw-play, jeśli jest w systemie. Gra jeden dźwięk naraz.
class Sounds : public QObject
{
    Q_OBJECT
public:
    struct Clip { int rate = 48000, channels = 1; QVector<float> samples; };
    explicit Sounds(QObject *parent = nullptr);
    ~Sounds() override;

    void setVolume(double v) { m_volume = qBound(0.0, v, 1.0); }
    Q_INVOKABLE void play(const QString &name, const QString &file = QString());     // nazwa z motywu dźwięków freedesktop
    Q_INVOKABLE void preview(double volume) { stop(); setVolume(volume); play(QString()); }

    static Clip tone(const QString &name);
    static Clip wav(const QByteArray &data);                            // pusty, gdy to nie WAV z PCM albo float

private:
    struct Private;
    friend struct Private;
    bool start(Clip clip);
    void stop();
    std::unique_ptr<Private> d;
    QTimer m_guard;
    QProcess m_player;
    double m_volume = 0.7;
};
