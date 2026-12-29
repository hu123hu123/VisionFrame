#include "PointCloudDisplayDialog.h"
#include "ui_PointCloudDisplayDialog.h"
#include "PointCloudCanvas.h"

#include <algorithm>
#include <cmath>

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QSignalBlocker>

namespace
{
void jetColor(double t, float& r, float& g, float& b)
{
    t = std::clamp(t, 0.0, 1.0);
    double rr = 0, gg = 0, bb = 0;
    if (t < 0.25) { bb = 1.0; gg = t / 0.25; }
    else if (t < 0.5) { bb = 1.0 - (t - 0.25) / 0.25; gg = 1.0; }
    else if (t < 0.75) { gg = 1.0; rr = (t - 0.5) / 0.25; }
    else { gg = 1.0 - (t - 0.75) / 0.25; rr = 1.0; }
    r = static_cast<float>(rr);
    g = static_cast<float>(gg);
    b = static_cast<float>(bb);
}
} // namespace

// =============================================================================
// ColorRampBar
// =============================================================================
ColorRampBar::ColorRampBar(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(34);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip(QString::fromUtf8("拖动两端手柄调整高度色带映射范围"));
}

void ColorRampBar::setRange(double low, double high)
{
    low = std::clamp(low, 0.0, 1.0);
    high = std::clamp(high, 0.0, 1.0);
    if (low > high)
        std::swap(low, high);
    if (high - low < 0.02)
    {
        low = std::clamp(low, 0.0, 0.98);
        high = low + 0.02;
    }
    m_low = low;
    m_high = high;
    update();
}

QRectF ColorRampBar::barRect() const
{
    const double margin = 10.0;
    const double w = std::max(1.0, width() - margin * 2.0);
    return QRectF(margin, 15.0, w, 14.0);
}

double ColorRampBar::xToValue(double x) const
{
    const QRectF r = barRect();
    if (r.width() <= 1e-6)
        return 0.0;
    return std::clamp((x - r.left()) / r.width(), 0.0, 1.0);
}

double ColorRampBar::valueToX(double v) const
{
    const QRectF r = barRect();
    return r.left() + std::clamp(v, 0.0, 1.0) * r.width();
}

int ColorRampBar::hitHandle(const QPoint& pos) const
{
    const double xl = valueToX(m_low);
    const double xh = valueToX(m_high);
    const double dl = std::fabs(pos.x() - xl);
    const double dh = std::fabs(pos.x() - xh);
    const double tol = 10.0;
    if (dl <= tol || dh <= tol)
        return dl <= dh ? 0 : 1;
    // 点在条内时取较近的手柄，便于连续拖动
    const QRectF r = barRect();
    if (pos.y() >= 0 && pos.y() <= height() && pos.x() >= r.left() - tol && pos.x() <= r.right() + tol)
        return dl <= dh ? 0 : 1;
    return -1;
}

void ColorRampBar::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = barRect();

    // 完整 Jet 色带
    QLinearGradient grad(r.topLeft(), r.topRight());
    for (int i = 0; i <= 24; ++i)
    {
        float rr = 0, gg = 0, bb = 0;
        jetColor(i / 24.0, rr, gg, bb);
        grad.setColorAt(i / 24.0, QColor::fromRgbF(rr, gg, bb));
    }
    p.fillRect(r, grad);

    // 选中区间之外压暗，表示不参与映射
    const double xl = valueToX(m_low);
    const double xh = valueToX(m_high);
    p.fillRect(QRectF(r.left(), r.top(), std::max(0.0, xl - r.left()), r.height()), QColor(0, 0, 0, 155));
    p.fillRect(QRectF(xh, r.top(), std::max(0.0, r.right() - xh), r.height()), QColor(0, 0, 0, 155));

    // 外框与选区边框
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(60, 60, 60), 1.0));
    p.drawRect(r.adjusted(-0.5, -0.5, 0.5, 0.5));
    p.setPen(QPen(QColor(255, 255, 255, 230), 1.6));
    p.drawRect(QRectF(xl, r.top() - 1, std::max(0.0, xh - xl), r.height() + 2));

    // 手柄（倒三角指向色带）
    auto drawHandle = [&p](double x, double y, bool active) {
        QPolygonF tri;
        const double w = active ? 7.5 : 6.5;
        tri << QPointF(x, y) << QPointF(x - w, y - 11.0) << QPointF(x + w, y - 11.0);
        p.setBrush(active ? QColor(255, 226, 120) : QColor(250, 250, 250));
        p.setPen(QPen(QColor(40, 40, 40), 1.2));
        p.drawPolygon(tri);
        p.setPen(QPen(QColor(255, 255, 255, 220), 1.4));
        p.drawLine(QPointF(x, y - 2.0), QPointF(x, y + 15.0));
    };
    drawHandle(xl, r.top() + 1.0, m_drag == 0);
    drawHandle(xh, r.top() + 1.0, m_drag == 1);
}

