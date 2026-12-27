#include "inputmethod.h"
#include "inputmethodlist.h"

#include "securitycontext.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTextCharFormat>
#include <QWaylandCompositor>
#include <QWaylandKeyboard>
#include <QWaylandKeymap>
#include <QWaylandSeat>
#include <QWaylandSurface>
#include <QWaylandSurfaceRole>
#include <QtGui/private/qinputmethod_p.h>
#include <QtGui/private/qxkbcommon_p.h>
#include <qpa/qplatforminputcontext.h>

#include <fcntl.h>
#include <memory>
#include <sys/mman.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

#include "qwayland-server-input-method-unstable-v2.h"
#include "qwayland-server-virtual-keyboard-unstable-v1.h"

namespace {
// wartości z zwp_text_input_v3 (content_hint, content_purpose)
uint hintOf(Qt::InputMethodHints h)
{
    uint out = 0;
    if (!(h & Qt::ImhNoPredictiveText)) out |= 0x1 | 0x2;             // completion, spellcheck
    if (!(h & Qt::ImhNoAutoUppercase)) out |= 0x4;
    if (h & Qt::ImhPreferLowercase) out |= 0x8;
    if (h & Qt::ImhPreferUppercase) out |= 0x10;
    if (h & Qt::ImhSensitiveData) out |= 0x80;
    if (h & Qt::ImhLatinOnly) out |= 0x100;
    if (h & Qt::ImhMultiLine) out |= 0x200;
    return out;
}

uint purposeOf(Qt::InputMethodHints h)
{
    if (h & Qt::ImhDigitsOnly) return 2;
    if (h & Qt::ImhFormattedNumbersOnly) return 3;
    if (h & Qt::ImhDialableCharactersOnly) return 4;
    if (h & Qt::ImhUrlCharactersOnly) return 5;
    if (h & Qt::ImhEmailCharactersOnly) return 6;
    if ((h & Qt::ImhDate) && (h & Qt::ImhTime)) return 12;
    if (h & Qt::ImhDate) return 10;
    if (h & Qt::ImhTime) return 11;
    return 0;
}

int parentOf(int pid)
{
    QFile f(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return 0;
    const QByteArray s = f.readAll();
    return s.mid(s.lastIndexOf(')') + 2).split(' ').value(1).toInt();
}
qint64 g_pid = 0;             // uruchomiona metoda
}

// ================= obiekty protokołu =================

class InputPopupV2 : public QtWaylandServer::zwp_input_popup_surface_v2
{
public:
    InputPopupV2(InputMethod *owner, wl_client *client, uint32_t id, QWaylandSurface *surface)
        : QtWaylandServer::zwp_input_popup_surface_v2(client, id, 1), m_owner(owner), m_surface(surface) {}
    QPointer<QWaylandSurface> surface() const { return m_surface; }
    static QWaylandSurfaceRole role;

protected:
    void zwp_input_popup_surface_v2_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_input_popup_surface_v2_destroy_resource(Resource *) override { m_owner->removePopup(this); delete this; }

private:
    InputMethod *m_owner;
    QPointer<QWaylandSurface> m_surface;
};
QWaylandSurfaceRole InputPopupV2::role("zwp_input_popup_surface_v2");

class KeyboardGrabV2 : public QtWaylandServer::zwp_input_method_keyboard_grab_v2
{
public:
    KeyboardGrabV2(InputMethod *owner, wl_client *client, uint32_t id) : QtWaylandServer::zwp_input_method_keyboard_grab_v2(client, id, 1), m_owner(owner) {}

protected:
    void zwp_input_method_keyboard_grab_v2_release(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_input_method_keyboard_grab_v2_destroy_resource(Resource *) override;

private:
    InputMethod *m_owner;
};

class InputMethodV2 : public QtWaylandServer::zwp_input_method_v2
{
public:
    InputMethodV2(InputMethod *owner, wl_client *client, uint32_t id) : QtWaylandServer::zwp_input_method_v2(client, id, 1), m_owner(owner) {}
    KeyboardGrabV2 *grab = nullptr;

protected:
    void zwp_input_method_v2_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_input_method_v2_destroy_resource(Resource *) override { m_owner->setMethodObject(nullptr); delete this; }
    void zwp_input_method_v2_commit_string(Resource *, const QString &text) override { m_pending.commit = text; }
    void zwp_input_method_v2_set_preedit_string(Resource *, const QString &text, int32_t begin, int32_t end) override
    {
        m_pending.preedit = text;
        m_pending.begin = begin;
        m_pending.end = end;
    }
    void zwp_input_method_v2_delete_surrounding_text(Resource *, uint32_t before, uint32_t after) override
    {
        m_pending.before = before;
        m_pending.after = after;
    }
    void zwp_input_method_v2_commit(Resource *, uint32_t) override { m_owner->apply(std::exchange(m_pending, {})); }
    void zwp_input_method_v2_get_input_popup_surface(Resource *r, uint32_t id, wl_resource *surface) override
    {
        QWaylandSurface *s = QWaylandSurface::fromResource(surface);
        if (s && s->setRole(&InputPopupV2::role, r->handle, error_role)) m_owner->addPopup(new InputPopupV2(m_owner, r->client(), id, s));
    }
    void zwp_input_method_v2_grab_keyboard(Resource *r, uint32_t id) override { m_owner->setGrab(new KeyboardGrabV2(m_owner, r->client(), id)); }

private:
    InputMethod *m_owner;
    InputMethod::Pending m_pending;
};

void KeyboardGrabV2::zwp_input_method_keyboard_grab_v2_destroy_resource(Resource *)
{
    m_owner->setGrab(nullptr);
    delete this;
}

class InputMethodManagerV2 : public QtWaylandServer::zwp_input_method_manager_v2
{
public:
    InputMethodManagerV2(InputMethod *owner, wl_display *d) : QtWaylandServer::zwp_input_method_manager_v2(d, 1), m_owner(owner) {}

protected:
    void zwp_input_method_manager_v2_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_input_method_manager_v2_get_input_method(Resource *r, wl_resource *, uint32_t id) override
    {
        if (!m_owner->running()) { m_owner->setMethodObject(new InputMethodV2(m_owner, r->client(), id)); return; }
        // druga naraz: obiekt, który nic nie robi
        struct Spare : QtWaylandServer::zwp_input_method_v2 {
            using zwp_input_method_v2::zwp_input_method_v2;
            void zwp_input_method_v2_destroy(Resource *res) override { wl_resource_destroy(res->handle); }
            void zwp_input_method_v2_destroy_resource(Resource *) override { delete this; }
        };
        (new Spare(r->client(), id, 1))->send_unavailable();
    }

private:
    InputMethod *m_owner;
};

class VirtualKeyboardV1 : public QtWaylandServer::zwp_virtual_keyboard_v1
{
public:
    VirtualKeyboardV1(InputMethod *owner, wl_client *client, uint32_t id) : QtWaylandServer::zwp_virtual_keyboard_v1(client, id, 1), m_owner(owner) {}

protected:
    void zwp_virtual_keyboard_v1_destroy(Resource *r) override { wl_resource_destroy(r->handle); }
    void zwp_virtual_keyboard_v1_destroy_resource(Resource *) override { delete this; }
    void zwp_virtual_keyboard_v1_keymap(Resource *, uint32_t, int32_t fd, uint32_t) override { ::close(fd); }     // układ jest nasz
    void zwp_virtual_keyboard_v1_key(Resource *, uint32_t, uint32_t key, uint32_t state) override { m_owner->virtualKey(key, state); }

private:
    InputMethod *m_owner;
};

class VirtualKeyboardManagerV1 : public QtWaylandServer::zwp_virtual_keyboard_manager_v1
{
public:
    VirtualKeyboardManagerV1(InputMethod *owner, wl_display *d) : QtWaylandServer::zwp_virtual_keyboard_manager_v1(d, 1), m_owner(owner) {}

protected:
    void zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(Resource *r, wl_resource *, uint32_t id) override { new VirtualKeyboardV1(m_owner, r->client(), id); }

private:
    InputMethod *m_owner;
};

// Qt mówi o zmianach w polu z fokusem (tekst, kursor, włączenie) tylko kontekstowi wejścia
class InputMethodContext : public QPlatformInputContext
{
public:
    explicit InputMethodContext(InputMethod *owner) : m_owner(owner) {}
    bool isValid() const override { return true; }
    void update(Qt::InputMethodQueries q) override { m_owner->queriesChanged(q); }
    void reset() override { m_owner->restart(); }
    void commit() override { m_owner->restart(); }

private:
    InputMethod *m_owner;
};

// ================= uruchamianie =================

InputMethod *InputMethod::instance()
{
    static InputMethod *m = new InputMethod;
    return m;
}

InputMethod::InputMethod()
{
    m_clock.start();
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &InputMethod::launch);
    m_later.setSingleShot(true);
    m_later.setInterval(0);                                           // kilka zmian pola naraz – jedna wiadomość
    connect(&m_later, &QTimer::timeout, this, &InputMethod::evaluate);
}

bool InputMethod::restricted(const char *interface)
{
    return !qstrcmp(interface, "zwp_input_method_manager_v2") || !qstrcmp(interface, "zwp_virtual_keyboard_manager_v1");
}

bool InputMethod::allowed(const wl_client *client)
{
    if (!g_pid || SecurityContextManager::sandboxed(const_cast<wl_client *>(client))) return false;
    pid_t pid = 0;
    wl_client_get_credentials(const_cast<wl_client *>(client), &pid, nullptr, nullptr);
    for (int i = 0; pid > 1 && i < 6; ++i, pid = parentOf(pid)) if (pid == g_pid) return true;
    return false;
}

void InputMethod::setCompositor(QWaylandCompositor *compositor)
{
    m_compositor = compositor;
    const auto hook = [this] {
        m_manager = new InputMethodManagerV2(this, m_compositor->display());
        m_keyboards = new VirtualKeyboardManagerV1(this, m_compositor->display());
        if (QWaylandSeat *seat = m_compositor->defaultSeat(); seat && seat->keymap()) {
            const auto rebuild = [this] { if (m_keymap) { buildKeymap(); sendKeymap(); } };
            for (const auto signal : { &QWaylandKeymap::layoutChanged, &QWaylandKeymap::variantChanged, &QWaylandKeymap::optionsChanged })
                connect(seat->keymap(), signal, this, rebuild, Qt::QueuedConnection);
        }
        if (!m_id.isEmpty()) launch();
    };
    if (compositor->isCreated()) hook();
    else connect(compositor, &QWaylandCompositor::createdChanged, this, hook);
}

void InputMethod::setMethod(const QString &id)
{
    if (id == m_id) return;
    m_id = id;
    m_starts.clear();
    m_retry.stop();
    if (m_process) {                                                  // stara kończy się, zanim ruszy nowa
        m_process->terminate();
        QTimer::singleShot(3000, m_process, &QProcess::kill);
    } else if (m_manager) launch();
}

void InputMethod::launch()
{
    if (m_id.isEmpty() || m_process) return;
    QStringList cmd = InputMethodList::command(m_id);
    if (cmd.isEmpty()) { qWarning("kafel: metoda wprowadzania %s nie jest zainstalowana", qUtf8Printable(m_id)); return; }       // bez tłumaczenia
    if (!m_context) {
        m_context = new InputMethodContext(this);
        QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = m_context;
        connect(qGuiApp, &QGuiApplication::focusObjectChanged, this, [this] { m_later.start(); });
        buildKeymap();
    }
    m_starts.append(m_clock.elapsed());
    m_process = new QProcess(this);
    m_process->setProcessEnvironment(environment ? environment() : QProcessEnvironment::systemEnvironment());
    m_process->setWorkingDirectory(QDir::homePath());
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_process->setStandardOutputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    connect(m_process, &QProcess::started, this, [this] { g_pid = m_process ? m_process->processId() : 0; });
    connect(m_process, &QProcess::finished, this, &InputMethod::finished);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finished(); });
    m_process->start(cmd.takeFirst(), cmd);
    qInfo("kafel: metoda wprowadzania %s uruchomiona", qUtf8Printable(m_id));       // bez tłumaczenia
}

