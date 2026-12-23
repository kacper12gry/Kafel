#pragma once

// Wideo YUV z dmabuf → tekstura RGB, w całości na GPU i własnym kodem Kafla.
//
// Każda płaszczyzna bufora YUV jest importowana osobno jako zwykła tekstura GL_TEXTURE_2D w formacie
// jednokanałowym/dwukanałowym (R8, GR88, R16, GR1616). Formaty upakowane (YUYV, AYUV…) celowo pominięte:
// trzeba by je czytać z innym rozmiarem elementu niż zapisał program, a nie mamy jak ich sprawdzić.
// Własny shader składa z nich Y, Cb, Cr i liczy RGB macierzą BT.601/709/2020 z zakresem pełnym albo
// ograniczonym. Nie potrzeba samplerExternalOES (desktopowy OpenGL w Mesie go nie ma) ani podpowiedzi
// przestrzeni barw sterownika – przeliczenie jest dokładnie takie, jakie poda program.
// Wynik trafia do tekstury RGBA bufora (jeden przebieg renderowania na klatkę, zero kopiowania przez CPU),
// więc Qt Quick rysuje wideo jak każde inne okno – także w miniaturach i zrzutach.

#include <QSize>
#include <cstdint>

using KafelGLuint = unsigned int;

struct KafelYuvLayout {
    struct Plane {
        uint32_t fourcc;   // format importu płaszczyzny (DRM)
        int source;        // płaszczyzna bufora dmabuf
        int wdiv, hdiv;    // podpróbkowanie względem rozmiaru obrazu
    };
    int count = 0;         // ile tekstur (1–3)
    Plane plane[3] {};
    int tex[3] {};         // z której tekstury bierze się Y, Cb, Cr
    float select[3][4] {}; // składowa = dot(texel tej tekstury, select[i])
    bool deep = false;     // więcej niż 8 bitów na składową (P010…)
};

bool kafelYuvLayout(uint32_t format, KafelYuvLayout *layout);

// Barwy wideo: podane przez program (color – jak w convert()) albo zgadnięte jak w odtwarzaczach (HD → BT.709)
struct KafelYuvColors { int matrix = 1; bool fullRange = false; };        // 0 = BT.601, 1 = BT.709, 2 = BT.2020
KafelYuvColors kafelYuvColors(uint32_t color, QSize size);

class KafelYuvConverter
{
public:
    // Rysuje RGB do dst (GL_TEXTURE_2D o rozmiarze size) z tekstur płaszczyzn. Kontekst GL musi być aktywny;
    // stan GL widziany przez Qt Quick zostaje przywrócony. color: współczynniki | zakres << 8 (protokół
    // wp_color_representation_v1, 0 = brak informacji).
    bool convert(const KafelYuvLayout &layout, const KafelGLuint planeTex[3], uint32_t color,
                 KafelGLuint dst, KafelGLuint &fbo, QSize size);

private:
    bool init();

    bool m_ready = false;
    bool m_failed = false;
    bool m_useVao = false;
    KafelGLuint m_program = 0, m_vbo = 0, m_vao = 0;
    int m_uSelect[3] { -1, -1, -1 };
    int m_uMatrix = -1, m_uOffset = -1;
};