void ColorRampBar::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
    {
        QWidget::mousePressEvent(e);
        return;
    }
    m_drag = hitHandle(e->pos());
    if (m_drag >= 0)
    {
        setCursor(Qt::SizeHorCursor);
        update();
        e->accept();
        return;
    }
    e->ignore();
}

void ColorRampBar::mouseMoveEvent(QMouseEvent* e)
{
    if (m_drag < 0)
    {
        e->ignore();
        return;
    }
    const double v = xToValue(e->localPos().x());
    double nl = m_low, nh = m_high;
    if (m_drag == 0)
        nl = std::clamp(v, 0.0, m_high - 0.02);
    else
        nh = std::clamp(v, m_low + 0.02, 1.0);
    if (nh - nl < 0.02)
        return;
    m_low = nl;
    m_high = nh;
    emit rangeChanged(m_low, m_high);
    update();
    e->accept();
}

void ColorRampBar::mouseReleaseEvent(QMouseEvent* e)
{
    if (m_drag >= 0)
    {
        m_drag = -1;
        unsetCursor();
        update();
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

// =============================================================================
// PointCloudDisplayDialog
// =============================================================================
PointCloudDisplayDialog::PointCloudDisplayDialog(QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::PointCloudDisplayDialog)
{
    ui->setupUi(this);
    setWindowTitle(QString::fromUtf8("点云显示设置"));

    ui->m_displayModeCombo->addItem(QString::fromUtf8("自动（远看面片，放大显示点）"), PointCloudCanvas::AutoLOD);
    ui->m_displayModeCombo->addItem(QString::fromUtf8("仅面片"), PointCloudCanvas::FacesOnly);
    ui->m_displayModeCombo->addItem(QString::fromUtf8("仅点"), PointCloudCanvas::PointsOnly);

    ui->m_colorModeCombo->addItem(QString::fromUtf8("高度色带"), PointCloudCanvas::HeightColor);
    ui->m_colorModeCombo->addItem(QString::fromUtf8("单色"), PointCloudCanvas::SingleColor);
    ui->m_colorModeCombo->addItem(QString::fromUtf8("原始颜色"), PointCloudCanvas::SourceColor);

    connect(ui->m_colorModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (ui->m_colorModeCombo->currentIndex() >= 0)
                    applyColorMode(ui->m_colorModeCombo->currentData().toInt());
            });
    connect(ui->m_pointSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &PointCloudDisplayDialog::applyPointSize);
    connect(ui->m_displayModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (ui->m_displayModeCombo->currentIndex() >= 0)
                    applyDisplayMode(ui->m_displayModeCombo->currentData().toInt());
            });
    connect(ui->m_lodSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &PointCloudDisplayDialog::applyLod);
    connect(ui->m_rampBar, &ColorRampBar::rangeChanged,
            this, &PointCloudDisplayDialog::applyRange);
    connect(ui->m_resetRangeBtn, &QPushButton::clicked, this, [this]() {
        ui->m_rampBar->setRange(0.0, 1.0);
        applyRange(0.0, 1.0);
    });
    connect(ui->m_resetViewBtn, &QPushButton::clicked, this, [this]() {
        if (m_canvas)
            m_canvas->resetView();
    });
    connect(ui->m_closeBtn, &QPushButton::clicked, this, &QDialog::close);
    updateRangeLabels();
}

