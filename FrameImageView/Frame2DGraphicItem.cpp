#include "Frame2DGraphicItem.h"

#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QStyleOptionGraphicsItem>

#include <algorithm>
#include <cmath>

namespace {

constexpr qreal kHandleSizePx = 8.0;   // 手柄方块边长（屏幕像素）
constexpr qreal kHitTolPx = 8.0;       // 命中容差（屏幕像素）

QPolygonF polyFromDoubles(const std::vector<double>& v)
{
    QPolygonF poly;
    for (size_t i = 0; i + 1 < v.size(); i += 2)
        poly << QPointF(v[i], v[i + 1]);
    return poly;
}

qreal pointSegDist(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const qreal len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 < 1e-12)
        return QLineF(p, a).length();
    qreal t = ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2;
    t = std::clamp(t, 0.0, 1.0);
    return QLineF(p, a + ab * t).length();
}

qreal distToPoly(const QPolygonF& poly, const QPointF& p, bool closed)
{
    qreal best = 1e300;
    const int n = poly.size();
    if (n == 0)
        return best;
    if (n == 1)
        return QLineF(p, poly[0]).length();
    for (int i = 0; i + 1 < n; ++i)
        best = std::min(best, pointSegDist(p, poly[i], poly[i + 1]));
    if (closed && n > 2)
        best = std::min(best, pointSegDist(p, poly[n - 1], poly[0]));
    return best;
}

} // namespace

Frame2DGraphicItem::Frame2DGraphicItem(Frame2DGraphicBase* graphic, bool editable, QGraphicsItem* parent)
    : QObject()
    , QGraphicsItem(parent)
    , m_g(graphic)
    , m_edit(editable)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(false);
    setZValue(editable ? 20.0 : 10.0);
}

void Frame2DGraphicItem::setViewScale(qreal s)
{
    if (s <= 0)
        return;
    if (std::fabs(s - m_scale) < 1e-9)
        return;
    prepareGeometryChange();
    m_scale = s;
    update();
}

void Frame2DGraphicItem::setSelectedGraphic(bool on)
{
    if (m_selected == on)
        return;
    m_selected = on;
    if (m_g)
        m_g->selected = on;
    update();
}

void Frame2DGraphicItem::refresh()
{
    prepareGeometryChange();
    update();
}

QColor Frame2DGraphicItem::mainColor() const
{
    if (m_g && m_g->color != 0)
        return QColor::fromRgba(static_cast<QRgb>(m_g->color));
    if (m_selected)
        return QColor(0xff, 0xd2, 0x4d);
    if (m_g && m_g->readOnly)
        return QColor(0x4d, 0xd2, 0xff);
    return QColor(0x2d, 0xff, 0x8c);
}

QRectF Frame2DGraphicItem::shapeRect() const
{
    if (!m_g)
        return QRectF();
    QRectF r;
    auto addPts = [&r](const std::vector<double>& v, int stride) {
        for (size_t i = 0; i + stride - 1 < v.size(); i += stride)
        {
            const QPointF p(v[i], v[i + 1]);
            r = r.isNull() ? QRectF(p, QSizeF(0, 0)) : r.united(QRectF(p, QSizeF(0, 0)));
        }
    };
    addPts(m_g->outline(), 2);
    addPts(m_g->handles(), 2);
    const QString tn = QString::fromStdString(m_g->typeName());
    if (tn == QStringLiteral("Label"))
    {
        const double fs = std::max(6.0, m_g->getNumber("fontSize"));
        const QString text = QString::fromStdString(m_g->getString("text"));
        const double w = std::max(fs, text.size() * fs * 0.62);
        const QPointF o(m_g->getNumber("originX"), m_g->getNumber("originY"));
        const QRectF tr(o, QSizeF(w, fs * 1.35));
        r = r.isNull() ? tr : r.united(tr);
    }
    if (tn == QStringLiteral("Point"))
    {
        const QPointF o(m_g->getNumber("originX"), m_g->getNumber("originY"));
        r = r.isNull() ? QRectF(o, QSizeF(0, 0)) : r.united(QRectF(o, QSizeF(0, 0)));
    }
    return r;
}

QRectF Frame2DGraphicItem::boundingRect() const
{
    const QRectF r = shapeRect();
    const qreal m = (kHandleSizePx + 6.0) / std::max<qreal>(1e-6, m_scale) + 2.0;
    return r.adjusted(-m, -m, m, m);
}

