#include "../src/audio.h"

#include <QtTest>

class TestAudio : public QObject
{
    Q_OBJECT
    static Audio::Node node(const char *cls, const char *name, Audio::Strings more = {})
    {
        more.insert("media.class", cls); more.insert("node.name", name);
        return { more, { 0.125f, 0.125f }, false };
    }
private slots:
    void volumes()
    {
        QCOMPARE(Audio::level({ 0.125f, 0.125f }), 0.5);
        QCOMPARE(Audio::level({}), 0.0);
        const auto half = Audio::scaled({ 1.0f, 0.5f }, 0.5);           // balans zostaje
        QVERIFY(qFuzzyCompare(half[0], 0.125f) && qFuzzyCompare(half[1], 0.0625f));
        QCOMPARE(Audio::scaled({ 0.0f, 0.0f }, 1.0), (QVector<float>{ 1.0f, 1.0f }));
        QCOMPARE(Audio::scaled({ 0.5f }, 7.0), QVector<float>{ 1.0f });
        QVERIFY(qFuzzyCompare(Audio::scaled({ 0.5f }, 7.0, 1.5)[0], 3.375f));       // wzmocnienie do 150%
    }

    void balance()
    {
        QCOMPARE(Audio::balance({ 0.5f, 0.5f }), 0.0);
        QCOMPARE(Audio::balance({ 0.5f }), 0.0);
        QCOMPARE(Audio::balance({ 0.0f, 0.0f }), 0.0);
        QCOMPARE(Audio::balanced({ 0.5f, 0.2f }, -1), (QVector<float>{ 0.5f, 0.0f }));
        QCOMPARE(Audio::balanced({ 0.5f, 0.2f }, 0), (QVector<float>{ 0.5f, 0.5f }));
        for (double b : { -0.9, -0.3, 0.45, 1.0 }) {
            const auto c = Audio::balanced({ 0.125f, 0.125f }, b);
            QVERIFY(std::abs(Audio::balance(c) - b) < 1e-4);
            QCOMPARE(Audio::level(c), 0.5);                              // głośność się nie zmienia
            QVERIFY(std::abs(Audio::balance(Audio::scaled(c, 0.2)) - b) < 1e-4);
        }
    }

    void ordered()
    {
        Audio::Graph g;
        g.nodes[40] = node("Audio/Sink", "z_drugie"); g.nodes[90] = node("Audio/Sink", "a_karta");
        g.nodes[41] = node("Stream/Output/Audio", "x", { { "application.name", "Odtwarzacz" } });
        g.nodes[91] = node("Stream/Output/Audio", "y", { { "application.name", "Gra" } });
        const auto s = Audio::describe(g);
        QCOMPARE(s.sinks, (QVariantList{ 90, 40 }));
        QCOMPARE(s.streams, (QVariantList{ 91, 41 }));
    }

    void tangledRoles()     // karta zniknęła i wróciła: pętla roli podłączona do innej roli zamiast do karty
    {
        Audio::Graph g;
        g.nodes[62] = node("Stream/Output/Audio", "output.loopback.sink.role.multimedia");
        g.nodes[78] = node("Audio/Sink", "input.loopback.sink.role.alert");
        g.links[90] = { 62, 78 };
        QVERIFY(!Audio::rolesTangled(g));                               // bez wyjścia to normalne
        g.nodes[40] = node("Audio/Sink", "auto_null");
        QVERIFY(!Audio::rolesTangled(g));
        g.nodes[49] = node("Audio/Sink", "alsa_out");
        QVERIFY(Audio::rolesTangled(g));
        g.links[90] = { 62, 49 };
        QVERIFY(!Audio::rolesTangled(g));
    }

    void cameras()      // obraz z kamery tak, udostępniany ekran nie
    {
        Audio::Graph g;
        g.nodes[30] = node("Video/Source", "v4l2", { { "media.role", "Camera" } });
        g.nodes[31] = node("Video/Source", "ekran");
        g.nodes[80] = node("Stream/Input/Video", "a", { { "application.name", "Rozmowa" } });
        g.nodes[81] = node("Stream/Input/Video", "b", { { "application.name", "OBS" } });
        g.links[90] = { 30, 80 }; g.links[91] = { 31, 81 };
        const auto s = Audio::describe(g);
        QCOMPARE(s.cameras, QVariantList{ 80 });
        QCOMPARE(s.items["80"].toMap()["name"].toString(), QString("Rozmowa"));
        QVERIFY(s.recorders.isEmpty());
    }

    void describes()
    {
        Audio::Graph g;
        g.nodes[60] = node("Audio/Sink", "alsa_out", { { "device.id", "50" }, { "card.profile.device", "3" }, { "node.description", "Karta Analogowe stereo" }, { "object.serial", "600" } });
        g.nodes[61] = node("Audio/Source", "alsa_in", { { "device.id", "50" }, { "card.profile.device", "0" }, { "node.description", "Karta Analogowe stereo" } });
        g.nodes[62] = node("Audio/Sink", "input.loopback.sink.role.alarm");
        g.nodes[70] = node("Stream/Output/Audio", "Firefox", { { "application.name", "Firefox" }, { "media.name", "Film" }, { "application.process.binary", "firefox" } });
        g.nodes[71] = node("Stream/Input/Audio", "pavucontrol", { { "media.name", "Peak detect" } });
        g.nodes[72] = node("Stream/Input/Audio", "Rozmowa");
        g.defaultSink = "alsa_out"; g.defaultSource = "alsa_in"; g.targets[70] = "600";
        Audio::Card c;
        c.props = { { "device.description", "Karta" } };
        c.profile = 1;
        c.profiles = { { 0, "Wyłączone", true }, { 1, "Dupleks", true }, { 2, "HDMI", false } };
        c.routes = { { 0, -1, false, true, "Mikrofon", { 0 }, { 1 } }, { 2, -1, true, true, "Głośniki", { 3 }, { 1 } }, { 3, -1, true, false, "Słuchawki", { 3 }, { 1 } } };
        c.active = { { 2, 3, true, true, "Głośniki", {}, {} } };
        g.cards[50] = c;
        const auto s = Audio::describe(g);
        QCOMPARE(s.sinks, QVariantList{ 60 });
        QCOMPARE(s.streams, QVariantList{ 70 });
        QCOMPARE(s.recorders, QVariantList{ 72 });
        QCOMPARE(s.sink, 60); QCOMPARE(s.source, 61);
        const auto sink = s.items["60"].toMap(), stream = s.items["70"].toMap();
        QCOMPARE(sink["name"].toString(), QStringLiteral("Głośniki"));
        QCOMPARE(sink["detail"].toString(), QStringLiteral("Karta"));
        QCOMPARE(sink["ports"].toList().size(), 1);                      // niepodłączone słuchawki pominięte
        QCOMPARE(sink["volume"].toDouble(), 0.5);
        QCOMPARE(stream["target"].toInt(), 60);
        QCOMPARE(stream["detail"].toString(), QStringLiteral("Film"));
        QCOMPARE(s.items["50"].toMap()["profiles"].toList().size(), 2);
        QCOMPARE(s.items["61"].toMap()["name"].toString(), QStringLiteral("Karta Analogowe stereo"));
    }
};
QTEST_GUILESS_MAIN(TestAudio)
#include "tst_audio.moc"