void InputMethod::finished()
{
    if (!m_process) return;
    m_process->deleteLater();
    m_process = nullptr;
    g_pid = 0;
    if (m_id.isEmpty()) return;
    const qint64 now = m_clock.elapsed();
    m_starts.removeIf([now](qint64 t) { return now - t > 60000; });
    if (m_starts.size() >= 4) {
        qWarning("kafel: metoda wprowadzania %s kończy się od razu – nie uruchamiam jej ponownie", qUtf8Printable(m_id));       // bez tłumaczenia
        emit failed(InputMethodList::label(m_id));
        return;
    }
    m_retry.start(m_starts.isEmpty() ? 0 : 500);
}

void InputMethod::shutdown()
{
    m_id.clear();
    m_retry.stop();
    if (!m_process) return;
    m_process->disconnect(this);
    m_process->terminate();
}

// ================= pole tekstowe =================

int InputMethod::unitsBefore(const QString &text, int cursor, uint bytes)
{
    const QByteArray left = QStringView(text).left(cursor).toUtf8();
    return cursor - int(QString::fromUtf8(left.left(std::max<qsizetype>(0, left.size() - qsizetype(bytes)))).size());
}

int InputMethod::unitsAfter(const QString &text, int cursor, uint bytes)
{
    return int(QString::fromUtf8(QStringView(text).mid(cursor).toUtf8().left(bytes)).size());
}