void Frame2DGraphicItem::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    if (!m_g || !m_g->visible)
        return;
    const QString tn = QString::fromStdString(m_g->typeName());
    const QColor col = mainColor();
    const qreal inv = 1.0 / std::max<qreal>(1e-6, m_scale);
    QPen pen(col);
    pen.setWidthF(std::max<qreal>(1.0, m_g->lineWidth) * inv);
    pen.setCosmetic(false);
    p->setPen(pen);
    p->setBrush(Qt::NoBrush);

    const std::vector<double> ol = m_g->outline();
    const QPolygonF poly = polyFromDoubles(ol);

    if (tn == QStringLiteral("Label"))
    {
        const int fs = static_cast<int>(std::lround(std::max(6.0, m_g->getNumber("fontSize"))));
        const QString text = QString::fromStdString(m_g->getString("text"));
        QFont f = p->font();
        f.setPixelSize(fs);
        p->setFont(f);
        const QPointF o(m_g->getNumber("originX"), m_g->getNumber("originY"));
        const QFontMetricsF fm(f);
        const QRectF tr(o, QSizeF(std::max<qreal>(fm.horizontalAdvance(text) + 4.0, fs),
                                  fm.height() + 2.0));
        if (m_g->getNumber("background") != 0.0)
        {
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(0, 0, 0, 160));
            p->drawRect(tr);
        }
        p->setPen(col);
        p->drawText(QPointF(o.x() + 2.0, o.y() + fm.ascent() + 1.0), text);
        if (m_selected && m_edit)
        {
            const qreal hs = kHandleSizePx * inv;
            p->setBrush(Qt::white);
            p->setPen(QPen(col, inv));
            p->drawRect(QRectF(o.x() - hs / 2, o.y() - hs / 2, hs, hs));
        }
        return;
    }

    if (tn == QStringLiteral("Point"))
    {
        const QPointF o(m_g->getNumber("originX"), m_g->getNumber("originY"));
        const qreal r = 4.0 * inv;
        p->drawEllipse(o, r, r);
        p->drawLine(QPointF(o.x() - 7 * inv, o.y()), QPointF(o.x() + 7 * inv, o.y()));
        p->drawLine(QPointF(o.x(), o.y() - 7 * inv), QPointF(o.x(), o.y() + 7 * inv));
    }
    else
    {
        if (m_g->closed() && poly.size() >= 3)
        {
            if (m_g->filled)
                p->setBrush(QColor(col.red(), col.green(), col.blue(), 40));
            p->drawPolygon(poly);
        }
        else if (poly.size() >= 2)
        {
            p->drawPolyline(poly);
        }
    }

    // 卡尺：搜索框/扇环内部的卡齿、边点、拟合结果
    if (tn == QStringLiteral("LineCaliper") || tn == QStringLiteral("CircleCaliper"))
    {
        const auto* cal = dynamic_cast<const Frame2DGraphicLineCaliper*>(m_g);
        const auto* ccal = dynamic_cast<const Frame2DGraphicCircleCaliper*>(m_g);
        const std::vector<double> teeth = cal ? cal->teethSegments()
                                              : (ccal ? ccal->teethSegments() : std::vector<double>());
        QPen tpen(QColor(col.red(), col.green(), col.blue(), 110));
        tpen.setWidthF(inv);
        p->setPen(tpen);
        for (size_t i = 0; i + 3 < teeth.size(); i += 4)
            p->drawLine(QPointF(teeth[i], teeth[i + 1]), QPointF(teeth[i + 2], teeth[i + 3]));

        // 边点
        const std::vector<double> ep = m_g->getDoubles("edgePoints");
        const qreal er = 2.2 * inv;
        p->setPen(QPen(QColor(0xff, 0xe0, 0x66), inv));
        p->setBrush(QColor(0xff, 0xe0, 0x66));
        for (size_t i = 0; i + 2 < ep.size(); i += 3)
            if (ep[i + 2] > 0.5)
                p->drawEllipse(QPointF(ep[i], ep[i + 1]), er, er);
        p->setBrush(Qt::NoBrush);

        // 拟合结果
        if (tn == QStringLiteral("LineCaliper"))
        {
            const std::vector<double> fl = m_g->getDoubles("fitLine");
            if (fl.size() >= 4)
            {
                QPen fpen(QColor(0xff, 0x6b, 0x3d));
                fpen.setWidthF(std::max<qreal>(2.0, m_g->lineWidth + 1.0) * inv);
                p->setPen(fpen);
                p->drawLine(QPointF(fl[0], fl[1]), QPointF(fl[2], fl[3]));
            }
        }
        else
        {
            const std::vector<double> fc = m_g->getDoubles("fitCircle");
            if (fc.size() >= 3)
            {
                QPen fpen(QColor(0xff, 0x6b, 0x3d));
                fpen.setWidthF(std::max<qreal>(2.0, m_g->lineWidth + 1.0) * inv);
                p->setPen(fpen);
                p->drawEllipse(QPointF(fc[0], fc[1]), fc[2], fc[2]);
            }
        }
    }

    // 选中手柄
    if (m_selected && m_edit)
    {
        const std::vector<double> hs = m_g->handles();
        const qreal sq = kHandleSizePx * inv;
        p->setPen(QPen(col, inv));
        p->setBrush(Qt::white);
        for (size_t i = 0; i + 1 < hs.size(); i += 2)
            p->drawRect(QRectF(hs[i] - sq / 2, hs[i + 1] - sq / 2, sq, sq));
    }
}

