#include "ShapeViewWidget.h"
#include "Frame2DGraphicItem.h"

#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {
// 拖拽新建时的最小尺寸（图像像素）
constexpr qreal kMinCreate = 4.0;
}

ShapeViewWidget::ShapeViewWidget(QWidget* parent)
    : RoiImageViewWidget(parent)
{
    setRoiEditEnabled(false);
}

ShapeViewWidget::~ShapeViewWidget()
{
    clearGraphics();
}

Frame2DGraphicItem* ShapeViewWidget::addItem(Frame2DGraphicBase* g, bool editable)
{
    if (!g || !scene())
        return nullptr;
    auto* it = new Frame2DGraphicItem(g, editable);
    it->setImageRect(imageRect());
    scene()->addItem(it);
    connect(it, &Frame2DGraphicItem::edited, this, [this, it]() {
        if (!it->editable())
            return;
        emit graphicEdited(indexOfEditable(it->graphic()));
    });
    connect(it, &Frame2DGraphicItem::pressed, this, [this, it]() {
        const int eidx = indexOfEditable(it->graphic());
        if (eidx >= 0 && eidx != m_selected)
            select(eidx);
    });
    m_items.push_back(it);
    return it;
}

int ShapeViewWidget::indexOfEditable(Frame2DGraphicBase* g) const
{
    for (size_t i = 0; i < m_editable.size(); ++i)
        if (m_editable[i] == g)
            return static_cast<int>(i);
    return -1;
}

void ShapeViewWidget::setGraphics(const std::vector<Frame2DGraphicBase*>& editable,
                                  const std::vector<Frame2DGraphicBase*>& results)
{
    clearGraphics();
    m_editable = editable;
    m_results = results;
    for (auto* g : m_editable)
        addItem(g, true);
    for (auto* g : m_results)
        addItem(g, false);
    if (m_selected >= static_cast<int>(m_editable.size()))
        m_selected = -1;
    if (m_selected >= 0)
        select(m_selected);
    else
        updateItemScales();
    viewport()->update();
}

void ShapeViewWidget::clearGraphics()
{
    clearCreateDrag();
    for (auto* it : m_items)
    {
        if (it->scene())
            scene()->removeItem(it);
        delete it;
    }
    m_items.clear();
    m_editable.clear();
    m_results.clear();
    m_selected = -1;
}

void ShapeViewWidget::refreshGraphics()
{
    for (auto* it : m_items)
        it->refresh();
    updateItemScales();
    viewport()->update();
}

void ShapeViewWidget::updateItemScales()
{
    const qreal s = transform().m11();
    const QRectF ir = imageRect();
    for (auto* it : m_items)
    {
        it->setImageRect(ir);
        it->setViewScale(s > 0 ? s : 1.0);
    }
}

void ShapeViewWidget::setGraphicEditEnabled(bool on)
{
    m_graphicEdit = on;
    if (!on)
    {
        clearCreateDrag();
        select(-1);
    }
}

int ShapeViewWidget::selectedIndex() const
{
    return m_selected;
}

void ShapeViewWidget::select(int index)
{
    if (index >= static_cast<int>(m_editable.size()))
        index = -1;
    m_selected = index;
    for (auto* it : m_items)
    {
        if (it->editable())
            it->setSelectedGraphic(it->graphic() == selectedGraphic());
    }
    viewport()->update();
    emit graphicSelected(m_selected);
}

Frame2DGraphicBase* ShapeViewWidget::selectedGraphic() const
{
    if (m_selected < 0 || m_selected >= static_cast<int>(m_editable.size()))
        return nullptr;
    return m_editable[m_selected];
}

void ShapeViewWidget::setCreateType(const std::string& typeName)
{
    if (m_createType != typeName)
    {
        m_createType = typeName;
        clearCreateDrag();
    }
}

void ShapeViewWidget::setCreateMode(int mode)
{
    m_createMode = mode;
    clearCreateDrag();
}

void ShapeViewWidget::clearCreateDrag()
{
    m_creating = false;
    m_centerMode = false;
    m_createPreview = QRectF();
    m_createPts.clear();
    viewport()->update();
}

QPointF ShapeViewWidget::clampToImage(const QPointF& p) const
{
    const QRectF r = imageRect();
    if (r.isNull())
        return p;
    return QPointF(std::clamp(p.x(), r.left(), r.right()), std::clamp(p.y(), r.top(), r.bottom()));
}