int InputMethod::unitsAt(const QString &text, int byte)
{
    return byte < 0 ? byte : int(QString::fromUtf8(text.toUtf8().left(byte)).size());
}

QWindow *InputMethod::window() const
{
    const auto *item = qobject_cast<QQuickItem *>(m_field.data());
    return item ? item->window() : nullptr;
}

void InputMethod::queriesChanged(Qt::InputMethodQueries queries)
{
    if (!m_method) return;
    // to samo pole potrafi się wyłączyć i od razu włączyć (inne pole w tym samym oknie) – metoda musi to zobaczyć
    if ((queries & Qt::ImEnabled) && m_active && m_field) {
        QInputMethodQueryEvent q(Qt::ImEnabled);
        QCoreApplication::sendEvent(m_field, &q);
        if (!q.value(Qt::ImEnabled).toBool()) deactivate();
    }
    m_later.start();
}

void InputMethod::restart()
{
    if (!m_active || m_sending) return;
    deactivate();
    m_later.start();
}

void InputMethod::deactivate()
{
    if (!m_active) return;
    m_active = false;
    if (m_hasPreedit && m_field) {
        m_sending = true;
        QInputMethodEvent none;
        QCoreApplication::sendEvent(m_field, &none);
        m_sending = false;
    }
    m_hasPreedit = false;
    if (m_method) {
        m_method->send_deactivate();
        m_method->send_done();
    }
    emit changed();
}

