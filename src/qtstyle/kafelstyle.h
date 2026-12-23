#pragma once

#include <QColor>
#include <QPointer>
#include <QProxyStyle>

class QFileSystemWatcher;
class QTimer;

// Styl Qt Widgets „Kafel”: płaski, kwadratowy, z akcentem Kafla – taki jak aplikacja Ustawienia.
// To nakładka na Fusion (geometria i układ z Fusion, wygląd własny). Paleta (jasna/ciemna) i kolor akcentu
// pochodzą z ustawień Kafla: ~/.config/kafel/system.json (appearance.scheme) i start.json (settings.accent).
class KafelStyle : public QProxyStyle
{
    Q_OBJECT
public:
    KafelStyle();

    QPalette standardPalette() const override;
    void polish(QPalette &pal) override;
    void polish(QWidget *w) override;
    void polish(QApplication *app) override;
    void unpolish(QWidget *w) override;

    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const override;
    void drawControl(ControlElement ce, const QStyleOption *opt, QPainter *p, const QWidget *w) const override;
    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const override;
    QSize sizeFromContents(ContentsType ct, const QStyleOption *opt, const QSize &contentsSize, const QWidget *w) const override;
    int pixelMetric(PixelMetric pm, const QStyleOption *opt, const QWidget *w) const override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    int styleHint(StyleHint sh, const QStyleOption *opt, const QWidget *w, QStyleHintReturn *ret) const override;

private:
    struct Colors {
        bool dark = false, still = false;     // still: bez animacji
        QString font;               // puste = domyślna
        int fontSize = 10;
        QColor accent, accentStroke, bg, panel, hover, text, subtext, line, accentText;   // accentStroke: akcent czytelny jako cienka linia/tekst na tle
        bool operator==(const Colors &o) const { return dark == o.dark && accent == o.accent && bg == o.bg && text == o.text && still == o.still; }
    };
    // Zmiana ustawień Kafla (jasny/ciemny, akcent) w trakcie działania programu: nowa paleta bez ponownego uruchamiania
    void watchSettings();
    void reloadColors();
    QPointer<QFileSystemWatcher> m_watcher;
    QPointer<QTimer> m_reload;
    static Colors loadColors();                       // z ustawień Kafla (system.json, start.json)
    static Colors fromPalette(const QPalette &pal);   // z palety aplikacji (np. schemat kolorów KDE)
    void fixWidgetPalette(QWidget *w);     // widżet z własną, „obcą” paletą (np. jasną w ciemnym motywie) dostaje paletę Kafla
    Colors c;
    // m_follow = styl pod KDE (albo bez konfiguracji Kafla): kształty Kafla, ale kolory z palety aplikacji (schemat KDE);
    // inaczej styl sam ustawia paletę (jasna/ciemna + akcent z Kafla)
    bool m_follow = false;
    bool m_fixingPalette = false;
};