Frame2DGraphicBase* ShapeViewWidget::makeGraphicFromDrag(const std::string& typeName,
                                                         const QPointF& a, const QPointF& b)
{
    auto g = Frame2DGraphicFactory::create(typeName);
    if (!g)
        return nullptr;
    const bool center = m_centerMode;
    const QRectF r = center ? QRectF(a.x() - std::fabs(b.x() - a.x()), a.y() - std::fabs(b.y() - a.y()),
                                    2.0 * std::fabs(b.x() - a.x()), 2.0 * std::fabs(b.y() - a.y()))
                            : QRectF(a, b).normalized();
    const double w = std::max<qreal>(r.width(), kMinCreate);
    const double h = std::max<qreal>(r.height(), kMinCreate);
    const double cx = r.center().x(), cy = r.center().y();

    if (typeName == "Rect" || typeName == "RotatedRect")
    {
        g->setNumber("originX", r.left());
        g->setNumber("originY", r.top());
        g->setNumber("sizeX", w);
        g->setNumber("sizeY", h);
        g->setNumber("rotation", 0.0);
        g->setNumber("skew", 0.0);
    }
    else if (typeName == "Circle")
    {
        if (center)
        {
            g->setNumber("originX", a.x());
            g->setNumber("originY", a.y());
            g->setNumber("radius", std::max<qreal>(kMinCreate * 0.5, std::hypot(b.x() - a.x(), b.y() - a.y())));
        }
        else
        {
            const double rad = std::max<qreal>(kMinCreate * 0.5, std::hypot(b.x() - a.x(), b.y() - a.y()) * 0.5);
            g->setNumber("originX", cx);
            g->setNumber("originY", cy);
            g->setNumber("radius", rad);
        }
    }
    else if (typeName == "Ellipse")
    {
        g->setNumber("originX", cx);
        g->setNumber("originY", cy);
        g->setNumber("sizeX", w);
        g->setNumber("sizeY", h);
        g->setNumber("rotation", 0.0);
    }
    else if (typeName == "Line")
    {
        g->setNumber("x1", a.x());
        g->setNumber("y1", a.y());
        g->setNumber("x2", b.x());
        g->setNumber("y2", b.y());
    }
    else if (typeName == "Polyline")
    {
        g->setDoubles("points", { a.x(), a.y(), b.x(), a.y(), b.x(), b.y(), a.x(), b.y() });
        g->setBool("closed", true);
    }
    else if (typeName == "Point")
    {
        g->setNumber("originX", a.x());
        g->setNumber("originY", a.y());
    }
    else if (typeName == "Arc")
    {
        g->setNumber("originX", cx);
        g->setNumber("originY", cy);
        g->setNumber("sizeX", w);
        g->setNumber("sizeY", h);
        g->setNumber("startAngle", 0.0);
        g->setNumber("sweepAngle", 180.0);
    }
    else if (typeName == "Label")
    {
        g->setNumber("originX", a.x());
        g->setNumber("originY", a.y());
    }
    else if (typeName == "LineCaliper")
    {
        g->setNumber("originX", cx);
        g->setNumber("originY", cy);
        g->setNumber("sizeX", w);
        g->setNumber("sizeY", std::max<qreal>(8.0, h));
        g->setNumber("rotation", 0.0);
    }
    else if (typeName == "CircleCaliper")
    {
        const double ro = std::max<qreal>(w, h) * 0.5;
        g->setNumber("originX", cx);
        g->setNumber("originY", cy);
        g->setNumber("outerRadius", ro);
        g->setNumber("innerRadius", ro * 0.72);
        g->setNumber("startAngle", 0.0);
        g->setNumber("sweepAngle", 360.0);
    }
    return g.release();
}

