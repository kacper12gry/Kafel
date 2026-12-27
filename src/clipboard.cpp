#include "clipboard.h"
#include "tablet.h"
#include "osk.h"
#include "inputmethod.h"
#include "pipewriter.h"
#include "protocolcompat.h"
#include "wm/dragdrop.h"

#include <QBuffer>
#include <QKeyEvent>
#include <QWaylandKeyboard>
#include <QWaylandSeat>
#include <QWaylandSurface>
#include <QWaylandClient>
#include <QtWaylandCompositor/private/qwaylandcompositor_p.h>
#include <QtWaylandCompositor/private/qwaylandseat_p.h>
#include <QtWaylandCompositor/private/qwldatadevice_p.h>
#include <QtWaylandCompositor/private/qwldatadevicemanager_p.h>
#include <QtWaylandCompositor/private/qwldatasource_p.h>
#include <QCryptographicHash>
#include <QTimer>
#include <cstring>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>
#include <QUrl>

namespace {

const char *const kTextFormats[] = { "text/plain;charset=utf-8", "UTF8_STRING", "text/plain", "STRING", "TEXT" };

QString textOf(const QMimeData *data)
{
    const QStringList formats = data->formats();
    for (const char *f : kTextFormats)
        if (formats.contains(QLatin1String(f)))
            return QString::fromUtf8(data->data(QLatin1String(f)));
    if (formats.contains(QStringLiteral("text/uri-list"))) {          // pliki z menedżera plików
        QStringList paths;
        for (const QByteArray &line : data->data(QStringLiteral("text/uri-list")).split('\n')) {
            const QByteArray t = line.trimmed();
            if (t.isEmpty() || t.startsWith('#')) continue;
            const QUrl u = QUrl::fromEncoded(t);
            paths << (u.isLocalFile() ? u.toLocalFile() : u.toString());
        }
        return paths.join(QLatin1Char('\n'));
    }
    return {};
}

QImage imageOf(const QMimeData *data, QByteArray *key)
{
    for (const QString &f : data->formats()) {
        if (!f.startsWith(QLatin1String("image/"))) continue;
        const QByteArray bytes = data->data(f);
        QImage img = QImage::fromData(bytes);
        if (!img.isNull()) {
            *key = QCryptographicHash::hash(bytes, QCryptographicHash::Md5);
            return img;
        }
    }
    return {};
}

} // namespace

ClipboardHistory *ClipboardHistory::instance()
{
    static ClipboardHistory history;
    return &history;
}

QVariantList ClipboardHistory::entries() const
{
    QVariantList out;
    for (const Entry &e : m_entries) {
        QString preview = e.text;
        if (preview.size() > 400) preview = preview.left(400) + QStringLiteral("…");
        out << QVariantMap { { QStringLiteral("id"), e.id },
                             { QStringLiteral("kind"), e.image.isNull() ? QStringLiteral("text") : QStringLiteral("image") },
                             { QStringLiteral("text"), preview },
                             { QStringLiteral("size"), e.image.isNull() ? QString() : QStringLiteral("%1 × %2").arg(e.image.width()).arg(e.image.height()) },
                             { QStringLiteral("time"), e.time } };
    }
    return out;
}

