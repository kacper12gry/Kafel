#pragma once

#include <QPointF>
#include <functional>

// Most między wejściem (KmsInput) a ograniczeniami wskaźnika (src/pointerconstraints.*): ruch względny dla gier
// i programów 3D, zablokowany albo zamknięty w oknie kursor. Bez kompozytora (testy) – ruch bez zmian.
namespace PointerInput {

struct Motion {
    QPointF delta;          // ruch z przyspieszeniem (jak kursor)
    QPointF unaccel;        // surowy ruch urządzenia
    quint64 usec = 0;       // czas zdarzenia w mikrosekundach
};

// Ruch myszy przed przesunięciem kursora: wysyła ruch względny do programu pod kursorem i zwraca nowe położenie
// kursora (współrzędne globalne) – przy zablokowanym wskaźniku `pos` bez zmian, przy zamkniętym – w obrębie okna.
QPointF motion(const QPointF &pos, const Motion &m);
// wskaźnik zablokowany przez program: kursor stoi, program nie dostaje zwykłego ruchu
bool locked();
// przeniesienie kursora (podpowiedź położenia po odblokowaniu); KMS ustawia własne, inaczej QCursor::setPos
void setWarp(std::function<void(const QPointF &)> warp);

} // namespace PointerInput
