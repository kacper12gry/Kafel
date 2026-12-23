#include "displays.h"
#include "translator.h"

#include <QtGui/private/qhighdpiscaling_p.h>
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandQuickItem>
#include <QQuickWindow>
#include <QTimer>
#include <qpa/qplatformscreen.h>
#include <qpa/qplatformwindow.h>
#include <qpa/qwindowsysteminterface.h>

#include <QGuiApplication>
#include <QWindow>

#include <algorithm>
#include <cmath>

namespace ActiveScreens {
static QStringList g_off;
void setOff(const QStringList &names) { g_off = names; }
QStringList off() { return g_off; }
bool isOff(const QScreen *s) { return s && s != QGuiApplication::primaryScreen() && g_off.contains(s->name()); }
static QStringList g_mirrors;
void setMirrors(const QStringList &names) { g_mirrors = names; }
QStringList mirrors() { return g_mirrors; }
bool isMirror(const QScreen *s) { return s && s != QGuiApplication::primaryScreen() && !isOff(s) && g_mirrors.contains(s->name()); }
QRectF fitted(const QSizeF &picture, const QSizeF &screen)
{
    const QSizeF s = picture.scaled(screen, Qt::KeepAspectRatio);
    return QRectF(QPointF((screen.width() - s.width()) / 2, (screen.height() - s.height()) / 2), s);
}
QList<QScreen *> list()
{
    QList<QScreen *> out;
    for (QScreen *s : QGuiApplication::screens()) if (isUsed(s)) out << s;
    return out;
}
}

void MirrorModel::set(const QStringList &names)
{
    for (int i = int(m_names.size()) - 1; i >= 0; --i)
        if (!names.contains(m_names.at(i))) {
            qInfo("kafel: ekran %s nie jest już kopią głównego", qPrintable(m_names.at(i)));
            beginRemoveRows({}, i, i);
            m_names.removeAt(i);
            endRemoveRows();
        }
    for (const QString &n : names)
        if (!m_names.contains(n)) {
            qInfo("kafel: ekran %s jest kopią głównego", qPrintable(n));
            beginInsertRows({}, int(m_names.size()), int(m_names.size()));
            m_names << n;
            endInsertRows();
        }
}

Displays::Displays(const QVariantMap &scales, QObject *parent) : QAbstractListModel(parent)
{
    m_scale = qMax(1.0, qEnvironmentVariable("QT_SCALE_FACTOR").toDouble());
    setScales(m_scale, scales);                                            // zanim powstaną okna
    connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *s) { setScales(m_scale, m_own); watch(s); rebuild(); });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this](QScreen *s) {
        qInfo("kafel: ekran %s odłączony", qPrintable(s->name()));
        QMetaObject::invokeMethod(this, &Displays::rebuild, Qt::QueuedConnection);
    });
    connect(qApp, &QGuiApplication::primaryScreenChanged, this, [this](QScreen *) { rebuild(); });
    for (QScreen *s : QGuiApplication::screens()) watch(s);
    rebuild();
    QStringList names;
    for (QScreen *s : QGuiApplication::screens()) {
        const QRect g = s->geometry();
        names << QStringLiteral("%1 %2x%3+%4+%5%6").arg(s->name()).arg(g.width()).arg(g.height()).arg(g.x()).arg(g.y())
                     .arg(s == QGuiApplication::primaryScreen() ? tl(" (główny)") : QString());
    }
    qInfo("kafel: ekrany: %s", qPrintable(names.join(QStringLiteral(", "))));
}

void Displays::watch(QScreen *s)
{
    connect(s, &QScreen::refreshRateChanged, this, &Displays::refreshRateChanged);
    connect(s, &QScreen::geometryChanged, this, [this, s] {
        const int row = m_extra.indexOf(s);
        if (row >= 0) emit dataChanged(index(row), index(row), { GeometryRole });
        emit geometryChanged();
    });
}

