#include "windowgeometry.h"

#include <QtMath>
#include <algorithm>

namespace {
constexpr qreal kEdge = 3;       // strefa przyciągania przy krawędzi (px)
constexpr qreal kCorner = 80;    // narożnik = ćwiartka
constexpr qreal kCascade = 28;   // przesunięcie kolejnych okien w kaskadzie
constexpr qreal kVisible = 96;   // ile ramki musi zostać na ekranie w poziomie

bool isRightZone(const QString &z) { return z == QLatin1String("right") || z == QLatin1String("tr") || z == QLatin1String("br"); }
bool isBottomZone(const QString &z) { return z == QLatin1String("bl") || z == QLatin1String("br"); }
}

QString WindowGeometry::zoneAt(const QPointF &p, const QRectF &a)
{
    if (a.isEmpty()) return {};
    const qreal x = p.x() - a.left(), y = p.y() - a.top();
    if (x <= kEdge)
        return y < kCorner ? QStringLiteral("tl") : y > a.height() - kCorner ? QStringLiteral("bl") : QStringLiteral("left");
    if (x >= a.width() - 1 - kEdge)
        return y < kCorner ? QStringLiteral("tr") : y > a.height() - kCorner ? QStringLiteral("br") : QStringLiteral("right");
    if (y <= kEdge)
        return x < kCorner ? QStringLiteral("tl") : x > a.width() - kCorner ? QStringLiteral("tr") : QStringLiteral("max");
    return {};
}

QRectF WindowGeometry::zoneRect(const QString &zone, const QRectF &a)
{
    const qreal hw = qRound(a.width() / 2), hh = qRound(a.height() / 2);
    if (zone == QLatin1String("left")) return QRectF(a.left(), a.top(), hw, a.height());
    if (zone == QLatin1String("right")) return QRectF(a.left() + hw, a.top(), a.width() - hw, a.height());
    if (zone == QLatin1String("tl")) return QRectF(a.left(), a.top(), hw, hh);
    if (zone == QLatin1String("tr")) return QRectF(a.left() + hw, a.top(), a.width() - hw, hh);
    if (zone == QLatin1String("bl")) return QRectF(a.left(), a.top() + hh, hw, a.height() - hh);
    if (zone == QLatin1String("br")) return QRectF(a.left() + hw, a.top() + hh, a.width() - hw, a.height() - hh);
    if (zone == QLatin1String("max")) return a;
    return {};
}

QPointF WindowGeometry::tiledPosition(const QString &zone, const QSizeF &frame, const QRectF &area)
{
    const QRectF z = zoneRect(zone, area);
    if (z.isEmpty()) return area.topLeft();
    const qreal x = isRightZone(zone) ? z.right() - frame.width() : z.left();
    const qreal y = isBottomZone(zone) ? z.bottom() - frame.height() : z.top();
    return QPointF(std::max(area.left(), x), std::max(area.top(), y));
}

static qreal clampAxis(qreal pos, qreal size, qreal lo, qreal hi)
{
    // okno mieści się: całe w [lo, hi]; większe od obszaru: początek na lo
    if (size >= hi - lo) return lo;
    return std::clamp(pos, lo, hi - size);
}

QPointF WindowGeometry::placeNew(const QSizeF &frame, const QRectF &area, const QVariantList &occupied, const QRectF &parent)
{
    if (parent.isValid() && !parent.isEmpty()) {
        const QPointF c = parent.center() - QPointF(frame.width() / 2, frame.height() / 2);
        return QPointF(clampAxis(qRound(c.x()), frame.width(), area.left(), area.right()),
                       clampAxis(qRound(c.y()), frame.height(), area.top(), area.bottom()));
    }
    QPointF p(qRound(area.left() + (area.width() - frame.width()) / 2), qRound(area.top() + (area.height() - frame.height()) / 2));
    p = QPointF(clampAxis(p.x(), frame.width(), area.left(), area.right()), clampAxis(p.y(), frame.height(), area.top(), area.bottom()));
    // kaskada: nie kładziemy okna dokładnie na innym (ten sam lewy górny róg ± kilka px)
    auto taken = [&occupied](const QPointF &q) {
        for (const QVariant &v : occupied) {
            const QRectF r = v.toRectF();
            if (qAbs(r.left() - q.x()) < 8 && qAbs(r.top() - q.y()) < 8) return true;
        }
        return false;
    };
    const QPointF start = p;
    for (int i = 1; i <= 24 && taken(p); ++i) {
        p = start + QPointF(kCascade * i, kCascade * i);
        if (p.x() + frame.width() > area.right() || p.y() + frame.height() > area.bottom())
            p = QPointF(area.left() + kCascade * (i % 8), area.top() + kCascade * (i % 8));
    }
    return QPointF(clampAxis(p.x(), frame.width(), area.left(), area.right()), clampAxis(p.y(), frame.height(), area.top(), area.bottom()));
}

