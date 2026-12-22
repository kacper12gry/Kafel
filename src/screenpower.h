#pragma once

#include <QObject>

// Wygaszanie ekranu po bezczynności. W trybie KMS: okna ukryte (zero klatek) i wyjścia wyłączone przez DPMS,
// a pierwsze dotknięcie klawiatury, myszy czy ekranu tylko budzi ekran (Kms::wake). W innych trybach (Kafel
// w oknie, testy) wygaszenie to czarna zasłona w powłoce; budzi ją aktywność widziana przez ShellKeys.
// Kiedy wygasić – decyduje powłoka (czas z Ustawień, ekran blokady, programy wstrzymujące).
class ScreenPower : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool blanked READ blanked NOTIFY blankedChanged)
    Q_PROPERTY(bool hardware READ hardware CONSTANT)       // prawdziwe wyłączenie wyjść (tryb KMS)
public:
    explicit ScreenPower(QObject *parent = nullptr);

    bool blanked() const { return m_blanked; }
    bool hardware() const { return m_hardware; }

    Q_INVOKABLE void blank();
    Q_INVOKABLE void unblank();
    // Konsola Kafla jest na ekranie (nie przełączono na inną sesję); poza trybem KMS zawsze true
    Q_INVOKABLE bool seatActive() const;

signals:
    void blankedChanged();
    void woke();          // użytkownik obudził ekran (zdarzenie wejścia przy trybie KMS) – liczy się jak aktywność

private:
    bool m_blanked = false;
    bool m_hardware = false;
};