void ClipboardHistory::received(const QMimeData *data)
{
    if (m_overriding || !data)
        return;
    const QStringList formats = data->formats();
    {
        auto copy = std::make_shared<QMimeData>();
        for (const QString &f : formats) copy->setData(f, data->data(f));
        setCurrent(formats.isEmpty() ? nullptr : copy);
    }
    // menedżery haseł (KeePassXC i inne) oznaczają hasła – bez historii i bez przejmowania: hasło zostaje
    // u menedżera, który sam czyści schowek po czasie
    if (formats.contains(QStringLiteral("x-kde-passwordManagerHint"))
        && data->data(QStringLiteral("x-kde-passwordManagerHint")).trimmed() == "secret") {
        ++m_receivedSeq;                 // wcześniejsze przejęcie (jeszcze w kolejce) nie nadpisze hasła
        m_owned.reset();
        return;
    }
    qsizetype total = 0;
    for (const QString &f : formats) total += data->data(f).size();
    // Kompozytor przejmuje schowek z odczytanymi danymi (jak Klipper): wklejanie działa po zamknięciu programu.
    // Po bieżącym wywołaniu – Qt jest jeszcze w trakcie kończenia odczytu.
    if (total <= kMaxEntryBytes && !formats.isEmpty()) {
        auto all = std::make_shared<QMimeData>();
        for (const QString &f : formats) all->setData(f, data->data(f));
        const int seq = ++m_receivedSeq;
        QTimer::singleShot(0, this, [this, data = all, seq] {
            if (seq == m_receivedSeq) own(data);        // w międzyczasie nie skopiowano nic innego
        });
    }
    Entry e;
    e.text = textOf(data);
    if (e.text.trimmed().isEmpty()) {
        e.text.clear();
        e.image = imageOf(data, &e.imageKey);
        if (e.image.isNull())
            return;                                   // nic, co dałoby się pokazać
    }
    e.mime = std::make_shared<QMimeData>();
    for (const QString &f : formats) {
        // za dużo danych (np. wiele formatów obrazu): tylko tekst i jeden obraz PNG
        if (total > kMaxEntryBytes && !f.startsWith(QLatin1String("text/")) && f != QLatin1String("UTF8_STRING"))
            continue;
        e.mime->setData(f, data->data(f));
    }
    if (total > kMaxEntryBytes && !e.image.isNull()) {
        QByteArray png;
        QBuffer buf(&png);
        buf.open(QIODevice::WriteOnly);
        e.image.save(&buf, "PNG");
        e.mime->setData(QStringLiteral("image/png"), png);
    }
    push(std::move(e));
}

void ClipboardHistory::addText(const QString &text)
{
    Entry e;
    e.text = text;
    e.mime = std::make_shared<QMimeData>();
    e.mime->setData(QStringLiteral("text/plain;charset=utf-8"), text.toUtf8());
    e.mime->setData(QStringLiteral("text/plain"), text.toUtf8());
    push(std::move(e));
}

void ClipboardHistory::push(Entry e)
{
    // to samo skopiowane jeszcze raz: na górę zamiast drugiego wpisu
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &o = m_entries.at(i);
        if ((!e.text.isEmpty() && o.text == e.text) || (!e.imageKey.isEmpty() && o.imageKey == e.imageKey)) {
            m_entries.removeAt(i);
            break;
        }
    }
    e.id = m_nextId++;
    e.time = QDateTime::currentDateTime();
    m_entries.prepend(std::move(e));
    while (m_entries.size() > kMaxEntries)
        m_entries.removeLast();
    emit entriesChanged();
}

bool ClipboardHistory::activate(int id)
{
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id != id) continue;
        Entry e = m_entries.takeAt(i);
        ++m_receivedSeq;
        if (e.mime) { own(e.mime); setCurrent(e.mime); }
        m_entries.prepend(e);
        emit entriesChanged();
        return true;
    }
    return false;
}