Frame2DGraphicBase* ShapeViewWidget::makeGraphicFrom3Points(const std::string& typeName,
                                                            const QPointF& p0, const QPointF& p1,
                                                            const QPointF& p2)
{
    auto g = Frame2DGraphicFactory::create(typeName);
    if (!g)
        return nullptr;

    // 3 点法通用语义：p0=原点，p1 定长边（方向+长度），p2 定宽度（到长边的垂直距离，带符号）
    const QPointF u = p1 - p0;
    const double len = std::hypot(u.x(), u.y());
    const double rotDeg = std::atan2(u.y(), u.x()) * 180.0 / 3.14159265358979323846;
    double height = 0.0;
    QPointF origin = p0;
    if (len > 1e-6)
    {
        const QPointF perp(-u.y() / len, u.x() / len);
        const double hSigned = (p2 - p0).x() * perp.x() + (p2 - p0).y() * perp.y();
        if (hSigned < 0)
        {
            origin = p0 + perp * hSigned;
            height = -hSigned;
        }
        else
        {
            height = hSigned;
        }
    }
    const double width = std::max(len, 1.0);
    height = std::max(height, 1.0);
    const double rad = rotDeg * 3.14159265358979323846 / 180.0;
    const QPointF ex(std::cos(rad), std::sin(rad));    // 长边单位方向
    const QPointF ey(-std::sin(rad), std::cos(rad));   // 宽度单位方向
    const QPointF center = origin + ex * (width * 0.5) + ey * (height * 0.5);

    if (typeName == "Rect" || typeName == "RotatedRect")
    {
        g->setNumber("originX", origin.x());
        g->setNumber("originY", origin.y());
        g->setNumber("sizeX", width);
        g->setNumber("sizeY", height);
        g->setNumber("rotation", rotDeg);
        g->setNumber("skew", 0.0);
    }
    else if (typeName == "Ellipse" || typeName == "Arc")
    {
        g->setNumber("originX", center.x());
        g->setNumber("originY", center.y());
        g->setNumber("sizeX", width);
        g->setNumber("sizeY", height * 2.0);
        if (typeName == "Ellipse")
            g->setNumber("rotation", rotDeg);
        else
        {
            g->setNumber("startAngle", rotDeg);
            g->setNumber("sweepAngle", 180.0);
        }
    }
    else if (typeName == "Circle")
    {
        const double r = std::max(1.0, std::hypot(p1.x() - p0.x(), p1.y() - p0.y()));
        g->setNumber("originX", p0.x());
        g->setNumber("originY", p0.y());
        g->setNumber("radius", r);
    }
    else if (typeName == "Line")
    {
        g->setNumber("x1", p0.x());
        g->setNumber("y1", p0.y());
        g->setNumber("x2", p1.x());
        g->setNumber("y2", p1.y());
    }
    else if (typeName == "Polyline")
    {
        g->setDoubles("points", { p0.x(), p0.y(), p1.x(), p1.y(), p2.x(), p2.y() });
        g->setBool("closed", false);
    }
    else if (typeName == "Point" || typeName == "Label")
    {
        g->setNumber("originX", p0.x());
        g->setNumber("originY", p0.y());
    }
    else if (typeName == "LineCaliper")
    {
        const double depth = std::max<qreal>(8.0, 2.0 * std::fabs((p2 - p0).x() * ey.x() + (p2 - p0).y() * ey.y()));
        g->setNumber("originX", (p0.x() + p1.x()) * 0.5);
        g->setNumber("originY", (p0.y() + p1.y()) * 0.5);
        g->setNumber("sizeX", width);
        g->setNumber("sizeY", depth);
        g->setNumber("rotation", rotDeg);
    }
    else if (typeName == "CircleCaliper")
    {
        // 圆心 = 三点外接圆心近似（取 p0 为圆心，p1 定外半径，p2 定内半径比例）
        const double ro = std::max<qreal>(4.0, std::hypot(p1.x() - p0.x(), p1.y() - p0.y()));
        const double ri = std::clamp(static_cast<double>(std::hypot(p2.x() - p0.x(), p2.y() - p0.y())), 0.0, ro - 1.0);
        g->setNumber("originX", p0.x());
        g->setNumber("originY", p0.y());
        g->setNumber("outerRadius", ro);
        g->setNumber("innerRadius", ri);
        g->setNumber("startAngle", 0.0);
        g->setNumber("sweepAngle", 360.0);
    }
    return g.release();
}