QPointF WindowGeometry::keepOnScreen(const QPointF &pos, const QSizeF &frame, const QRectF &area, qreal grab)
{
    const qreal visible = std::min(frame.width(), kVisible);
    const qreal x = std::clamp(pos.x(), area.left() - frame.width() + visible, std::max(area.left(), area.right() - visible));
    const qreal y = std::clamp(pos.y(), area.top(), std::max(area.top(), area.bottom() - std::max<qreal>(grab, 1)));
    return QPointF(x, y);
}

QSize WindowGeometry::clampToClient(const QSize &size, const QSize &clientMin, const QSize &clientMax)
{
    int w = size.width(), h = size.height();
    if (clientMax.width() > 0) w = std::min(w, clientMax.width());
    if (clientMax.height() > 0) h = std::min(h, clientMax.height());
    if (clientMin.width() > 0) w = std::max(w, clientMin.width());
    if (clientMin.height() > 0) h = std::max(h, clientMin.height());
    return QSize(w, h);
}

bool WindowGeometry::resizable(const QSize &clientMin, const QSize &clientMax)
{
    const bool fixedW = clientMin.width() > 0 && clientMin.width() == clientMax.width();
    const bool fixedH = clientMin.height() > 0 && clientMin.height() == clientMax.height();
    return !(fixedW && fixedH);
}

QSize WindowGeometry::resizeTarget(const QSizeF &start, const QPointF &d, int edges, const QSize &clientMin,
                                   const QSize &clientMax, const QSize &minimum, const QSizeF &limit)
{
    qreal w = start.width() + ((edges & Right) ? d.x() : (edges & Left) ? -d.x() : 0);
    qreal h = start.height() + ((edges & Bottom) ? d.y() : (edges & Top) ? -d.y() : 0);
    if (limit.isValid() && !limit.isEmpty()) {
        w = std::min(w, limit.width());
        h = std::min(h, limit.height());
    }
    w = std::max<qreal>(w, minimum.width());
    h = std::max<qreal>(h, minimum.height());
    return clampToClient(QSize(qRound(w), qRound(h)), clientMin, clientMax);
}

QPointF WindowGeometry::anchoredPosition(const QRectF &start, const QSizeF &frame, int edges)
{
    return QPointF((edges & Left) ? start.right() - frame.width() : start.left(),
                   (edges & Top) ? start.bottom() - frame.height() : start.top());
}

QPointF WindowGeometry::unsnapOffset(const QPointF &pointer, const QRectF &frame, qreal normalWidth, qreal grabY)
{
    const qreal ratio = frame.width() > 0 ? std::clamp((pointer.x() - frame.left()) / frame.width(), 0.0, 1.0) : 0.5;
    const qreal offY = std::clamp(pointer.y() - frame.top(), 0.0, std::max<qreal>(grabY, 1));
    return QPointF(qRound(ratio * normalWidth), offY);
}

