#pragma once

// Część bezpośredniego wyświetlania po stronie karty (kmsplugin.cpp); decyzje: directscanout.h

#include <QList>
#include <QPair>
#include <functional>
#include <memory>
#include <sys/types.h>

class QScreen;
class QSize;
struct KafelDmabufAttributes;

namespace Kms {

struct ScanoutBuffer;                                     // bufor programu jako framebuffer karty
using ScanoutPtr = std::shared_ptr<ScanoutBuffer>;

bool canScanout(const QScreen *screen);                   // sesja KMS z GPU, ekran bez obrotu
QSize panelSize(const QScreen *screen);
ScanoutPtr importScanout(QScreen *screen, const KafelDmabufAttributes &buffer);      // nullptr = karta nie umie
// Co ma trafić na ekran w najbliższej klatce (wątek rysowania): scena, bufor programu albo jeszcze raz to samo
enum class ScanoutMode { Scene, Buffer, Repeat };
void setScanout(QScreen *screen, ScanoutMode mode, const ScanoutPtr &buffer, quint64 serial);
struct ScanoutEvents {
    std::function<void(quint64 serial)> flipped;          // klatka na ekranie (dowolny wątek)
    std::function<void(int error)> refused;               // karta odmówiła – zostało poprzednie (wątek rysowania)
};
void setScanoutEvents(QScreen *screen, ScanoutEvents events);
// Formaty i modyfikatory głównej płaszczyzny ekranu – podpowiedź dla programu (dmabuf feedback)
struct ScanoutFormats { dev_t device = 0; QList<QPair<uint32_t, uint64_t>> formats; };
ScanoutFormats scanoutFormats(QScreen *screen);

}
