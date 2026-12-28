#include "PointCloudView.h"
#include "ui_PointCloudView.h"
#include "PointCloudCanvas.h"

#include <algorithm>

#include <QComboBox>
#include <QPushButton>
#include <QSpinBox>

PointCloudView::PointCloudView(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::PointCloudView)
{
    ui->setupUi(this);

    ui->m_colorCombo->addItem(QString::fromUtf8("高度色带"), PointCloudCanvas::HeightColor);
    ui->m_colorCombo->addItem(QString::fromUtf8("单色"), PointCloudCanvas::SingleColor);
    ui->m_colorCombo->addItem(QString::fromUtf8("原始颜色"), PointCloudCanvas::SourceColor);
    ui->m_colorCombo->setCurrentIndex(0);
    connect(ui->m_colorCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        ui->m_canvas->setColorMode(ui->m_colorCombo->currentData().toInt());
    });

    connect(ui->m_pointSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        ui->m_canvas->setPointSize(v);
    });
    connect(ui->m_resetBtn, &QPushButton::clicked, this, [this]() { ui->m_canvas->resetView(); });

    updateStats();
}

PointCloudView::~PointCloudView()
{
    delete ui;
}

void PointCloudView::setCloud(FPointCloudPtr cloud)
{
    ui->m_canvas->setCloud(std::move(cloud));
    updateStats();
}

void PointCloudView::clear()
{
    ui->m_canvas->setCloud(FPointCloudPtr());
    updateStats();
}

FPointCloudPtr PointCloudView::cloud() const
{
    return ui->m_canvas->cloud();
}

void PointCloudView::setGraphics(const CloudGraphics& g)
{
    ui->m_canvas->setGraphics(g);
}

void PointCloudView::setShapes3D(const std::vector<Frame3DGraphicBase*>& editable,
                                 const std::vector<Frame3DGraphicBase*>& results)
{
    ui->m_canvas->setShapes3D(editable, results);
}

void PointCloudView::setEdit3DEnabled(bool on)
{
    ui->m_canvas->setEdit3DEnabled(on);
}

PointCloudCanvas* PointCloudView::canvas() const
{
    return ui->m_canvas;
}

void PointCloudView::setColorMode(int mode)
{
    const int idx = ui->m_colorCombo->findData(mode);
    if (idx >= 0 && idx != ui->m_colorCombo->currentIndex())
        ui->m_colorCombo->setCurrentIndex(idx);
}

int PointCloudView::colorMode() const
{
    return ui->m_colorCombo->currentData().toInt();
}

void PointCloudView::updateStats()
{
    const FPointCloudPtr c = ui->m_canvas->cloud();
    if (!c || c->empty())
    {
        ui->m_stats->setText(QString::fromUtf8("无点云"));
        return;
    }

    double xmin = 1e300, xmax = -1e300, ymin = 1e300, ymax = -1e300, zmin = 1e300, zmax = -1e300;
    const size_t n = c->size();
    for (size_t i = 0; i < n; ++i)
    {
        const double x = c->x(i), y = c->y(i), z = c->z(i);
        xmin = std::min(xmin, x); xmax = std::max(xmax, x);
        ymin = std::min(ymin, y); ymax = std::max(ymax, y);
        zmin = std::min(zmin, z); zmax = std::max(zmax, z);
    }
    ui->m_stats->setText(QString::fromUtf8("%1 点　X %2..%3　Y %4..%5　Z %6..%7")
                             .arg(qulonglong(n))
                             .arg(xmin, 0, 'f', 3).arg(xmax, 0, 'f', 3)
                             .arg(ymin, 0, 'f', 3).arg(ymax, 0, 'f', 3)
                             .arg(zmin, 0, 'f', 3).arg(zmax, 0, 'f', 3));
}