void InputMethod::evaluate()
{
    QObject *field = m_method ? QGuiApplication::focusObject() : nullptr;
    if (field) {
        QInputMethodQueryEvent q(Qt::ImEnabled | Qt::ImHints);
        QCoreApplication::sendEvent(field, &q);
        if (!q.value(Qt::ImEnabled).toBool() || (Qt::InputMethodHints(q.value(Qt::ImHints).toInt()) & Qt::ImhHiddenText)) field = nullptr;
    }
    if (m_active && field != m_field) deactivate();
    if (!field) return;
    const bool fresh = !m_active;
    m_field = field;
    m_active = true;
    if (fresh) m_method->send_activate();
    sendState(fresh);
    if (fresh) emit changed();
}

void InputMethod::sendState(bool force)
{
    QInputMethodQueryEvent q(Qt::ImHints | Qt::ImSurroundingText | Qt::ImCursorPosition | Qt::ImAnchorPosition | Qt::ImCursorRectangle);
    QCoreApplication::sendEvent(m_field, &q);
    const QString text = q.value(Qt::ImSurroundingText).toString();
    const int pos = std::clamp(q.value(Qt::ImCursorPosition).toInt(), 0, int(text.size())), anchor = std::clamp(q.value(Qt::ImAnchorPosition).toInt(), 0, int(text.size()));
    const auto hints = Qt::InputMethodHints(q.value(Qt::ImHints).toInt());
    const bool words = force || text != m_text || pos != m_position || anchor != m_anchor;
    const bool kind = force || hintOf(hints) != m_hint || purposeOf(hints) != m_purpose;
    m_text = text; m_position = pos; m_anchor = anchor; m_hint = hintOf(hints); m_purpose = purposeOf(hints);
    if (words) {
        // najwyżej 4000 bajtów: tysiąc znaków z każdej strony kursora, bez rozcinania par zastępczych
        int from = std::max(0, pos - 600), to = std::min(int(text.size()), pos + 600);
        if (from > 0 && text.at(from).isLowSurrogate()) ++from;
        if (to < text.size() && text.at(to).isLowSurrogate()) --to;
        const QString part = text.mid(from, to - from);
        const auto bytes = [&](int at) { return uint(QStringView(part).left(std::clamp(at - from, 0, int(part.size()))).toUtf8().size()); };
        m_method->send_surrounding_text(part, bytes(pos), bytes(anchor));
        m_method->send_text_change_cause(1);
    }
    if (kind) m_method->send_content_type(m_hint, m_purpose);
    if (words || kind) m_method->send_done();
    const auto *item = qobject_cast<QQuickItem *>(m_field.data());
    const QRectF cursor = item ? item->mapRectToScene(q.value(Qt::ImCursorRectangle).toRectF()) : QRectF();
    if (cursor != m_cursor || force) { m_cursor = cursor; emit cursorChanged(); }
}

