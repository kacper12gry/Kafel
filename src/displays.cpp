#include "displays.h"

#include <QGuiApplication>
#include <QWindow>

#include <algorithm>

Displays::Displays(QObject *parent) : QAbstractListModel(parent)
{
    connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *s) { watch(s); rebuild(); });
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
                     .arg(s == QGuiApplication::primaryScreen() ? QStringLiteral(" (główny)") : QString());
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
    QList<QScreen *> want;
    for (QScreen *s : QGuiApplication::screens())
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

int Displays::count() const { return int(QGuiApplication::screens().size()); }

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
    for (QScreen *s : QGuiApplication::screens())
        if (QRectF(s->geometry()).contains(QPointF(x, y))) return s->name();
    return {};
}

QString Displays::neighbour(const QString &name, int direction) const
{
    QScreen *from = find(name);
    if (!from) return {};
    QList<QScreen *> all = QGuiApplication::screens();
    std::sort(all.begin(), all.end(), [](QScreen *a, QScreen *b) {
        return a->geometry().x() != b->geometry().x() ? a->geometry().x() < b->geometry().x() : a->geometry().y() < b->geometry().y();
    });
    const int i = int(all.indexOf(from)) + (direction < 0 ? -1 : 1);
    return i >= 0 && i < all.size() ? all.at(i)->name() : QString();
}

QVariantList Displays::all() const
{
    QList<QScreen *> all = QGuiApplication::screens();
    std::sort(all.begin(), all.end(), [](QScreen *a, QScreen *b) { return a->geometry().x() < b->geometry().x(); });
    QVariantList out;
    for (QScreen *s : std::as_const(all)) {
        const QRect g = s->geometry();
        out << QVariantMap { { "name", s->name() }, { "x", g.x() }, { "y", g.y() }, { "w", g.width() }, { "h", g.height() },
                             { "primary", s == QGuiApplication::primaryScreen() } };
    }
    return out;
}
