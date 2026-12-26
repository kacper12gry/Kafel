#pragma once

#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QWaitCondition>

#include <atomic>

// Zapis nagrania: wątek ze stałym tempem klatek (nieruchomy ekran = powtórzona klatka) i osobny proces ffmpeg, który
// dostaje surowy obraz (NV12, przeliczony tutaj) i dźwięk przez gniazda. Osobny proces, nie biblioteka: awaria kodera nie
// zamyka pulpitu, a aktualizacja FFmpeg nie blokuje startu Kafla. Gdy zniknie Kafel, ffmpeg widzi koniec danych i domyka plik.
class RecordWriter : public QThread
{
    Q_OBJECT
public:
    struct Options {
        int fps = 30;
        bool sound = false, microphone = false;
        QString folder;
    };
    struct Encoder { QString name; QStringList input, output; QString suffix; };

    explicit RecordWriter(const Options &options, QObject *parent = nullptr);
    ~RecordWriter() override;

    // dowolny wątek; BGRx, bottomUp – wiersze od dołu
    void submit(const QByteArray &pixels, QSize size, int stride, bool bottomUp);
    void setCursor(const QImage &cursor, QPoint topLeft);       // pusty obraz = bez kursora; współrzędne klatki
    // przerwa: na film nie trafia ani czas, ani obraz, ani dźwięk z jej trwania
    void setPaused(bool on);
    void finish();                                              // koniec nagrania; ended przyjdzie po domknięciu pliku

    static QString program();                                   // ffmpeg albo ""
    static Encoder encoderFor(QSize size, int fps);             // pierwszy, który naprawdę działa (wynik zapamiętany); blokuje

    static QSize canvas(QSize frame);                           // wymiary parzyste
    static void toNv12(const uchar *bgrx, int stride, bool bottomUp, QSize size, uchar *out);
    static void blend(uchar *nv12, QSize size, const QImage &cursor, QPoint at);

signals:
    void started();                                             // pierwsza klatka zapisana
    void ended(const QString &path, const QString &error);

protected:
    void run() override;

private:
    struct Frame { QByteArray pixels; QSize size; int stride = 0; bool bottomUp = false; };
    void convert(const Frame &f);
    qint64 clock() const;                                       // zegar nagrania: stoi w czasie przerwy; pod m_mutex
    QString record(QString *path);                              // "" albo błąd

    const Options m_options;
    QMutex m_mutex;
    QWaitCondition m_wake;
    Frame m_frame, m_next;                                      // m_next: ostatnia klatka z przerwy, na film dopiero po niej
    quint64 m_frameSerial = 0, m_cursorSerial = 0;
    QImage m_cursor;
    QPoint m_cursorAt;
    bool m_stop = false;
    qint64 m_stopAt = 0, m_pausedAt = 0, m_pausedFor = 0;       // m_pausedAt != 0 = przerwa
    int m_pauses = 0;

    QSize m_size;                                               // stały rozmiar filmu
    QByteArray m_base;
    double m_scale = 1;                                         // klatka → film (okno zmieniło rozmiar)
    QPoint m_offset;
};