namespace {
// Czy program ma wl_data_device – Qt w overrideSelection wysyła ofertę programowi z fokusem bez sprawdzenia
// i wywraca się, gdy takiego urządzenia nie ma (gra, prosty program bez schowka)
bool hasDataDevice(wl_client *client)
{
    bool found = false;
    wl_client_for_each_resource(client, [](wl_resource *r, void *found) {
        if (std::strcmp(wl_resource_get_class(r), "wl_data_device") == 0) { *static_cast<bool *>(found) = true; return WL_ITERATOR_STOP; }
        return WL_ITERATOR_CONTINUE;
    }, &found);
    return found;
}

// Oferta schowka należącego do Kafla. Obsługa z Qt (DataDeviceManager::comp_receive) pisze do rury programu z wątku
// pulpitu i czeka, aż ten odczyta całość: program, który najpierw o coś pyta kompozytor, a czyta potem, zatrzymywał
// przy ponad 64 KB cały pulpit. Nie zwalnia też ofert, których program już nie chce, a nowa powstaje przy każdej zmianie
// fokusu. Dlatego oferta utworzona przez overrideSelection od razu dostaje obsługę stąd.
using SharedMime = std::shared_ptr<QMimeData>;

void offerAccept(wl_client *, wl_resource *, uint32_t, const char *) {}
void offerReceive(wl_client *, wl_resource *offer, const char *mime, int32_t fd)
{
    const SharedMime &data = *static_cast<SharedMime *>(wl_resource_get_user_data(offer));
    const QString type = QString::fromUtf8(mime);
    if (data->hasFormat(type)) writeToPipe(data->data(type), fd);
    else ::close(fd);
}
void offerDestroy(wl_client *, wl_resource *offer) { wl_resource_destroy(offer); }
void offerFinish(wl_client *, wl_resource *) {}
void offerSetActions(wl_client *, wl_resource *, uint32_t, uint32_t) {}
void offerGone(wl_resource *offer) { delete static_cast<SharedMime *>(wl_resource_get_user_data(offer)); }
const struct wl_data_offer_interface kOwnOffer = { offerAccept, offerReceive, offerDestroy, offerFinish, offerSetActions };

void takeOverOffers(QWaylandCompositor *compositor, wl_client *client, const SharedMime &data)
{
    // oferty od Qt poznajemy po właścicielu; te z programów i nasze mają własne dane
    struct Context { const void *manager; const SharedMime &data; } context { QWaylandCompositorPrivate::get(compositor)->dataDeviceManager(), data };
    wl_client_for_each_resource(client, [](wl_resource *r, void *p) {
        const auto *c = static_cast<const Context *>(p);
        if (wl_resource_get_user_data(r) == c->manager && std::strcmp(wl_resource_get_class(r), "wl_data_offer") == 0)
            wl_resource_set_implementation(r, &kOwnOffer, new SharedMime(c->data), offerGone);
        return WL_ITERATOR_CONTINUE;
    }, &context);
}
}

void ClipboardHistory::own(std::shared_ptr<QMimeData> data)
{
    if (!m_compositor || !data) return;
    m_owned = std::move(data);
    QWaylandSeat *seat = m_compositor->defaultSeat();
    QWaylandSurface *focus = seat ? seat->keyboardFocus() : nullptr;
    if (focus && focus->client() && !hasDataDevice(focus->client()->client()))
        return;                          // przejmiemy przy następnej zmianie fokusu (reoffer)
    m_overriding = true;                 // overrideSelection od razu oddaje nam te dane (retainedSelectionReceived)
    m_compositor->overrideSelection(m_owned.get());
    m_overriding = false;
    if (focus && focus->client()) takeOverOffers(m_compositor, focus->client()->client(), m_owned);
}

void ClipboardHistory::reoffer()
{
    QTimer::singleShot(0, this, [this] {
        if (!m_owned || !m_compositor) return;
        own(m_owned);
    });
}

void ClipboardHistory::clientSetSelection(bool hasSource)
{
    if (!hasSource && m_current) setCurrent(nullptr);          // wyczyszczony (np. menedżer haseł po czasie)
    // nowy schowek programu (odczytujemy go – przejmiemy po odczycie) albo wyczyszczony (np. menedżer haseł po
    // czasie): nasze dane i zaplanowane przejęcie są już nieaktualne
    m_owned.reset();
    ++m_receivedSeq;
}

void ClipboardHistory::sendPasteKeys(bool shift)
{
    QWaylandSeat *seat = m_compositor ? m_compositor->defaultSeat() : nullptr;
    if (!seat || !seat->keyboardFocus()) return;
    // sendFullKeyEvent wysyła programowi stan modyfikatorów z QKeyEvent przed naciśnięciem
    const Qt::KeyboardModifiers mods = Qt::ControlModifier | (shift ? Qt::ShiftModifier : Qt::NoModifier);
    QKeyEvent press(QEvent::KeyPress, Qt::Key_V, mods, shift ? QStringLiteral("V") : QStringLiteral("v"));
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_V, mods, shift ? QStringLiteral("V") : QStringLiteral("v"));
    seat->sendFullKeyEvent(&press);
    seat->sendFullKeyEvent(&release);
    // …i z powrotem prawdziwy stan (nic nie jest wciśnięte) – inaczej program uznałby Ctrl za trzymany
    if (QWaylandKeyboard *kb = seat->keyboard())
        kb->sendKeyModifiers(seat->keyboardFocus()->client(), m_compositor->nextSerial());
}

void ClipboardHistory::remove(int id)
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries.at(i).id == id) {
            m_entries.removeAt(i);
            emit entriesChanged();
            return;
        }
}