// ---------- xdg_positioner ----------
namespace {
// Qt::Edges: Top 1, Left 2, Right 4, Bottom 8
QPoint anchorPoint(const QRect &r, int anchor)
{
    const int x = (anchor & Qt::LeftEdge) ? r.x() : (anchor & Qt::RightEdge) ? r.x() + r.width() : r.x() + r.width() / 2;
    const int y = (anchor & Qt::TopEdge) ? r.y() : (anchor & Qt::BottomEdge) ? r.y() + r.height() : r.y() + r.height() / 2;
    return QPoint(x, y);
}
QRect placeAt(const QRect &anchorRect, int anchor, int gravity, const QPoint &offset, const QSize &size)
{
    const QPoint a = anchorPoint(anchorRect, anchor) + offset;
    const int x = (gravity & Qt::LeftEdge) ? a.x() - size.width() : (gravity & Qt::RightEdge) ? a.x() : a.x() - size.width() / 2;
    const int y = (gravity & Qt::TopEdge) ? a.y() - size.height() : (gravity & Qt::BottomEdge) ? a.y() : a.y() - size.height() / 2;
    return QRect(QPoint(x, y), size);
}
int flipH(int e) { return (e & ~(Qt::LeftEdge | Qt::RightEdge)) | ((e & Qt::LeftEdge) ? Qt::RightEdge : 0) | ((e & Qt::RightEdge) ? Qt::LeftEdge : 0); }
int flipV(int e) { return (e & ~(Qt::TopEdge | Qt::BottomEdge)) | ((e & Qt::TopEdge) ? Qt::BottomEdge : 0) | ((e & Qt::BottomEdge) ? Qt::TopEdge : 0); }
bool fitsX(const QRect &r, const QRect &b) { return r.x() >= b.x() && r.x() + r.width() <= b.x() + b.width(); }
bool fitsY(const QRect &r, const QRect &b) { return r.y() >= b.y() && r.y() + r.height() <= b.y() + b.height(); }
}

QRect WindowGeometry::popupGeometry(const QRect &anchorRect, int anchorEdges, int gravityEdges, const QPoint &offset,
                                    const QSize &size, int flip, int slide, int resize, const QRect &bounds)
{
    QRect r = placeAt(anchorRect, anchorEdges, gravityEdges, offset, size);
    if (bounds.isEmpty()) return r;

    // poziomo: odbicie (kotwica i grawitacja na drugą stronę, przesunięcie też), przesunięcie, zmniejszenie
    if (!fitsX(r, bounds) && (flip & Qt::Horizontal)) {
        const QRect f = placeAt(anchorRect, flipH(anchorEdges), flipH(gravityEdges), QPoint(-offset.x(), offset.y()), size);
        if (fitsX(f, bounds)) r.moveLeft(f.x());
    }
    if (!fitsX(r, bounds) && (slide & Qt::Horizontal)) {
        if (r.x() + r.width() > bounds.x() + bounds.width()) r.moveLeft(bounds.x() + bounds.width() - r.width());
        if (r.x() < bounds.x()) r.moveLeft(bounds.x());
    }
    if (!fitsX(r, bounds) && (resize & Qt::Horizontal)) {
        const int l = std::max(r.x(), bounds.x()), rt = std::min(r.x() + r.width(), bounds.x() + bounds.width());
        if (rt - l > 0) { r.setLeft(l); r.setWidth(rt - l); }
    }
    // pionowo
    if (!fitsY(r, bounds) && (flip & Qt::Vertical)) {
        const QRect f = placeAt(anchorRect, flipV(anchorEdges), flipV(gravityEdges), QPoint(offset.x(), -offset.y()), size);
        if (fitsY(f, bounds)) r.moveTop(f.y());
    }
    if (!fitsY(r, bounds) && (slide & Qt::Vertical)) {
        if (r.y() + r.height() > bounds.y() + bounds.height()) r.moveTop(bounds.y() + bounds.height() - r.height());
        if (r.y() < bounds.y()) r.moveTop(bounds.y());
    }
    if (!fitsY(r, bounds) && (resize & Qt::Vertical)) {
        const int t = std::max(r.y(), bounds.y()), b = std::min(r.y() + r.height(), bounds.y() + bounds.height());
        if (b - t > 0) { r.setTop(t); r.setHeight(b - t); }
    }
    return r;
}
