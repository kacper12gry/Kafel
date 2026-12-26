// Zapis nagrania ekranu: przeliczanie kolorów, kursor, bufor dźwięku i – gdy jest ffmpeg – cały film sprawdzony ffprobe.
#include "../src/recordaudio.h"
#include "../src/recordwriter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestRecorder : public QObject
{
    Q_OBJECT
    static QList<int> yuv(QColor c)
    {
        QImage img(4, 2, QImage::Format_RGB32);
        img.fill(c);
        QByteArray out(12, 0);
        RecordWriter::toNv12(img.constBits(), int(img.bytesPerLine()), false, img.size(), reinterpret_cast<uchar *>(out.data()));
        return { uchar(out[0]), uchar(out[8]), uchar(out[9]) };
    }
    static QJsonObject probe(const QString &file)
    {
        QProcess p;
        p.start(QStringLiteral("ffprobe"), { "-v", "error", "-count_frames", "-show_streams", "-show_format", "-of", "json", file });
        p.waitForFinished(20000);
        return QJsonDocument::fromJson(p.readAllStandardOutput()).object();
    }
    static QColor pixel(const QString &file, double at, QPoint where)
    {
        QProcess p;
        p.start(QStringLiteral("ffmpeg"), { "-v", "error", "-ss", QString::number(at), "-i", file, "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-vf",
                                            QStringLiteral("scale=in_color_matrix=bt709:in_range=tv:out_range=pc,format=rgb24,crop=2:2:%1:%2").arg(where.x()).arg(where.y()), "-" });
        p.waitForFinished(20000);
        const QByteArray d = p.readAllStandardOutput();
        return d.size() < 3 ? QColor() : QColor(uchar(d[0]), uchar(d[1]), uchar(d[2]));
    }
    static bool close(QColor a, QColor b) { return a.isValid() && qAbs(a.red() - b.red()) < 24 && qAbs(a.green() - b.green()) < 24 && qAbs(a.blue() - b.blue()) < 24; }

private slots:
    void colors()
    {
        QCOMPARE(yuv(Qt::black), (QList<int> { 16, 128, 128 }));
        QCOMPARE(yuv(Qt::white), (QList<int> { 235, 128, 128 }));
        const auto near = [](const QList<int> &a, const QList<int> &b) { for (int i = 0; i < 3; ++i) if (qAbs(a[i] - b[i]) > 1) return false; return true; };
        QVERIFY(near(yuv(Qt::red), { 63, 102, 240 }));
        QVERIFY(near(yuv(Qt::green), { 173, 42, 26 }));
        QVERIFY(near(yuv(Qt::blue), { 32, 240, 118 }));
    }
    void flipped()
    {
        QImage img(2, 4, QImage::Format_RGB32);
        img.fill(Qt::black);
        img.setPixelColor(0, 0, Qt::white);
        QByteArray out(12, 0);
        RecordWriter::toNv12(img.constBits(), int(img.bytesPerLine()), true, img.size(), reinterpret_cast<uchar *>(out.data()));
        QCOMPARE(uchar(out[6]), uchar(235));            // pierwszy wiersz pamięci = ostatni wiersz filmu
        QCOMPARE(uchar(out[0]), uchar(16));
    }
    void cursor()
    {
        const QSize size(16, 16);
        QImage bg(size, QImage::Format_RGB32), want = bg, cur(5, 5, QImage::Format_ARGB32_Premultiplied);
        bg.fill(Qt::red);
        cur.fill(Qt::white);
        QByteArray a(16 * 24, 0);
        auto *p = reinterpret_cast<uchar *>(a.data());
        RecordWriter::toNv12(bg.constBits(), int(bg.bytesPerLine()), false, size, p);
        const QByteArray before = a;
        RecordWriter::blend(p, size, cur, QPoint(-20, 3));                  // poza obrazem
        QCOMPARE(a, before);
        RecordWriter::blend(p, size, cur, QPoint(4, 4));
        QCOMPARE(p[4 * 16 + 4], uchar(235));
        QCOMPARE(p[3 * 16 + 4], uchar(before[3 * 16 + 4]));
        QCOMPARE(p[16 * 16 + 2 * 16 + 4], uchar(128));                       // barwa: neutralna pod białym
        RecordWriter::blend(p, size, cur, QPoint(14, 14));                   // na krawędzi nie wychodzi poza bufor
        cur.fill(Qt::transparent);
        const QByteArray now = a;
        RecordWriter::blend(p, size, cur, QPoint(2, 2));
        QCOMPARE(a, now);
    }
    void canvas()
    {
        QCOMPARE(RecordWriter::canvas({ 1367, 769 }), QSize(1366, 768));
        QCOMPARE(RecordWriter::canvas({ 3, 5 }), QSize(16, 16));
    }
    void ring()
    {
        RecordAudio::Ring r;
        std::vector<float> ones(size_t(RecordAudio::Rate) * 2, 0.5f), out(960 * 2, 0.f);
        r.push(ones.data(), 480);
        r.mix(out.data(), 960);
        QCOMPARE(out[0], 0.f);                                              // za mały zapas: cisza
        r.push(ones.data(), RecordAudio::Prime);
        r.mix(out.data(), 960);
        QCOMPARE(out[0], 0.5f);
        QCOMPARE(out.back(), 0.5f);
        r.push(ones.data(), RecordAudio::Rate / 2);                         // pół sekundy zaległości: skok do bieżącego dźwięku
        r.mix(out.data(), 960);
        QCOMPARE(r.buffered(), RecordAudio::Prime);
        QCOMPARE(out[0], 1.f);                                              // dodaje, nie zastępuje
        r.clear();
        QCOMPARE(r.buffered(), 0);
        for (int i = 0; i < 5; ++i) r.push(ones.data(), RecordAudio::Rate);
        QCOMPARE(r.buffered(), RecordAudio::Rate);
        const QByteArray s = RecordAudio::toS16({ 2.f, -2.f, float(qQNaN()) });
        QCOMPARE(s, QByteArray("\xff\x7f\x01\x80\0\0", 6));
    }
    void film_data()
    {
        QTest::addColumn<QByteArray>("encoder");
        for (const char *e : { "", "libx264", "libopenh264", "libvpx" }) QTest::newRow(*e ? e : "domyślny") << QByteArray(e);
    }
    void film()
    {
        if (RecordWriter::program().isEmpty() || QStandardPaths::findExecutable(QStringLiteral("ffprobe")).isEmpty()) QSKIP("brak ffmpeg");
        QFETCH(QByteArray, encoder);
        qputenv("KAFEL_RECORD_ENCODER", encoder);
        const int number = int(qstrlen(QTest::currentDataTag()));
        const QSize size(640 + 2 * (number % 16), 481);                     // inny rozmiar w każdym wierszu: wybór kodera jest zapamiętany
        if (RecordWriter::encoderFor(RecordWriter::canvas(size), 30).name.isEmpty()) QSKIP("ten koder tu nie działa");
        QTemporaryDir dir;
        RecordWriter::Options o;
        o.folder = dir.filePath(QStringLiteral("ąę 'x'/Nagrania"));
        o.sound = true;
        RecordWriter w(o);
        QSignalSpy started(&w, &RecordWriter::started), ended(&w, &RecordWriter::ended);
        w.start();
        const auto send = [&w](QColor c, QSize s) { QImage i(s, QImage::Format_RGB32); i.fill(c);
                                                    w.submit(QByteArray(reinterpret_cast<const char *>(i.constBits()), i.sizeInBytes()), s, int(i.bytesPerLine()), true); };
        send(Qt::red, size);
        QVERIFY(started.wait(8000));
        QTest::qWait(1000);
        send(Qt::blue, QSize(320, 480));                                    // okno zwężone do połowy: czarne boki
        QTest::qWait(1000);
        w.finish();
        QVERIFY(ended.wait(15000));
        QCOMPARE(ended[0][1].toString(), QString());
        const QString file = ended[0][0].toString();
        qInfo("%s, %lld B", qPrintable(file), QFileInfo(file).size());
        const QJsonArray streams = probe(file)["streams"].toArray();
        QVERIFY(!streams.isEmpty());
        QCOMPARE(streams[0]["width"].toInt(), size.width());
        QCOMPARE(streams[0]["height"].toInt(), 480);
        const int frames = streams[0]["nb_read_frames"].toString().toInt();
        QVERIFY2(frames >= 58 && frames <= 66, qPrintable(QString::number(frames)));
        qInfo() << pixel(file, 0.5, { 300, 200 }) << streams[0]["color_space"].toString() << streams[0]["color_range"].toString() << streams.size();
        QVERIFY(close(pixel(file, 0.5, { 300, 200 }), Qt::red));
        QVERIFY(close(pixel(file, 1.7, { 320, 200 }), Qt::blue));
        QVERIFY(close(pixel(file, 1.7, { 20, 200 }), Qt::black));
    }
    // przerwa: na filmie nie ma ani jej czasu, ani obrazu – także gdy nagranie kończy się w jej trakcie
    void paused()
    {
        if (RecordWriter::program().isEmpty() || QStandardPaths::findExecutable(QStringLiteral("ffprobe")).isEmpty()) QSKIP("brak ffmpeg");
        qunsetenv("KAFEL_RECORD_ENCODER");
        const QSize size(640, 480);
        if (RecordWriter::encoderFor(size, 30).name.isEmpty()) QSKIP("żaden koder tu nie działa");
        QTemporaryDir dir;
        RecordWriter::Options o;
        o.folder = dir.path();
        o.sound = true;
        RecordWriter w(o);
        QSignalSpy started(&w, &RecordWriter::started), ended(&w, &RecordWriter::ended);
        const auto send = [&](QColor c) { QImage i(size, QImage::Format_RGB32); i.fill(c);
                                          w.submit(QByteArray(reinterpret_cast<const char *>(i.constBits()), i.sizeInBytes()), size, int(i.bytesPerLine()), false); };
        w.start();
        send(Qt::red);
        QVERIFY(started.wait(8000));
        QTest::qWait(1000);
        w.setPaused(true);
        send(Qt::green);
        QTest::qWait(1200);
        send(Qt::blue);
        w.setPaused(false);
        QTest::qWait(1000);
        w.setPaused(true);
        send(Qt::green);
        QTest::qWait(700);
        w.finish();
        QVERIFY(ended.wait(15000));
        QCOMPARE(ended[0][1].toString(), QString());
        const QString file = ended[0][0].toString();
        const QJsonArray streams = probe(file)["streams"].toArray();
        QVERIFY(!streams.isEmpty());
        const int frames = streams[0]["nb_read_frames"].toString().toInt();
        QVERIFY2(frames >= 58 && frames <= 68, qPrintable(QString::number(frames)));
        for (const double at : { 0.2, 0.8 }) QVERIFY(close(pixel(file, at, { 300, 200 }), Qt::red));
        for (const double at : { 1.3, (frames - 1) / 30.0 - 0.02 }) QVERIFY(close(pixel(file, at, { 300, 200 }), Qt::blue));
        if (streams.size() > 1) QVERIFY(qAbs(streams[1]["duration"].toString().toDouble() - frames / 30.0) < 0.15);
    }
    void broken()
    {
        if (RecordWriter::program().isEmpty()) QSKIP("brak ffmpeg");
        qunsetenv("KAFEL_RECORD_ENCODER");
        RecordWriter::Options o;
        o.folder = QStringLiteral("/proc/nie-da-sie");
        RecordWriter w(o);
        QSignalSpy ended(&w, &RecordWriter::ended);
        w.submit(QByteArray(64 * 64 * 4, 0), QSize(64, 64), 256, false);
        w.start();
        QVERIFY(ended.wait(10000));
        QVERIFY(ended[0][1].toString().contains(QStringLiteral("folder")));
        RecordWriter never(o);                                              // zatrzymane, zanim przyszła klatka
        QSignalSpy end2(&never, &RecordWriter::ended);
        never.start();
        never.finish();
        QVERIFY(end2.wait(3000));
        QVERIFY(end2[0][0].toString().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestRecorder)
#include "tst_recorder.moc"