void ShapeViewWidget::drawForeground(QPainter* p, const QRectF& rect)
{
    RoiImageViewWidget::drawForeground(p, rect);
    const qreal inv = 1.0 / std::max<qreal>(1e-6, transform().m11());

    // 3 点法：已点击的点 + 连线预览
    if (!m_createPts.empty())
    {
        p->save();
        p->setPen(QPen(QColor(0xff, 0xd2, 0x4d), 1.2 * inv));
        p->setBrush(QColor(0xff, 0xd2, 0x4d));
        const qreal r = 4.0 * inv;
        for (size_t i = 0; i < m_createPts.size(); ++i)
        {
            p->drawEllipse(m_createPts[i], r, r);
            if (i > 0)
                p->drawLine(m_createPts[i - 1], m_createPts[i]);
        }
        p->restore();
    }
    // 拖拽新建预览框
    if (m_creating && !m_createPreview.isNull() && m_createMode != 2)
    {
        p->save();
        p->setPen(QPen(QColor(0x4d, 0xd2, 0xff), 1.0 * inv, Qt::DashLine));
        p->setBrush(QColor(0x4d, 0xd2, 0xff, 28));
        p->drawRect(m_createPreview);
        p->restore();
    }
}

void ShapeViewWidget::mousePressEvent(QMouseEvent* e)
{
    if (m_graphicEdit && !m_createType.empty() && e->button() == Qt::LeftButton && hasImage())
    {
        QGraphicsItem* hit = itemAt(e->pos());
        if (m_createMode == 2)
        {
            // 3 点法：空白处左键依次点 3 个点（点到已有图形上则让给图形交互）
            if (!hit)
            {
                const QPointF p = clampToImage(mapToImage(mapToScene(e->pos())));
                m_createPts.push_back(p);
                if (m_createPts.size() >= 3)
                {
                    const QPointF p0 = m_createPts[0], p1 = m_createPts[1], p2 = m_createPts[2];
                    m_createPts.clear();
                    viewport()->update();
                    if (Frame2DGraphicBase* g = makeGraphicFrom3Points(m_createType, p0, p1, p2))
                        emit graphicCreated(g);
                }
                else
                {
                    viewport()->update();
                }
                e->accept();
                return;
            }
            m_createPts.clear();
            viewport()->update();
        }
        else if (!hit)
        {
            m_creating = true;
            m_centerMode = (m_createMode == 1);
            m_createStart = clampToImage(mapToImage(mapToScene(e->pos())));
            m_createPreview = QRectF(m_createStart, m_createStart);
            e->accept();
            return;
        }
    }
    RoiImageViewWidget::mousePressEvent(e);
}

void ShapeViewWidget::mouseMoveEvent(QMouseEvent* e)
{
    if (m_creating && (e->buttons() & Qt::LeftButton))
    {
        const QPointF cur = clampToImage(mapToImage(mapToScene(e->pos())));
        m_createPreview = m_centerMode
            ? QRectF(m_createStart.x() - std::fabs(cur.x() - m_createStart.x()),
                     m_createStart.y() - std::fabs(cur.y() - m_createStart.y()),
                     2.0 * std::fabs(cur.x() - m_createStart.x()),
                     2.0 * std::fabs(cur.y() - m_createStart.y()))
            : QRectF(m_createStart, cur).normalized();
        viewport()->update();
        e->accept();
        return;
    }
    RoiImageViewWidget::mouseMoveEvent(e);
}

void ShapeViewWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (m_creating && e->button() == Qt::LeftButton)
    {
        const QPointF cur = clampToImage(mapToImage(mapToScene(e->pos())));
        const QRectF r = QRectF(m_createStart, cur).normalized();
        const bool bigEnough = r.width() >= kMinCreate || r.height() >= kMinCreate;
        m_creating = false;
        m_centerMode = false;
        m_createPreview = QRectF();
        viewport()->update();
        if (bigEnough)
        {
            if (Frame2DGraphicBase* g = makeGraphicFromDrag(m_createType, m_createStart, cur))
                emit graphicCreated(g);
        }
        e->accept();
        return;
    }
    RoiImageViewWidget::mouseReleaseEvent(e);
}

void ShapeViewWidget::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape && (!m_createPts.empty() || m_creating))
    {
        clearCreateDrag();
        e->accept();
        return;
    }
    RoiImageViewWidget::keyPressEvent(e);
}

void ShapeViewWidget::wheelEvent(QWheelEvent* e)
{
    RoiImageViewWidget::wheelEvent(e);
    updateItemScales();
}

void ShapeViewWidget::resizeEvent(QResizeEvent* e)
{
    RoiImageViewWidget::resizeEvent(e);
    updateItemScales();
}
