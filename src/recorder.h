#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QTimer>
#include <QVariantMap>

class FrameGrabber;
class QQuickItem;
class QQuickWindow;
class RecordWriter;

// Nagrywanie ekranu, obszaru albo okna do pliku (Wideo/Nagrania ekranu). Obraz z FrameGrabber (jak udostępnianie ekranu),
// zapis w RecordWriter. Panel i odliczanie: qml/RecordPanel.qml. Blokada ekranu zawsze kończy nagranie i zapisuje plik.
class Recorder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)       // jest ffmpeg
    Q_PROPERTY(QString installCommand READ installCommand CONSTANT)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)                // "" | "starting" | "recording" | "paused" | "saving"
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)
    Q_PROPERTY(bool blocked READ blocked WRITE setBlocked NOTIFY blockedChanged)
public:
    explicit Recorder(QObject *parent = nullptr);
    ~Recorder() override;

    bool available() const { return m_available; }
    QString installCommand() const;
    QString state() const { return m_state; }
    int seconds() const { return m_seconds; }
    bool blocked() const { return m_blocked; }
    void setBlocked(bool b);

    // przy otwarciu panelu: czy jest ffmpeg i który koder działa (w tle, żeby start był od razu)
    Q_INVOKABLE void prepare(int fps);
    // wybór na ekranie: "area" | "window"; wynik – picked(target), rezygnacja – pickCancelled()
    Q_INVOKABLE void pick(const QString &kind);
    // target: { kind: "screen", screen } | { kind: "area", rect } | { kind: "window", window }; options: { sound, microphone, cursor, fps }
    Q_INVOKABLE void start(const QVariantMap &target, const QVariantMap &options);
    Q_INVOKABLE void togglePause();                                     // przerwa: jej czas, obraz i dźwięk nie trafiają na film
    Q_INVOKABLE void stop();

    static QString folder();

signals:
    void availableChanged();
    void stateChanged();
    void secondsChanged();
    void blockedChanged();
    void picked(const QVariantMap &target);
    void pickCancelled();
    void finished(const QString &path, const QString &error);

private:
    void setState(const QString &s);
    void updateCursor();
    void checkSpace();

    bool m_available = false, m_blocked = false, m_cursor = true;
    QString m_state;
    int m_seconds = 0;
    qint64 m_before = 0;                                // ms nagrane przed ostatnią przerwą
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickItem> m_item;
    QRect m_area;
    FrameGrabber *m_grabber = nullptr;
    RecordWriter *m_writer = nullptr;
    QTimer m_cursorTimer, m_clock;
    QElapsedTimer m_elapsed;
    QString m_note;                                     // dlaczego skończone bez udziału użytkownika
    QHash<int, QPair<QImage, QPoint>> m_cursors;
};