void InputMethod::apply(const Pending &p)
{
    if (!m_active || !m_field) return;
    if (p.commit.isEmpty() && p.preedit.isEmpty() && !p.before && !p.after && !m_hasPreedit) return;
    QList<QInputMethodEvent::Attribute> attributes;
    if (!p.preedit.isEmpty()) {
        QTextCharFormat line;
        line.setFontUnderline(true);
        attributes << QInputMethodEvent::Attribute(QInputMethodEvent::TextFormat, 0, int(p.preedit.size()), line);
        const int end = unitsAt(p.preedit, p.end);
        attributes << QInputMethodEvent::Attribute(QInputMethodEvent::Cursor, std::max(0, end), end < 0 ? 0 : 1);
    }
    QInputMethodEvent event(p.preedit, attributes);
    const int before = unitsBefore(m_text, m_position, p.before), after = unitsAfter(m_text, m_position, p.after);
    if (!p.commit.isEmpty() || before || after) event.setCommitString(p.commit, -before, before + after);
    m_hasPreedit = !p.preedit.isEmpty();
    m_sending = true;
    QCoreApplication::sendEvent(m_field, &event);
    m_sending = false;
}

void InputMethod::setMethodObject(InputMethodV2 *m)
{
    if (!m) {
        m_method = nullptr;                                           // metoda zniknęła: jej klawisze wracają do programu
        deactivate();
        m_text.clear();
        for (QKeyEvent *e : std::as_const(m_taken)) delete e;
        m_taken.clear();
    } else {
        m_method = m;
        m_later.start();
    }
    emit changed();
}

// ================= okienko z listą znaków =================

QList<QObject *> InputMethod::popups() const
{
    QList<QObject *> out;
    for (const InputPopupV2 *p : m_popups) if (p->surface()) out << p->surface().data();
    return out;
}

