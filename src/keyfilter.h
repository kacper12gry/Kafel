#pragma once

#include <QObject>

// Globalne skróty powłoki. Filtr widzi klawisze, zanim trafią do klienta Wayland.
//  - samo naciśnięcie i puszczenie Super  -> superTapped()
//  - Super + litera                        -> shortcut("D"), shortcut("C") ...
//  - Alt + F4                              -> shortcut("Alt+F4")
class KeyFilter : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

signals:
    void superTapped();
    void shortcut(const QString &name);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    bool m_superDown = false;
    bool m_superUsed = false;
};