void ClipboardHistory::clear()
{
    if (m_entries.isEmpty()) return;
    m_entries.clear();
    emit entriesChanged();
}

QImage ClipboardHistory::image(int id) const
{
    for (const Entry &e : m_entries)
        if (e.id == id) return e.image;
    return {};
}

KafelCompositor::KafelCompositor(QObject *parent)
{
    setParent(parent);
    setRetainedSelectionEnabled(true);
    ClipboardHistory::instance()->setCompositor(this);
}

// Dostęp do prywatnego QtWayland::DataDevice::m_selectionSource (jawna konkretyzacja szablonu pomija kontrolę dostępu)
namespace {
QtWayland::DataSource *&selectionSource(QtWayland::DataDevice *device);
template <QtWayland::DataSource *QtWayland::DataDevice::*Member> struct SelectionSourceAccess {
    friend QtWayland::DataSource *&selectionSource(QtWayland::DataDevice *device) { return device->*Member; }
};
template struct SelectionSourceAccess<&QtWayland::DataDevice::m_selectionSource>;

// Firefox (GTK 3) ustawia przy jednym kopiowaniu dwa razy to samo źródło. Qt anuluje wtedy poprzednie, nie sprawdzając, że
// to wciąż ono – program je niszczy i skopiowane dane przepadają. Qt dostanie prośbę tak, jakby poprzedniego nie było.
bool repeatedSelection(wl_resource *source)
{
    QWaylandCompositor *compositor = ClipboardHistory::instance()->compositor();
    QWaylandSeat *seat = compositor ? compositor->defaultSeat() : nullptr;
    QtWayland::DataDevice *device = seat ? QWaylandSeatPrivate::get(seat)->dataDevice() : nullptr;
    if (!source || !device) return false;
    QtWayland::DataSource *&current = selectionSource(device);
    if (!current || !current->resource() || current->resource()->handle != source) return false;
    current = nullptr;
    return true;
}

// Rejestrator protokołu libwayland: wl_data_device.set_selection widać od razu, zanim Qt odczyta dane
void protocolLogger(void *, wl_protocol_logger_type type, const wl_protocol_logger_message *msg)
{
    if (type != WL_PROTOCOL_LOGGER_REQUEST || !msg->resource || std::strcmp(msg->message->name, "set_selection") != 0)
        return;
    if (std::strcmp(wl_resource_get_class(msg->resource), "wl_data_device") != 0)
        return;
    auto *source = msg->arguments_count > 0 ? reinterpret_cast<wl_resource *>(msg->arguments[0].o) : nullptr;
    if (repeatedSelection(source)) return;          // odczyt i przejęcie tego źródła już trwają
    ClipboardHistory::instance()->clientSetSelection(source);
}
}

void KafelCompositor::create()
{
    QWaylandQuickCompositorQuickExtensionContainer::create();
    InputMethod::instance()->setCompositor(this);
    Osk::instance()->setCompositor(this);         // klawiatura ekranowa: fokus, pola tekstowe, pisanie
    if (display()) {
        wl_display_add_protocol_logger(display(), protocolLogger, nullptr);
        ProtocolCompat::install(display(), this);       // wl_pointer.frame, akcje przeciągania (wl_seat 5, schowek 3)
        new DragTracker(this);                    // cel przeciągania między programami
    }
}

void KafelCompositor::setKeyRepeat(int rate, int delay)
{
    if (QWaylandKeyboard *k = defaultSeat() ? defaultSeat()->keyboard() : nullptr) {
        k->setRepeatRate(quint32(rate));
        k->setRepeatDelay(quint32(delay));
    }
    ProtocolCompat::sendRepeatInfo(rate, delay);
}

QWaylandPointer *KafelCompositor::createPointerDevice(QWaylandSeat *seat)
{
    return new TabletPointer(seat);
}

void KafelCompositor::retainedSelectionReceived(QMimeData *mimeData)
{
    ClipboardHistory::instance()->received(mimeData);
}

QImage ClipImageProvider::requestImage(const QString &id, QSize *size, const QSize &requested)
{
    QImage img = ClipboardHistory::instance()->image(id.section(QLatin1Char('?'), 0, 0).toInt());
    if (!img.isNull() && requested.isValid() && (img.width() > requested.width() || img.height() > requested.height()))
        img = img.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (size) *size = img.size();
    return img;
}