void InputMethod::addPopup(InputPopupV2 *p)
{
    m_popups << p;
    if (p->surface()) connect(p->surface(), &QWaylandSurface::surfaceDestroyed, this, &InputMethod::popupsChanged, Qt::QueuedConnection);
    emit popupsChanged();
}

void InputMethod::removePopup(InputPopupV2 *p)
{
    m_popups.removeAll(p);
    emit popupsChanged();
}

void InputMethod::placed(QObject *surface, const QRectF &item, qreal scale)
{
    for (InputPopupV2 *p : std::as_const(m_popups))
        if (p->surface() == surface) {
            const QRectF at = m_cursor.translated(-item.topLeft());
            const QRect r = QRectF(at.topLeft() / scale, at.size() / scale).toAlignedRect();
            p->send_text_input_rectangle(r.x(), r.y(), r.width(), r.height());
        }
}

// ================= klawisze =================

bool InputMethod::isModifier(quint32 sym)
{
    return (sym >= XKB_KEY_Shift_L && sym <= XKB_KEY_Hyper_R) || (sym >= XKB_KEY_ISO_Lock && sym <= XKB_KEY_ISO_Last_Group_Lock)
           || sym == XKB_KEY_ISO_Level5_Shift || sym == XKB_KEY_Num_Lock || sym == XKB_KEY_Scroll_Lock || sym == XKB_KEY_Mode_switch;
}

void InputMethod::buildKeymap()
{
    const QWaylandSeat *seat = m_compositor ? m_compositor->defaultSeat() : nullptr;
    if (!seat || !const_cast<QWaylandSeat *>(seat)->keymap()) return;
    const QWaylandKeymap *k = const_cast<QWaylandSeat *>(seat)->keymap();
    if (!m_xkb) m_xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    const QByteArray rules = k->rules().toLocal8Bit(), model = k->model().toLocal8Bit(), layout = k->layout().toLocal8Bit(), variant = k->variant().toLocal8Bit(), options = k->options().toLocal8Bit();
    const xkb_rule_names names { rules.constData(), model.constData(), layout.constData(), variant.constData(), options.constData() };
    xkb_keymap *map = m_xkb ? xkb_keymap_new_from_names(m_xkb, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
    if (!map) return;
    if (m_state) xkb_state_unref(m_state);
    if (m_keymap) xkb_keymap_unref(m_keymap);
    m_keymap = map;
    m_state = xkb_state_new(map);
}

void InputMethod::sendKeymap()
{
    if (!m_grab || !m_keymap) return;
    char *text = xkb_keymap_get_as_string(m_keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    const size_t size = text ? strlen(text) + 1 : 0;
    const int fd = text ? memfd_create("kafel-keymap", MFD_CLOEXEC | MFD_ALLOW_SEALING) : -1;
    if (fd >= 0 && ::write(fd, text, size) == ssize_t(size)) {
        ::fcntl(fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL);
        m_grab->send_keymap(1, fd, uint(size));
    }
    if (fd >= 0) ::close(fd);
    free(text);
    sendModifiers(true);
}

void InputMethod::sendModifiers(bool force)
{
    if (!m_grab || !m_state) return;
    const QList<uint> mods { xkb_state_serialize_mods(m_state, XKB_STATE_MODS_DEPRESSED), xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LATCHED),
                             xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED), xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_EFFECTIVE) };
    if (mods == m_sentMods && !force) return;
    m_sentMods = mods;
    m_grab->send_modifiers(m_compositor->nextSerial(), mods[0], mods[1], mods[2], mods[3]);
}

void InputMethod::setGrab(KeyboardGrabV2 *g)
{
    m_grab = g;
    if (!g) return;
    if (!m_keymap) buildKeymap();
    sendKeymap();
    if (const QWaylandSeat *seat = m_compositor->defaultSeat(); seat && seat->keyboard()) m_grab->send_repeat_info(int(seat->keyboard()->repeatRate()), int(seat->keyboard()->repeatDelay()));
}