int Frame2DGraphicItem::handleAt(const QPointF& pos) const
{
    if (!m_g)
        return -1;
    const std::vector<double> hs = m_g->handles();
    const qreal tol = kHitTolPx / std::max<qreal>(1e-6, m_scale);
    int best = -1;
    qreal bestD = tol;
    for (size_t i = 0; i + 1 < hs.size(); i += 2)
    {
        const qreal d = QLineF(pos, QPointF(hs[i], hs[i + 1])).length();
        if (d <= bestD)
        {
            bestD = d;
            best = static_cast<int>(i / 2);
        }
    }
    return best;
}

bool Frame2DGraphicItem::bodyContains(const QPointF& pos) const
{
    if (!m_g)
        return false;
    const QString tn = QString::fromStdString(m_g->typeName());
    const qreal tol = kHitTolPx / std::max<qreal>(1e-6, m_scale);
    if (tn == QStringLiteral("Label"))
    {
        const double fs = std::max(6.0, m_g->getNumber("fontSize"));
        const QString text = QString::fromStdString(m_g->getString("text"));
        const double w = std::max(fs, text.size() * fs * 0.62);
        const QRectF tr(QPointF(m_g->getNumber("originX"), m_g->getNumber("originY")), QSizeF(w, fs * 1.35));
        return tr.adjusted(-tol, -tol, tol, tol).contains(pos);
    }
    const QPolygonF poly = polyFromDoubles(m_g->outline());
    if (poly.isEmpty())
    {
        if (tn == QStringLiteral("Point"))
            return QLineF(pos, QPointF(m_g->getNumber("originX"), m_g->getNumber("originY"))).length() <= tol * 1.5;
        return false;
    }
    if (m_g->closed() && poly.size() >= 3 && poly.containsPoint(pos, Qt::OddEvenFill))
        return true;
    return distToPoly(poly, pos, m_g->closed()) <= tol;
}

QPointF Frame2DGraphicItem::clampToImage(const QPointF& p) const
{
    if (m_imageRect.isNull())
        return p;
    return QPointF(std::clamp(p.x(), m_imageRect.left(), m_imageRect.right()),
                   std::clamp(p.y(), m_imageRect.top(), m_imageRect.bottom()));
}

void Frame2DGraphicItem::mousePressEvent(QGraphicsSceneMouseEvent* e)
{
    if (!m_edit || !m_g || e->button() != Qt::LeftButton)
    {
        e->ignore();
        return;
    }
    const int h = handleAt(e->pos());
    if (h >= 0)
    {
        m_dragHandle = h;
        e->accept();
        emit pressed();
        return;
    }
    if (bodyContains(e->pos()))
    {
        m_dragBody = true;
        m_lastPos = e->pos();
        e->accept();
        emit pressed();
        return;
    }
    e->ignore();
}

void Frame2DGraphicItem::mouseMoveEvent(QGraphicsSceneMouseEvent* e)
{
    if (!m_g)
        return;
    if (m_dragHandle >= 0)
    {
        const QPointF p = clampToImage(e->pos());
        m_g->moveHandle(m_dragHandle, p.x(), p.y());
        refresh();
        emit edited();
        e->accept();
        return;
    }
    if (m_dragBody)
    {
        const QPointF d = e->pos() - m_lastPos;
        m_lastPos = e->pos();
        m_g->translate(d.x(), d.y());
        refresh();
        emit edited();
        e->accept();
        return;
    }
    e->ignore();
}

void Frame2DGraphicItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* e)
{
    const bool wasDragging = (m_dragHandle >= 0 || m_dragBody);
    m_dragHandle = -1;
    m_dragBody = false;
    if (wasDragging)
    {
        emit edited();
        e->accept();
        return;
    }
    e->ignore();
}
