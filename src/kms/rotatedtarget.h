#pragma once

#include <QSize>
#include <qopengl.h>

// Obrócony ekran: okno rysuje się do tego bufora (prosto, w rozmiarze po obrocie), a tuż przed oddaniem klatki
// karcie blit() przenosi go obróconego na powierzchnię ekranu. Obracanie sprzętowe zależy od karty i układu pamięci
// bufora, a to działa na każdej; koszt to jedno pokrycie ekranu teksturą. Wszystko w wątku i kontekście okna.
class RotatedTarget
{
public:
    GLuint ensure(const QSize &size);                       // bufor ramki w tym rozmiarze; 0 = nie da się
    void blit(int degrees, const QSize &panel);             // na bufor 0; stan GL zostaje, jaki był
    void release();
    bool isValid() const { return m_fbo != 0; }
private:
    bool buildProgram();
    QSize m_size;
    GLuint m_fbo = 0, m_texture = 0, m_depth = 0, m_program = 0;
};
