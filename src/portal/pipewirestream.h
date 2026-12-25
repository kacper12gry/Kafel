#pragma once

// Strumień wideo PipeWire, który Kafel sam produkuje (udostępnianie ekranu dla portalu ScreenCast).
// Pętla PipeWire działa w wątku głównym Qt (deskryptor pętli w QSocketNotifier) – bez osobnego wątku i blokad.
// Klatki: BGRx w pamięci współdzielonej (memfd), rozmiar może się zmieniać (okno) – wtedy nowa negocjacja formatu.

#include <QByteArray>
#include <QObject>
#include <QSize>

#include <memory>

struct PipeWireConnection;
struct pw_stream;
struct spa_hook;
struct spa_pod;

class PipeWireStream : public QObject
{
    Q_OBJECT
public:
    // Połączenie z PipeWire (wspólne dla strumieni). false = PipeWire niedostępny.
    static bool available();

    PipeWireStream(const QString &name, QSize size, int maxFps, QObject *parent = nullptr);
    ~PipeWireStream() override;

    bool isValid() const { return m_stream != nullptr; }
    uint32_t nodeId() const { return m_nodeId; }
    QSize size() const { return m_size; }
    bool streaming() const { return m_streaming; }

    // Klatka BGRx (4 bajty na piksel). Kopiowana do bufora PipeWire przy następnym cyklu; bottomUp = wiersze od dołu
    // (odczyt z OpenGL). Inny rozmiar niż wynegocjowany: nowa negocjacja, klatki do tego czasu są pomijane.
    void pushFrame(QByteArray pixels, QSize size, int stride, bool bottomUp);

signals:
    void ready(uint32_t nodeId);    // węzeł istnieje (identyfikator do odpowiedzi portalu)
    void frameNeeded();      // odbiorca zaczął pobierać albo przyjął nowy rozmiar – nieruchomy obraz sam by klatki nie dał
    void closed();                  // odbiorca rozłączył się albo błąd

private:
    static void onStateChanged(void *data, int oldState, int state, const char *error);
    static void onParamChanged(void *data, uint32_t id, const spa_pod *param);
    static void onProcess(void *data);
    void updateFormat();
    void process();

    const std::shared_ptr<PipeWireConnection> m_connection;
    pw_stream *m_stream = nullptr;
    spa_hook *m_listener = nullptr;
    uint32_t m_nodeId = 0xffffffff;
    QSize m_size;               // rozmiar ogłoszony / wynegocjowany
    int m_maxFps;
    bool m_streaming = false;
    bool m_negotiated = false;
    QByteArray m_frame;         // ostatnia klatka czekająca na cykl
    QSize m_frameSize;
    int m_frameStride = 0;
    bool m_frameBottomUp = false;
    bool m_haveFrame = false;
};
