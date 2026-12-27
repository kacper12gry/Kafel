#include "../src/notedata.h"
#include "../src/sounds.h"

#include <QtTest>
#include <QtEndian>

#include <algorithm>
#include <cmath>

class TestNotes : public QObject
{
    Q_OBJECT
    static QByteArray wav(int format, int channels, int rate, int bits, const QByteArray &data)
    {
        const auto n = [](auto v) { v = qToLittleEndian(v); return QByteArray(reinterpret_cast<const char *>(&v), sizeof v); };
        return "RIFF" + n(quint32(36 + data.size())) + "WAVEfmt " + n(quint32(16)) + n(quint16(format)) + n(quint16(channels)) + n(quint32(rate))
             + n(quint32(rate * channels * bits / 8)) + n(quint16(channels * bits / 8)) + n(quint16(bits)) + "data" + n(quint32(data.size())) + data;
    }
private slots:
    void images()
    {
        const QByteArray rgb("\xff\0\0\0\xff\0__\0\0\xff\xff\xff\xff", 14);        // 2×2, wiersz 8 bajtów, ostatni bez dopełnienia
        const QImage i = NoteData::image(2, 2, 8, false, 8, 3, rgb);
        QCOMPARE(i.size(), QSize(2, 2));
        QCOMPARE(i.pixelColor(1, 0), QColor(0, 255, 0));
        QCOMPARE(i.pixelColor(1, 1), QColor(255, 255, 255));
        QVERIFY(NoteData::image(2, 2, 8, false, 8, 3, rgb.left(13)).isNull());      // za mało danych
        QVERIFY(NoteData::image(2, 2, 5, false, 8, 3, rgb).isNull());
        QVERIFY(NoteData::image(2, 2, 8, true, 8, 3, rgb).isNull());
        QVERIFY(NoteData::image(-1, 2, 8, false, 8, 3, rgb).isNull());
        QVERIFY(NoteData::image(2, 2, 8, false, 16, 3, rgb).isNull());
        QVERIFY(NoteData::image(2147483647, 2147483647, 2147483647, true, 8, 4, rgb).isNull());
        QCOMPARE(NoteData::image(1000, 500, 4000, true, 8, 4, QByteArray(2000000, '\x7f')).size(), QSize(256, 128));
        QVERIFY(NoteData::image(QVariant("nie obraz")).isNull());
    }
    void bodies()
    {
        QCOMPARE(NoteData::body("<b>Ala</b> ma <i>kota</i>"), "<b>Ala</b> ma <i>kota</i>");
        QCOMPARE(NoteData::body("a <img src=\"http://x/y.png\"/> b"), "a  b");
        QCOMPARE(NoteData::body("<a href=\"http://x\">link</a>"), "<a href=\"http://x\">link</a>");
        QCOMPARE(NoteData::body("<a class='q' HREF='https://x.pl/?a=1&amp;b=2'>t"), "<a href=\"https://x.pl/?a=1&b=2\">t</a>");
        QVERIFY(NoteData::link("https://x.pl/\"><b>").isEmpty());             // nie wyjdzie poza href="…"
        QCOMPARE(NoteData::body("<a href=\"file:///etc/passwd\">p</a> <a href='javascript:x'>j</a></a>"), "p j");
        QCOMPARE(NoteData::link("mailto:ala@x.pl"), "mailto:ala@x.pl");
        QVERIFY(NoteData::link("https://").isEmpty() && NoteData::link("--help").isEmpty() && NoteData::link("kafel-x:cos").isEmpty());
        QCOMPARE(NoteData::body("2 < 3 & 5 > 4"), "2 &lt; 3 &amp; 5 &gt; 4");
        QCOMPARE(NoteData::body("a &amp; b &lt;c&gt;"), "a &amp; b &lt;c&gt;");
        QCOMPARE(NoteData::body("raz\ndwa<br/>trzy\n"), "raz<br>dwa<br>trzy");
        QCOMPARE(NoteData::body("<B onclick='x'>t</B>"), "<b>t</b>");
        QCOMPARE(NoteData::icon("file:///tmp/a%20b.png"), "/tmp/a b.png");
        QCOMPARE(NoteData::icon("dialog-information"), "dialog-information");
    }
    void tones()
    {
        for (const char *name : { "", "message-new-instant", "dialog-warning", "complete-download" }) {
            const auto c = Sounds::tone(name);
            const auto [low, high] = std::minmax_element(c.samples.begin(), c.samples.end());
            QVERIFY2(*high > 0.2 && *high <= 1 && *low >= -1, name);
            QVERIFY(std::abs(c.samples.last()) < 0.001);
        }
        QVERIFY(Sounds::tone("dialog-warning").samples != Sounds::tone("message").samples);
    }
    void waves()
    {
        const auto c = Sounds::wav(wav(1, 2, 44100, 16, QByteArray("\x00\x40\x00\xc0", 4)));
        QCOMPARE(c.rate, 44100);
        QCOMPARE(c.channels, 2);
        QCOMPARE(c.samples, (QVector<float>{ 0.5f, -0.5f }));
        QCOMPARE(Sounds::wav(wav(1, 1, 8000, 24, QByteArray("\x00\x00\xc0", 3))).samples, QVector<float>{ -0.5f });
        QCOMPARE(Sounds::wav(wav(1, 1, 8000, 16, QByteArray(400000, 'a'))).samples.size(), 80000);      // najwyżej 10 s
        QVERIFY(Sounds::wav(wav(1, 0, 8000, 16, "abcd")).samples.isEmpty());
        QVERIFY(Sounds::wav(wav(85, 2, 44100, 16, "abcd")).samples.isEmpty());      // MP3 w WAV
        QVERIFY(Sounds::wav("RIFF").samples.isEmpty());
        QVERIFY(Sounds::wav("OggS").samples.isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestNotes)
#include "tst_notes.moc"