// Wiersze = ekrany poza głównym, od lewej. Zmiany wierszami: usunięte ekrany znikają, nowe dochodzą,
// pozostałe zostają (ich okna nie są tworzone od nowa).
void Displays::rebuild()
{
    QScreen *primary = QGuiApplication::primaryScreen();
    const QString primaryName = primary ? primary->name() : QString();
    // Inny ekran główny, a dawny dalej działa: ten sam wiersz (i okno ExtraScreen) przechodzi na dawny główny.
    // Usunięcie i dodanie postawiłoby na chwilę dwa okna na jednym ekranie (eglfs: koniec programu).
    if (const int row = primary && !m_primary.isEmpty() && primaryName != m_primary ? int(m_extra.indexOf(primary)) : -1; row >= 0) {
        QScreen *old = nullptr;
        for (QScreen *s : QGuiApplication::screens()) if (s->name() == m_primary) old = s;
        if (old) {
            emit swapping(m_primary);
            m_extra[row] = old;
            m_primary = primaryName;
            emit dataChanged(index(row), index(row), { NameRole, GeometryRole, DescriptionRole });
            emit primaryChanged();
        }
    }
    QList<QScreen *> want;
    for (QScreen *s : ActiveScreens::list())
        if (s != primary) want << s;
    std::sort(want.begin(), want.end(), [](QScreen *a, QScreen *b) {
        return a->geometry().x() != b->geometry().x() ? a->geometry().x() < b->geometry().x() : a->geometry().y() < b->geometry().y();
    });

    for (int i = m_extra.size() - 1; i >= 0; --i)
        if (!m_extra.at(i) || !want.contains(m_extra.at(i).data())) {
            qInfo("kafel: ekran dodatkowy %s usunięty", m_extra.at(i) ? qPrintable(m_extra.at(i)->name()) : "(zniknął)");
            beginRemoveRows({}, i, i);
            m_extra.removeAt(i);
            endRemoveRows();
        }
    QStringList copies;
    for (QScreen *s : QGuiApplication::screens()) if (ActiveScreens::isMirror(s)) copies << s->name();
    m_mirrors.set(copies);
    for (QScreen *s : std::as_const(want))
        if (!m_extra.contains(s)) {
            const int row = int(m_extra.size());
            beginInsertRows({}, row, row);
            m_extra.append(s);
            endInsertRows();
            qInfo("kafel: ekran dodatkowy %s %dx%d+%d+%d", qPrintable(s->name()), s->geometry().width(), s->geometry().height(),
                  s->geometry().x(), s->geometry().y());
        }
    if (primaryName != m_primary) {
        m_primary = primaryName;
        emit primaryChanged();
    }
    emit geometryChanged();
    emit countChanged();
    emit pixelRatioChanged();
}

int Displays::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_extra.size()); }

QVariant Displays::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_extra.size()) return {};
    QScreen *s = m_extra.at(index.row());
    if (!s) return {};
    switch (role) {
    case NameRole: return s->name();
    case GeometryRole: return s->geometry();
    case DescriptionRole: return s->model().isEmpty() ? s->name() : (s->manufacturer() + QLatin1Char(' ') + s->model()).trimmed();
    }
    return {};
}

QHash<int, QByteArray> Displays::roleNames() const
{
    return { { NameRole, "name" }, { GeometryRole, "geometry" }, { DescriptionRole, "description" } };
}

QString Displays::primaryName() const { return m_primary; }

QRect Displays::primaryGeometry() const
{
    QScreen *p = QGuiApplication::primaryScreen();
    return p ? p->geometry() : QRect();
}

int Displays::count() const { return int(ActiveScreens::list().size()); }

qreal Displays::pixelRatio() const
{
    const QScreen *p = QGuiApplication::primaryScreen();
    return p ? p->devicePixelRatio() : 1.0;
}

static void updateSurfaceSizes(QQuickItem *item)
{
    // QWaylandQuickItem dzieli rozmiar przez skalę okna tylko przy zmianach powierzchni i wyjścia
    if (auto *w = qobject_cast<QWaylandQuickItem *>(item)) QMetaObject::invokeMethod(w, "updateSize");
    for (QQuickItem *c : item->childItems()) updateSurfaceSizes(c);
}

QVariantMap Displays::scales() const
{
    QVariantMap out;
    for (const QScreen *s : QGuiApplication::screens()) out.insert(s->name(), s->devicePixelRatio());
    return out;
}

void Displays::refreshWindows()
{
    for (QWindow *w : QGuiApplication::topLevelWindows())
        if (w->handle()) {
            QWindowSystemInterface::handleWindowDevicePixelRatioChanged(w);
            QWindowSystemInterface::handleGeometryChange(w, w->handle()->geometry());
        }
    QWindowSystemInterface::flushWindowSystemEvents(QEventLoop::ExcludeUserInputEvents);
    QTimer::singleShot(0, qApp, [] {                                       // po zmianie skali wl_output (powiązania QML)
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (auto *q = qobject_cast<QQuickWindow *>(w)) { updateSurfaceSizes(q->contentItem()); q->update(); }
    });
}