void InputMethod::track(const QKeyEvent *e)
{
    if (!m_state || e->isAutoRepeat() || e->nativeScanCode() < 8) return;
    xkb_state_update_key(m_state, e->nativeScanCode(), e->type() == QEvent::KeyPress ? XKB_KEY_DOWN : XKB_KEY_UP);
}

void InputMethod::resetKeys()
{
    if (m_state) {
        const auto locked = xkb_state_serialize_mods(m_state, XKB_STATE_MODS_LOCKED);
        const auto layout = xkb_state_serialize_layout(m_state, XKB_STATE_LAYOUT_LOCKED);
        xkb_state_unref(m_state);
        m_state = xkb_state_new(m_keymap);
        xkb_state_update_mask(m_state, 0, 0, locked, 0, 0, layout);
    }
    const auto taken = std::exchange(m_taken, {});
    for (auto it = taken.cbegin(); it != taken.cend(); ++it) {
        if (m_grab) m_grab->send_key(m_compositor->nextSerial(), uint(m_clock.elapsed()), it.key(), 0);
        delete it.value();
    }
    m_passed.clear();
    sendModifiers();
}

bool InputMethod::key(QKeyEvent *e)
{
    if (m_injecting || e->nativeScanCode() < 8) return false;
    const uint code = e->nativeScanCode() - 8, time = uint(m_clock.elapsed());
    const bool press = e->type() == QEvent::KeyPress;
    if (isModifier(e->nativeVirtualKey())) {
        if (m_active && m_grab && !e->isAutoRepeat()) {
            m_grab->send_key(m_compositor->nextSerial(), time, code, press);
            sendModifiers();
        }
        return false;
    }
    if (!press) {
        if (e->isAutoRepeat()) return m_taken.contains(code) && !m_passed.contains(code);
        QKeyEvent *taken = m_taken.take(code);
        if (!taken) { m_passed.remove(code); return false; }
        delete taken;
        if (m_grab) m_grab->send_key(m_compositor->nextSerial(), time, code, 0);
        if (m_active && m_grab) return true;                          // puszczenie odda programowi virtualKey()
        return !m_passed.remove(code);                                // pole już nie jest aktywne, a program widział naciśnięcie
    }
    if (e->isAutoRepeat() && m_taken.contains(code)) return !m_passed.contains(code);      // oddany klawisz powtarza się wprost
    if (!m_active || !m_grab || e->isAutoRepeat()) return false;
    m_passed.remove(code);
    delete m_taken.take(code);
    m_taken.insert(code, e->clone());
    sendModifiers();
    m_grab->send_key(m_compositor->nextSerial(), time, code, 1);
    return true;
}

void InputMethod::deliver(QKeyEvent *e)
{
    QWindow *w = QGuiApplication::focusWindow();
    if (!w) return;
    e->setAccepted(false);
    m_injecting = true;
    QCoreApplication::sendEvent(w, e);
    m_injecting = false;
}

// Klawisz, którego metoda nie chce, wraca do pola tą samą drogą co z klawiatury
void InputMethod::virtualKey(uint code, bool pressed)
{
    const xkb_keycode_t kc = code + 8;
    if (!m_state) return;
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(m_state, kc);
    if (isModifier(sym)) return;                                      // program już je dostał
    if (pressed ? m_passed.contains(code) || !m_active : !m_passed.contains(code)) return;       // powtórzenie albo cudze puszczenie
    if (const QKeyEvent *real = m_taken.value(code); pressed && real) {
        m_passed.insert(code);
        const std::unique_ptr<QKeyEvent> copy(real->clone());
        deliver(copy.get());
        return;
    }
    const Qt::KeyboardModifiers mods = QXkbCommon::modifiers(m_state, sym) & ~(Qt::MetaModifier | Qt::KeypadModifier);
    if (pressed) m_passed.insert(code);
    else m_passed.remove(code);
    QKeyEvent made(pressed ? QEvent::KeyPress : QEvent::KeyRelease, QXkbCommon::keysymToQtKey(sym, mods, m_state, kc), mods, kc, sym, 0, QXkbCommon::lookupString(m_state, kc));
    deliver(&made);
}
