#include "PointCloudView.h"
#include "ui_PointCloudView.h"
#include "VtkCloudView.h"
#include "PointCloudDisplayDialog.h"

#include <algorithm>

#include <QMenu>
#include <QScreen>

PointCloudView::PointCloudView(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::PointCloudView)
{
    ui->setupUi(this);

    connect(ui->m_canvas, &VtkCloudView::contextMenuRequested,
            this, &PointCloudView::showContextMenu);

    updateStats();
}

PointCloudView::~PointCloudView()
{
    if (m_settingsDlg)
        delete m_settingsDlg;
    delete ui;
}

void PointCloudView::showContextMenu(const QPoint& globalPos)
{
    VtkCloudView* canvas = ui->m_canvas;

    QMenu menu(this);
    connect(menu.addAction(QString::fromUtf8("点云显示设置…")), &QAction::triggered,
            this, [this, globalPos]() { openDisplaySettings(globalPos); });
    connect(menu.addAction(QString::fromUtf8("重置视角")), &QAction::triggered,
            canvas, &VtkCloudView::resetView);
    menu.addSeparator();

    // setViewAxis 的 axis 语义：0/1/2 = 相机在 +X/+Y/+Z 一侧朝点云中心看（见 VtkCloudView::setViewAxis）
    QMenu* viewMenu = menu.addMenu(QString::fromUtf8("标准视图"));
    connect(viewMenu->addAction(QString::fromUtf8("从 +X 看")), &QAction::triggered,
            canvas, [canvas]() { canvas->setViewAxis(0); });
    connect(viewMenu->addAction(QString::fromUtf8("从 +Y 看")), &QAction::triggered,
            canvas, [canvas]() { canvas->setViewAxis(1); });
    connect(viewMenu->addAction(QString::fromUtf8("从 +Z 看（俯视）")), &QAction::triggered,
            canvas, [canvas]() { canvas->setViewAxis(2); });

    menu.exec(globalPos);
}

void PointCloudView::openDisplaySettings(const QPoint& globalPos)
{
    if (!m_settingsDlg)
        m_settingsDlg = new PointCloudDisplayDialog(this);
    m_settingsDlg->attach(ui->m_canvas);
    m_settingsDlg->adjustSize();
    // 在鼠标位置附近弹出（保持在屏幕内）
    QPoint pos = globalPos + QPoint(8, 8);
    const QRect scr = screen() ? screen()->availableGeometry() : QRect();
    if (scr.isValid())
    {
        pos.setX(std::clamp(pos.x(), scr.left(), std::max(scr.left(), scr.right() - m_settingsDlg->width())));
        pos.setY(std::clamp(pos.y(), scr.top(), std::max(scr.top(), scr.bottom() - m_settingsDlg->height())));
    }
    m_settingsDlg->move(pos);
    m_settingsDlg->show();
    m_settingsDlg->raise();
    m_settingsDlg->activateWindow();
}

void PointCloudView::setCloud(FPointCloudPtr cloud)
{
    ui->m_canvas->setCloud(std::move(cloud));
    updateStats();
    if (m_settingsDlg && m_settingsDlg->isVisible())
        m_settingsDlg->refreshFromCanvas();
}

void PointCloudView::clear()
{
    ui->m_canvas->setCloud(FPointCloudPtr());
    updateStats();
    if (m_settingsDlg && m_settingsDlg->isVisible())
        m_settingsDlg->refreshFromCanvas();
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

VtkCloudView* PointCloudView::canvas() const
{
    return ui->m_canvas;
}

void PointCloudView::setColorMode(int mode)
{
    ui->m_canvas->setColorMode(mode);
    if (m_settingsDlg && m_settingsDlg->isVisible())
        m_settingsDlg->refreshFromCanvas();
}

int PointCloudView::colorMode() const
{
    return ui->m_canvas->colorMode();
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