bool Displays::setScales(double base, const QVariantMap &own)
{
    base = qBound(1.0, base, 4.0);
    bool changed = !qFuzzyCompare(base, m_scale);
    if (changed) {
        // Qt ostrzega, że to przed oknami; rozmiary i skalę okien podajemy niżej sami
        const QtMessageHandler handler = qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
        QHighDpiScaling::setGlobalFactor(base);
        qInstallMessageHandler(handler);
    }
    m_scale = base;
    m_own = own;
    // współczynnik ekranu mnoży się przez wspólny; ekrany bez własnej skali (też podłączone później) mają samą wspólną
    for (QScreen *s : QGuiApplication::screens()) {
        const double want = qBound(1.0, own.value(s->name(), base).toDouble(), 4.0);
        if (qFuzzyCompare(QHighDpiScaling::factor(s), want)) continue;
        double f = want / base;                                            // iloczyn ma dać dokładnie want (1,25, nie 1,2499…)
        for (const double g : { f, std::nextafter(f, 0.0), std::nextafter(f, 9.0) }) if (g * base == want) { f = g; break; }
        QHighDpiScaling::setScreenFactor(s, f);
        changed = true;
    }
    if (!changed) return false;
    QStringList text;
    for (QScreen *s : QGuiApplication::screens()) {
        text << QStringLiteral("%1 %2%").arg(s->name()).arg(qRound(s->devicePixelRatio() * 100));
        QWindowSystemInterface::handleScreenGeometryChange(s, s->handle()->geometry(), s->handle()->availableGeometry());
    }
    qInfo("kafel: skala: %s", qPrintable(text.join(QStringLiteral(", "))));
    refreshWindows();
    emit pixelRatioChanged();
    return true;
}

void Displays::syncRate(QObject *object) const
{
    auto *o = qobject_cast<QWaylandOutput *>(object);
    const QWindow *w = o ? o->window() : nullptr;
    if (!w || !w->screen()) return;
    const QWaylandOutputMode now = o->currentMode(), mode((QSizeF(w->size()) * w->devicePixelRatio()).toSize(), qRound(w->screen()->refreshRate() * 1000));
    if (!mode.isValid() || now == mode) return;
    if (!o->modes().contains(mode)) o->addMode(mode, true);
    o->setCurrentMode(mode);
}

QScreen *Displays::find(const QString &name) const
{
    if (name.isEmpty()) return QGuiApplication::primaryScreen();
    for (QScreen *s : QGuiApplication::screens())
        if (s->name() == name) return s;
    return nullptr;
}

void Displays::place(QWindow *window, const QString &name)
{
    QScreen *s = find(name);
    if (!window || !s) return;
    if (window->screen() != s) window->setScreen(s);
    window->setGeometry(s->geometry());
    // w trybie zagnieżdżonym (testy na Xvfb) bez menedżera okien pełny ekran = okno o rozmiarze ekranu
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("xcb") || platform == QLatin1String("wayland")) window->show();
    else window->showFullScreen();
}

QRect Displays::geometryOf(const QString &name) const
{
    QScreen *s = find(name);
    return s ? s->geometry() : QRect();
}

QString Displays::screenAt(qreal x, qreal y) const
{
    for (QScreen *s : ActiveScreens::list())
        if (QRectF(s->geometry()).contains(QPointF(x, y))) return s->name();
    return {};
}

QString Displays::neighbour(const QString &name, int direction) const
{
    QScreen *from = find(name);
    if (!from) return {};
    QList<QScreen *> all = ActiveScreens::list();
    std::sort(all.begin(), all.end(), [](QScreen *a, QScreen *b) {
        return a->geometry().x() != b->geometry().x() ? a->geometry().x() < b->geometry().x() : a->geometry().y() < b->geometry().y();
    });
    const int i = int(all.indexOf(from)) + (direction < 0 ? -1 : 1);
    return i >= 0 && i < all.size() ? all.at(i)->name() : QString();
}

QVariantList Displays::all() const
{
    QList<QScreen *> all = ActiveScreens::list();
    std::sort(all.begin(), all.end(), [](QScreen *a, QScreen *b) { return a->geometry().x() < b->geometry().x(); });
    QVariantList out;
    for (QScreen *s : std::as_const(all)) {
        const QRect g = s->geometry();
        out << QVariantMap { { "name", s->name() }, { "x", g.x() }, { "y", g.y() }, { "w", g.width() }, { "h", g.height() },
                             { "primary", s == QGuiApplication::primaryScreen() } };
    }
    return out;
}
