// Styl Qt „Kafel”: poprawianie palet narzuconych przez programy nie może zapętlić programu.
#include "../src/qtstyle/kafelstyle.h"

#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>
#include <QIcon>
#include <QPushButton>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTest>
#include <QVBoxLayout>

static QPalette darkPalette()
{
    QPalette p;
    p.setColor(QPalette::Base, QColor(0x23, 0x26, 0x27));
    p.setColor(QPalette::Window, QColor(0x23, 0x26, 0x27));
    return p;
}

// Jak terminal Konsoli: po każdej zmianie palety wraca do kolorów swojego schematu
class Stubborn : public QWidget
{
public:
    explicit Stubborn(bool later, QWidget *parent = nullptr) : QWidget(parent), m_later(later) { setPalette(darkPalette()); }
    int changes = 0;
protected:
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::PaletteChange && !m_busy) {
            ++changes;
            if (m_later) QMetaObject::invokeMethod(this, [this] { restore(); }, Qt::QueuedConnection);
            else restore();
        }
        return QWidget::event(e);
    }
private:
    void restore() { m_busy = true; setPalette(darkPalette()); m_busy = false; }
    bool m_later, m_busy = false;
};

class TestStyle : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);      // bez ustawień Kafla: motyw jasny
        QApplication::setStyle(new KafelStyle);
    }
    void stubbornWidget_data()
    {
        QTest::addColumn<bool>("later");
        QTest::newRow("od razu") << false;
        QTest::newRow("po chwili") << true;
    }
    void stubbornWidget()
    {
        QFETCH(bool, later);
        QWidget window;
        QVBoxLayout box(&window);
        Stubborn terminal(later);
        box.addWidget(&terminal);
        window.show();
        QTest::qWait(200);
        const int settled = terminal.changes;
        QVERIFY2(settled < 12, qPrintable(QString::number(settled)));
        QTest::qWait(200);
        QCOMPARE(terminal.changes, settled);                                             // spokój, nie pętla
        QVERIFY(terminal.palette().color(QPalette::Base).lightness() < 128);             // zostają kolory programu
        QVERIFY(window.palette().color(QPalette::Base).lightness() > 128);               // okno: motyw Kafla
    }
    void fixedFont()      // motyw platformy „kafelqt”: terminal i edytory dostają czcionkę stałej szerokości
    {
        const QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        const QFontMetrics fm(font);           // szerokości liter: fixedPitch() bywa fałszywe także dla czcionek mono
        QVERIFY2(fm.horizontalAdvance(QLatin1Char('i')) == fm.horizontalAdvance(QLatin1Char('W')), qPrintable(QFontInfo(font).family()));
    }
    void schemeAndIcons()      // programy wiedzą, czy jest jasno, i mają zestaw ikon także bez Plasmy
    {
        QVERIFY(QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Unknown);
        QVERIFY(!QIcon::themeName().isEmpty());
        QVERIFY(!QIcon::themeSearchPaths().isEmpty());
    }
    void buttonText_data()
    {
        QTest::addColumn<bool>("checked");
        QTest::addColumn<bool>("isDefault");
        QTest::addColumn<bool>("enabled");
        QTest::newRow("wciśnięty") << true << false << true;
        QTest::newRow("domyślny") << false << true << true;
        QTest::newRow("domyślny wyłączony") << false << true << false;
    }
    void buttonText()      // napis odcina się od tła przycisku (jasny motyw)
    {
        QFETCH(bool, checked); QFETCH(bool, isDefault); QFETCH(bool, enabled);
        QWidget window;
        QPushButton button(QStringLiteral("MMMMMMMM"), &window);
        button.setCheckable(true); button.setChecked(checked);
        button.setDefault(isDefault); button.setEnabled(enabled);
        button.resize(200, 40);
        window.show();
        const QImage im = window.grab(button.geometry()).toImage();
        const int back = qGray(im.pixel(12, 20));
        int most = 0;
        for (int x = 12; x < im.width() - 12; ++x)
            for (int y = 10; y < 30; ++y) most = qMax(most, qAbs(qGray(im.pixel(x, y)) - back));
        QVERIFY2(most > 60, qPrintable(QString::number(most)));
    }
    void foreignPaletteIsFixed()
    {
        QWidget window;
        QVBoxLayout box(&window);
        QWidget child;
        child.setPalette(darkPalette());
        box.addWidget(&child);
        window.show();
        QTRY_VERIFY(child.palette().color(QPalette::Base).lightness() > 128);
    }
};

QTEST_MAIN(TestStyle)
#include "tst_kafelstyle.moc"
