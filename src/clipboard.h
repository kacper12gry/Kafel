#pragma once

// Schowek Kafla:
//  - zachowany schowek: kompozytor przy każdym kopiowaniu odczytuje zawartość od programu (retainedSelection
//    w Qt Wayland Compositor) – wklejanie działa także po zamknięciu programu, z którego skopiowano;
//  - historia (Super+V): ostatnie teksty i obrazy, tylko w pamięci (nic nie trafia na dysk); wybrany element
//    staje się bieżącym schowkiem (overrideSelection) i powłoka wkleja go do aktywnego okna.
// Hasła z menedżerów haseł (x-kde-passwordManagerHint=secret) nie trafiają do historii.

#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QList>
#include <QMimeData>
#include <QObject>
#include <QQuickImageProvider>
#include <QVariantList>
#include <QtWaylandCompositor/private/qwaylandcompositorquickextensions_p.h>

#include <memory>

class ClipboardHistory : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)   // [{id, kind: text|image, text, size, time}]
public:
    static constexpr int kMaxEntries = 30;
    static constexpr qsizetype kMaxEntryBytes = 16 * 1024 * 1024;

    static ClipboardHistory *instance();
    void setCompositor(QWaylandCompositor *compositor) { m_compositor = compositor; }
    QWaylandCompositor *compositor() const { return m_compositor; }

    QVariantList entries() const;
    Q_INVOKABLE bool activate(int id);       // bieżący schowek = ten element (i na górę listy)
    Q_INVOKABLE void remove(int id);
    Q_INVOKABLE void clear();
    QImage image(int id) const;

    // od kompozytora: zawartość właśnie skopiowana (odczytana od programu)
    void received(const QMimeData *data);
    // Zmiana fokusu klawiatury: Qt oferuje nowemu oknu tylko schowek programu, nie przejęty przez kompozytor –
    // ponownie oferujemy nasz (po bieżącym wywołaniu, gdy fokus już się zmienił)
    Q_INVOKABLE void reoffer();
    // Wklejenie do okna z fokusem: Ctrl+V (shift = Ctrl+Shift+V, terminale) z poprawnym stanem modyfikatorów
    Q_INVOKABLE void sendPasteKeys(bool shift);
    // Program właśnie ustawił (hasSource) albo wyczyścił schowek – od tej chwili należy do niego
    void clientSetSelection(bool hasSource);
    // test/narzędzia: wpis z tekstem jak po skopiowaniu
    Q_INVOKABLE void addText(const QString &text);
    // Bieżąca zawartość schowka (wszystkie formaty, także hasła ze znacznikiem menedżera) – dla narzędzi schowka
    // (ext-data-control); nullptr = pusty
    std::shared_ptr<QMimeData> current() const { return m_current; }

signals:
    void entriesChanged();
    void currentChanged();

private:
    struct Entry {
        int id = 0;
        QString text;            // tekst (podgląd i porównywanie)
        QImage image;            // obraz (gdy brak tekstu)
        QByteArray imageKey;     // skrót obrazu (porównywanie)
        std::shared_ptr<QMimeData> mime;   // wszystkie zachowane formaty – do ponownego ustawienia schowka
        QDateTime time;
    };
    void push(Entry e);
    QList<Entry> m_entries;      // najnowszy pierwszy
    int m_nextId = 1;
    void own(std::shared_ptr<QMimeData> data);   // kompozytor właścicielem schowka (overrideSelection)
    std::shared_ptr<QMimeData> m_owned;            // dane schowka należącego do kompozytora
    std::shared_ptr<QMimeData> m_current;          // bieżący schowek (także niewłasny – hasła)
    void setCurrent(std::shared_ptr<QMimeData> data) { m_current = std::move(data); emit currentChanged(); }
    bool m_overriding = false;
    int m_receivedSeq = 0;
    QWaylandCompositor *m_compositor = nullptr;
};

// WaylandCompositor (QML) z zachowanym schowkiem przekazywanym do historii
class KafelCompositor : public QWaylandQuickCompositorQuickExtensionContainer
{
    Q_OBJECT
public:
    explicit KafelCompositor(QObject *parent = nullptr);
    void create() override;
    // Powtarzanie klawiszy: Qt zna je dla nowych programów (w QML klawiatura miejsca jest niedostępna),
    // działającym wysyłamy sami
    Q_INVOKABLE void setKeyRepeat(int rate, int delay);
protected:
    void retainedSelectionReceived(QMimeData *mimeData) override;
    // wskaźnik z rysikiem: mysz z rysika nad programem z zwp_tablet_v2 idzie jako rysik (src/tablet.*)
    QWaylandPointer *createPointerDevice(QWaylandSeat *seat) override;
};

// image://clip/<id> – obraz z historii schowka
class ClipImageProvider : public QQuickImageProvider
{
public:
    ClipImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override;
};