PointCloudDisplayDialog::~PointCloudDisplayDialog()
{
    delete ui;
}

void PointCloudDisplayDialog::attach(PointCloudCanvas* canvas)
{
    m_canvas = canvas;
    refreshFromCanvas();
}

void PointCloudDisplayDialog::refreshFromCanvas()
{
    if (!m_canvas || !ui)
        return;
    m_syncing = true;
    {
        const QSignalBlocker b1(ui->m_colorModeCombo);
        const QSignalBlocker b2(ui->m_pointSizeSpin);
        const QSignalBlocker b3(ui->m_displayModeCombo);
        const QSignalBlocker b4(ui->m_lodSpin);

        const int ci = ui->m_colorModeCombo->findData(m_canvas->colorMode());
        if (ci >= 0)
            ui->m_colorModeCombo->setCurrentIndex(ci);
        ui->m_pointSizeSpin->setValue(m_canvas->pointSize());
        const int di = ui->m_displayModeCombo->findData(m_canvas->displayMode());
        if (di >= 0)
            ui->m_displayModeCombo->setCurrentIndex(di);
        ui->m_lodSpin->setValue(static_cast<double>(m_canvas->lodThreshold()));
        ui->m_rampBar->setRange(m_canvas->colorLow(), m_canvas->colorHigh());
    }
    m_syncing = false;
    updateRangeLabels();
}

void PointCloudDisplayDialog::updateRangeLabels()
{
    if (!ui)
        return;
    if (!m_canvas)
    {
        ui->m_rangeLabel->setText(QString::fromUtf8("Z 范围：--"));
        return;
    }
    double zmin = 0.0, zmax = 0.0;
    m_canvas->zRange(zmin, zmax);
    const double low = ui->m_rampBar->low();
    const double high = ui->m_rampBar->high();
    if (zmax - zmin < 1e-12)
    {
        ui->m_rangeLabel->setText(QString::fromUtf8("Z 范围：无点云数据"));
        return;
    }
    const double lowZ = zmin + low * (zmax - zmin);
    const double highZ = zmin + high * (zmax - zmin);
    ui->m_rangeLabel->setText(QString::fromUtf8("Z 范围：%1 m ～ %2 m（占比 %3% ～ %4%）")
                                  .arg(lowZ, 0, 'f', 4)
                                  .arg(highZ, 0, 'f', 4)
                                  .arg(low * 100.0, 0, 'f', 0)
                                  .arg(high * 100.0, 0, 'f', 0));
}

void PointCloudDisplayDialog::applyColorMode(int mode)
{
    if (m_syncing || !m_canvas)
        return;
    m_canvas->setColorMode(mode);
    PointCloudCanvas::displayPrefs().colorMode = mode;
}

void PointCloudDisplayDialog::applyPointSize(int v)
{
    if (m_syncing || !m_canvas)
        return;
    m_canvas->setPointSize(v);
    PointCloudCanvas::displayPrefs().pointSize = m_canvas->pointSize();
}

void PointCloudDisplayDialog::applyDisplayMode(int mode)
{
    if (m_syncing || !m_canvas)
        return;
    m_canvas->setDisplayMode(mode);
    PointCloudCanvas::displayPrefs().displayMode = m_canvas->displayMode();
}

void PointCloudDisplayDialog::applyLod(double v)
{
    if (m_syncing || !m_canvas)
        return;
    m_canvas->setLodThreshold(static_cast<float>(v));
    PointCloudCanvas::displayPrefs().lodThreshold = m_canvas->lodThreshold();
}

void PointCloudDisplayDialog::applyRange(double low, double high)
{
    if (m_syncing || !m_canvas)
        return;
    m_canvas->setColorRange(low, high);
    const double cl = m_canvas->colorLow();
    const double ch = m_canvas->colorHigh();
    PointCloudCanvas::displayPrefs().colorLow = cl;
    PointCloudCanvas::displayPrefs().colorHigh = ch;
    if (std::fabs(cl - ui->m_rampBar->low()) > 1e-6 || std::fabs(ch - ui->m_rampBar->high()) > 1e-6)
        ui->m_rampBar->setRange(cl, ch);
    updateRangeLabels();
}
