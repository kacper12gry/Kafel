#pragma once

#include <QByteArray>
#include <memory>
#include <vector>

// Dźwięk do nagrania ekranu: własne strumienie PipeWire (wyjście komputera i/lub mikrofon, zawsze urządzenia domyślne –
// także po ich zmianie w trakcie) zmiksowane do 48 kHz stereo. Tempo wyznacza zegar nagrania: brakujące próbki to cisza,
// nadmiar (rozjazd zegarów, przerwa) jest odrzucany – dźwięk nie ucieka obrazowi.
class RecordAudio
{
public:
    static constexpr int Rate = 48000, Channels = 2;

    // Bufor jednego źródła; process() PipeWire dokłada, wątek zapisu zdejmuje
    class Ring
    {
    public:
        void push(const float *samples, int frames);
        void mix(float *out, int frames);           // dodaje do out
        void clear() { m_data.clear(); m_read = 0; m_primed = false; }
        int buffered() const { return int((m_data.size() - m_read) / Channels); }
    private:
        std::vector<float> m_data;
        size_t m_read = 0;
        bool m_primed = false;
    };
    static constexpr int Prime = Rate / 20, Limit = Rate / 5;     // zapas 50 ms, najwyżej 200 ms

    RecordAudio(bool system, bool microphone);
    ~RecordAudio();
    bool ok() const;
    QByteArray read(int frames);                    // s16le stereo
    void drop();                                    // zapomnij to, co czeka w buforach (koniec przerwy w nagraniu)
    static QByteArray toS16(const std::vector<float> &samples);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
