#pragma once

#include <QColor>
#include <QProxyStyle>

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
    int pixelMetric(PixelMetric pm, const QStyleOption *opt, const QWidget *w) const override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    int styleHint(StyleHint sh, const QStyleOption *opt, const QWidget *w, QStyleHintReturn *ret) const override;

private:
    struct Colors {
        bool dark = false;
        QColor accent, bg, panel, hover, text, subtext, line, accentText;
    };
    static Colors loadColors();
    Colors c;
    bool m_fixingPalette = false;
};
