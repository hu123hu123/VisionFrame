#include "ImageDisplayWidget.h"
#include "Graph/ToolBlock.h"
#include "ui_ImageDisplayWidget.h"
#include "ImageViewWidget.h"
#include "RoiImageViewWidget.h"
#include "PointCloudView.h"
#include "PointCloud.h"
#include "RecordStore.h"
#include "VtkCloudView.h" // 相机状态 / 本卡点云显示偏好（批次 E）
#include "TaskItem.h"

#include <QComboBox>
#include <QJsonArray>
#include <QSet>
#include <QToolButton>
#include <QTimer>
#include <opencv2/opencv.hpp>

namespace {
constexpr int RoleTaskIdx = Qt::UserRole;
constexpr int RoleNodeId  = Qt::UserRole + 1;
constexpr int RolePin     = Qt::UserRole + 2;
constexpr int RolePath    = Qt::UserRole + 3;
} // namespace

ImageDisplayWidget::ImageDisplayWidget(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::ImageDisplayWidget)
{
    ui->setupUi(this);

    connect(ui->m_recordCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int) { onRecordChanged(); });
    // 用户手动改选 → 写会话级当前记录（3D 面板/其它显示卡随之高亮同一 path）
    connect(ui->m_recordCombo, QOverload<int>::of(&QComboBox::activated),
        this, [this](int) {
            const QString path = recordPath();
            if (!path.isEmpty())
                RecordStore::instance().setCurrentPath(path.toStdString());
        });

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &ImageDisplayWidget::reloadPixmap);
    m_timer->start(33);

    m_lastRevision = RecordStore::instance().revision();
    RecordStore::instance().addListener(this);
}

ImageDisplayWidget::~ImageDisplayWidget()
{
    RecordStore::instance().removeListener(this);
    exitRoiEdit();
}

void ImageDisplayWidget::setTasks(const QVector<TaskItem*>& tasks)
{
    m_tasks = tasks;
    rebuildRecordCombo();
}

void ImageDisplayWidget::refreshTasks(const QVector<TaskItem*>& tasks, TaskItem* current)
{
    TaskItem* prev = currentTask();
    m_tasks = tasks;
    // 切到别的任务时默认看新任务首条；同一任务内的刷新尽量保留当前记录选择
    rebuildRecordCombo((current && current != prev) ? current : nullptr);
}

void ImageDisplayWidget::refreshCombos()
{
    rebuildRecordCombo();
}

QString ImageDisplayWidget::currentNodeId() const
{
    const int i = ui->m_recordCombo->currentIndex();
    return i >= 0 ? ui->m_recordCombo->itemData(i, RoleNodeId).toString() : QString();
}

QString ImageDisplayWidget::currentPin() const
{
    const int i = ui->m_recordCombo->currentIndex();
    return i >= 0 ? ui->m_recordCombo->itemData(i, RolePin).toString() : QString();
}

TaskItem* ImageDisplayWidget::currentTask() const
{
    const int i = ui->m_recordCombo->currentIndex();
    if (i < 0)
        return nullptr;
    const int ti = ui->m_recordCombo->itemData(i, RoleTaskIdx).toInt();
    return (ti >= 0 && ti < m_tasks.size()) ? m_tasks[ti] : nullptr;
}

QString ImageDisplayWidget::recordPath() const
{
    const int i = ui->m_recordCombo->currentIndex();
    const QString path = i >= 0 ? ui->m_recordCombo->itemData(i, RolePath).toString() : QString();
    if (!path.isEmpty())
        return path;
    // 下拉里还没这条（工程刚恢复、任务列表未同步）：保留待绑定的路径，别丢卡片绑定
    return m_wantPath;
}

bool ImageDisplayWidget::setRecordPath(const QString& path)
{
    if (path.isEmpty())
        return false;
    for (int i = 0; i < ui->m_recordCombo->count(); ++i)
    {
        if (ui->m_recordCombo->itemData(i, RolePath).toString() != path)
            continue;
        if (ui->m_recordCombo->currentIndex() != i)
        {
            ui->m_recordCombo->blockSignals(true);
            ui->m_recordCombo->setCurrentIndex(i);
            ui->m_recordCombo->blockSignals(false);
        }
        m_wantPath.clear();
        reloadPixmap();
        return true;
    }
    // 下拉里暂时没有这条（工程刚恢复、任务列表还没同步）：先记住，重建下拉时补选
    m_wantPath = path;
    return false;
}

void ImageDisplayWidget::setKind(const QString& kind)
{
    m_kind = kind;
    // 没数据时也停在对应视图（点云卡不会先闪一下空白图像页）
    if (m_kind == QLatin1String("cloud"))
    {
        if (ui->m_viewStack->currentWidget() != ui->m_cloudView)
            ui->m_viewStack->setCurrentWidget(ui->m_cloudView);
    }
    else if (m_kind == QLatin1String("image"))
    {
        if (ui->m_viewStack->currentWidget() != ui->m_view)
            ui->m_viewStack->setCurrentWidget(ui->m_view);
    }
}

QJsonObject ImageDisplayWidget::cameraState() const
{
    QJsonObject cam;
    VtkCloudView* canvas = ui->m_cloudView ? ui->m_cloudView->canvas() : nullptr;
    if (!canvas)
        return cam;

    const VtkCloudView::CameraState cs = canvas->cameraState();
    auto arr3 = [](const double* v) {
        QJsonArray a;
        a.append(v[0]);
        a.append(v[1]);
        a.append(v[2]);
        return a;
    };
    cam["position"] = arr3(cs.pos);
    cam["target"] = arr3(cs.focal);
    cam["up"] = arr3(cs.up);
    cam["viewAngle"] = cs.viewAngle;
    return cam;
}

void ImageDisplayWidget::restoreCamera(const QJsonObject& cam)
{
    VtkCloudView* canvas = ui->m_cloudView ? ui->m_cloudView->canvas() : nullptr;
    if (!canvas || cam.isEmpty())
        return;

    auto read3 = [&cam](const char* key, double* out) -> bool {
        const QJsonArray a = cam.value(key).toArray();
        if (a.size() < 3)
            return false;
        for (int i = 0; i < 3; ++i)
            out[i] = a.at(i).toDouble(out[i]);
        return true;
    };

    VtkCloudView::CameraState cs = canvas->cameraState();
    read3("position", cs.pos);
    read3("target", cs.focal);
    read3("up", cs.up);
    cs.viewAngle = cam.value("viewAngle").toDouble(cs.viewAngle);
    canvas->setCameraState(cs);
}

QJsonObject ImageDisplayWidget::cloudState() const
{
    QJsonObject o;
    VtkCloudView* canvas = ui->m_cloudView ? ui->m_cloudView->canvas() : nullptr;
    if (canvas)
    {
        o["colorMode"] = canvas->colorMode();
        o["colorLow"] = canvas->colorLow();
        o["colorHigh"] = canvas->colorHigh();
        o["displayMode"] = canvas->displayMode();
        o["lodThreshold"] = static_cast<double>(canvas->lodThreshold());
        o["pointSize"] = canvas->pointSize();
        o["showResult3D"] = canvas->showResult3D();
        return o;
    }
    // 画布还没建：用会话默认偏好（与 displayPrefs() 一致）
    const VtkCloudView::DisplayPrefs& p = VtkCloudView::displayPrefs();
    o["colorMode"] = p.colorMode;
    o["colorLow"] = p.colorLow;
    o["colorHigh"] = p.colorHigh;
    o["displayMode"] = p.displayMode;
    o["lodThreshold"] = static_cast<double>(p.lodThreshold);
    o["pointSize"] = p.pointSize;
    o["showResult3D"] = p.showResult3D;
    return o;
}

void ImageDisplayWidget::restoreCloudState(const QJsonObject& state)
{
    VtkCloudView* canvas = ui->m_cloudView ? ui->m_cloudView->canvas() : nullptr;
    if (!canvas || state.isEmpty())
        return; // 画布还没建时保持会话默认值（pointCloudDefaults 已定）

    if (state.contains("colorMode"))
        canvas->setColorMode(state.value("colorMode").toInt(canvas->colorMode()));
    if (state.contains("displayMode"))
        canvas->setDisplayMode(state.value("displayMode").toInt(canvas->displayMode()));
    if (state.contains("lodThreshold"))
        canvas->setLodThreshold(static_cast<float>(
            state.value("lodThreshold").toDouble(canvas->lodThreshold())));
    if (state.contains("pointSize"))
        canvas->setPointSize(state.value("pointSize").toInt(canvas->pointSize()));
    if (state.contains("colorLow") || state.contains("colorHigh"))
        canvas->setColorRange(state.value("colorLow").toDouble(canvas->colorLow()),
                              state.value("colorHigh").toDouble(canvas->colorHigh()));
    if (state.contains("showResult3D"))
        canvas->setShowResult3D(state.value("showResult3D").toBool(canvas->showResult3D()));
}

void ImageDisplayWidget::recordUpdated(const std::string& /*path*/)
{
    // 结构变化（新节点/新记录/删节点）才重建下拉；纯值刷新只重画当前记录
    const uint64_t rev = RecordStore::instance().revision();
    if (rev != m_lastRevision)
    {
        m_lastRevision = rev;
        rebuildRecordCombo();
        return;
    }
    reloadPixmap(); // 内部按 FRecord::version 去重，未变化时几乎零开销
}

void ImageDisplayWidget::storeReset()
{
    m_lastRevision = RecordStore::instance().revision();
    rebuildRecordCombo();
}

void ImageDisplayWidget::currentPathChanged(const std::string& path)
{
    // 别处（3D 面板 / 其它显示卡）改选了记录 → 本卡跟着高亮同一 path
    const QString want = QString::fromStdString(path);
    if (want.isEmpty() || want == recordPath())
        return;
    setRecordPath(want);
}

void ImageDisplayWidget::onRecordChanged()
{
    // 用户手动切换显示节点：若已不再指向 ROI 绑定工具则先解绑，
    // 否则 ROI 会继续画在别的节点的图像上、却写回原工具。
    if (m_roiTool)
    {
        TaskItem* t = currentTask();
        const GraphNodeData* n = t ? t->graph().findNode(currentNodeId()) : nullptr;
        if (!n || n->tool.get() != m_roiTool)
            exitRoiEdit();
    }
    reloadPixmap();
}

void ImageDisplayWidget::rebuildRecordCombo(TaskItem* preferTask)
{
    // ROI 绑定的工具若已不属于当前选择（任务切换/删除/工程加载），先解绑
    if (m_roiTool)
    {
        bool alive = false;
        if (TaskItem* t = currentTask())
        {
            const GraphNodeData* n = t->graph().findNode(currentNodeId());
            alive = n && n->tool.get() == m_roiTool;
        }
        if (!alive)
            exitRoiEdit();
    }

    TaskItem* prevTask = currentTask();
    const QString prevNode = currentNodeId();
    const QString prevPin = currentPin();
    const QString prevPath = recordPath();

    // 记录列表：各任务下所有节点的图像 / 点云输出终端，名称「块.工具.终端」；
    // 再把 RecordStore 里还没在清单中的记录补进来（试运行预览、隐藏终端的记录等）
    ui->m_recordCombo->blockSignals(true);
    ui->m_recordCombo->clear();
    QSet<QString> addedPaths;
    for (int ti = 0; ti < m_tasks.size(); ++ti)
    {
        TaskItem* t = m_tasks[ti];
        if (!t)
            continue;
        const QString block = t->taskName().isEmpty() ? QString::fromUtf8("块") : t->taskName();
        for (const GraphNodeData& n : t->graph().nodes)
        {
            if (!n.tool)
                continue;
            const std::vector<FTerminal> ports = nodeTerminals(n);
            for (const FTerminal& p : ports)
            {
                if (p.isInput || (p.type != PinType::Image && p.type != PinType::PointCloud))
                    continue;
                const QString pin = QString::fromStdString(p.name);
                const QString title = n.title.isEmpty() ? n.toolTypeId : n.title;
                const QString path = QStringLiteral("%1.%2.%3").arg(block, title, pin);
                ui->m_recordCombo->addItem(path);
                const int idx = ui->m_recordCombo->count() - 1;
                ui->m_recordCombo->setItemData(idx, ti, RoleTaskIdx);
                ui->m_recordCombo->setItemData(idx, n.id, RoleNodeId);
                ui->m_recordCombo->setItemData(idx, pin, RolePin);
                ui->m_recordCombo->setItemData(idx, path, RolePath);
                addedPaths.insert(path);
            }
        }
    }
    // RecordStore 里多出来的记录（节点不在图枚举里也能看）
    const std::vector<FRecordPtr> recs = RecordStore::instance().list();
    for (const FRecordPtr& r : recs)
    {
        if (!r)
            continue;
        if (r->type != PinType::Image && r->type != PinType::PointCloud)
            continue;
        const QString path = QString::fromStdString(r->path);
        if (path.isEmpty() || addedPaths.contains(path))
            continue;
        ui->m_recordCombo->addItem(path);
        const int idx = ui->m_recordCombo->count() - 1;
        ui->m_recordCombo->setItemData(idx, -1, RoleTaskIdx);
        ui->m_recordCombo->setItemData(idx, path, RolePath);
        addedPaths.insert(path);
    }

    int pick = -1;
    if (preferTask)
    {
        const int ti = m_tasks.indexOf(preferTask);
        for (int i = 0; i < ui->m_recordCombo->count() && ti >= 0; ++i)
            if (ui->m_recordCombo->itemData(i, RoleTaskIdx).toInt() == ti)
            {
                pick = i;
                break;
            }
    }
    if (pick < 0 && prevTask)
    {
        const int ti = m_tasks.indexOf(prevTask);
        for (int i = 0; i < ui->m_recordCombo->count() && ti >= 0; ++i)
            if (ui->m_recordCombo->itemData(i, RoleTaskIdx).toInt() == ti &&
                ui->m_recordCombo->itemData(i, RoleNodeId).toString() == prevNode &&
                ui->m_recordCombo->itemData(i, RolePin).toString() == prevPin)
            {
                pick = i;
                break;
            }
    }
    if (pick < 0 && prevTask)
    {
        for (int i = 0; i < ui->m_recordCombo->count(); ++i)
            if (ui->m_recordCombo->itemData(i, RoleNodeId).toString() == prevNode &&
                ui->m_recordCombo->itemData(i, RolePin).toString() == prevPin)
            {
                pick = i;
                break;
            }
    }
    // 节点/终端找不到时按记录路径兜（卡片绑定 setRecordPath 之后不丢选择）
    const QString wantPath = m_wantPath.isEmpty() ? prevPath : m_wantPath;
    if (pick < 0 && !wantPath.isEmpty())
    {
        for (int i = 0; i < ui->m_recordCombo->count(); ++i)
            if (ui->m_recordCombo->itemData(i, RolePath).toString() == wantPath)
            {
                pick = i;
                break;
            }
    }
    if (pick < 0 && ui->m_recordCombo->count() > 0)
        pick = 0;
    if (pick >= 0)
        ui->m_recordCombo->setCurrentIndex(pick);
    ui->m_recordCombo->blockSignals(false);
    // 期望的记录路径已经落到某一项上 → 清掉待补标志
    if (!m_wantPath.isEmpty() && pick >= 0
        && ui->m_recordCombo->itemData(pick, RolePath).toString() == m_wantPath)
        m_wantPath.clear();
    reloadPixmap();
}

void ImageDisplayWidget::reloadPixmap()
{
    TaskItem* t = currentTask();
    const QString nodeId = currentNodeId();
    const QString outName = currentPin();
    const QString path = recordPath();

    // 记录优先：同 path 即同 FRecordPtr（与面板试运行、3D 面板同源）
    FRecordPtr rec;
    if (!path.isEmpty())
        rec = RecordStore::instance().find(path.toStdString());

    // 去重：记录版本（无记录时退回帧计数）未变化就跳过图像转换与重绘
    const uint64_t rv = rec ? rec->version : 0;
    const int fc = rec ? 0 : (t ? t->frameCounter() : -1);
    if (t == m_lastTask && nodeId == m_lastNodeId && outName == m_lastOutName
        && path == m_lastPath && fc == m_lastFrame && rv == m_lastVersion)
        return;

    QImage img;
    FPointCloudPtr cloud;
    bool hasCloud = false;

    // 取值：记录 → 旧接口（节点输出缓存）兜底
    const NodeData* value = rec ? &rec->value : nullptr;
    NodeData fallback;
    if (!value && t && !nodeId.isEmpty() && !outName.isEmpty())
    {
        std::map<std::string, NodeData> outs;
        if (t->snapshotNodeOutputs(nodeId, outs))
        {
            auto it = outs.find(outName.toStdString());
            if (it != outs.end())
            {
                fallback = it->second;
                value = &fallback;
            }
        }
    }
    if (value)
    {
        if (const auto* cp = std::any_cast<FPointCloudPtr>(value))
        {
            cloud = *cp;
            hasCloud = true;
        }
        else if (const cv::Mat* m = std::any_cast<cv::Mat>(value))
        {
            if (m && !m->empty())
                img = matToQImage(*m);
        }
    }

    m_lastTask = t;
    m_lastNodeId = nodeId;
    m_lastOutName = outName;
    m_lastPath = path;
    m_lastVersion = rv;
    m_lastFrame = fc;

    // 上游图像尺寸变化后，旧 ROI 可能落到图外：按新图重裁并回写工具，
    // 避免 ImageShotTool 因 ROI 越界而静默返回 ToolError。
    const QSize newSize = img.size();
    const bool sizeChanged = (newSize != m_lastImageSize) && !newSize.isEmpty();
    m_lastImageSize = newSize;

    if (hasCloud)
    {
        // 点云输出：切到 3D 画布（同一显示卡内，按输出终端类型自动切换）
        if (ui->m_viewStack->currentWidget() != ui->m_cloudView)
            ui->m_viewStack->setCurrentWidget(ui->m_cloudView);
        ui->m_cloudView->setCloud(cloud);
    }
    else
    {
        // 无点云数据：kind=="cloud" 的卡片仍停在 3D 画布（工程恢复后不闪回图像页）
        const bool stayCloud = m_kind == QLatin1String("cloud");
        QWidget* want = stayCloud ? static_cast<QWidget*>(ui->m_cloudView)
                                  : static_cast<QWidget*>(ui->m_view);
        if (ui->m_viewStack->currentWidget() != want)
            ui->m_viewStack->setCurrentWidget(want);
        if (!stayCloud)
            ui->m_view->setImage(img);
    }

    if (m_roiTool && sizeChanged)
        syncRoiToTool();
}

bool ImageDisplayWidget::showNodeInput(const QString& nodeId, const QString& inPin)
{
    TaskItem* t = currentTask();
    if (!t)
        return false;
    const GraphEdgeData* e = t->graph().inputEdge(nodeId, inPin);
    if (!e)
        return false;

    // 在当前任务的记录里定位上游节点的对应输出终端，一次性切换下拉并刷新
    const int ti = m_tasks.indexOf(t);
    for (int i = 0; i < ui->m_recordCombo->count(); ++i)
    {
        if (ui->m_recordCombo->itemData(i, RoleTaskIdx).toInt() == ti &&
            ui->m_recordCombo->itemData(i, RoleNodeId).toString() == e->fromNode &&
            ui->m_recordCombo->itemData(i, RolePin).toString() == e->fromPin)
        {
            ui->m_recordCombo->blockSignals(true);
            ui->m_recordCombo->setCurrentIndex(i);
            ui->m_recordCombo->blockSignals(false);
            reloadPixmap();
            return true;
        }
    }
    return false;
}

QRectF ImageDisplayWidget::clampRoiToImage(const QRectF& roi) const
{
    if (!roi.isValid())
        return QRectF();
    const QRectF img = ui->m_view->imageRect();
    if (!img.isValid())
        return roi; // 尚无图像：不做约束

    QRectF c = roi.normalized();
    c.setWidth(qMin(c.width(), img.width()));
    c.setHeight(qMin(c.height(), img.height()));
    // 先夹左上边界，再兜底夹右下（用 qMax 保证 min<=max，尺寸不足时仍落在图内）
    c.moveLeft(qBound(img.left(), c.left(), qMax(img.left(), img.right() - c.width())));
    c.moveTop(qBound(img.top(), c.top(), qMax(img.top(), img.bottom() - c.height())));
    return c;
}

void ImageDisplayWidget::updateRoiHint()
{
    if (!ui->m_roiHint)
        return;
    if (!m_roiTool)
    {
        ui->m_roiHint->setVisible(false);
        return;
    }
    const QRectF r = ui->m_view->roiRect();
    if (r.isValid())
    {
        ui->m_roiHint->setText(QString::fromUtf8(
            "ROI 编辑中：拖拽绘制 / 拖动移动 / 拖手柄改大小　x=%1 y=%2 w=%3 h=%4")
            .arg(qRound(r.x())).arg(qRound(r.y()))
            .arg(qRound(r.width())).arg(qRound(r.height())));
    }
    else
    {
        ui->m_roiHint->setText(QString::fromUtf8("ROI 编辑中：在图像上拖拽绘制 ROI"));
    }
    ui->m_roiHint->setVisible(true);
}

bool ImageDisplayWidget::enterRoiEdit(FrameToolBase* tool)
{
    if (!tool)
        return false;
    // ROI 只在图像上编辑：当前若停在点云画布，先切回图像页
    if (ui->m_viewStack->currentWidget() != ui->m_view)
        ui->m_viewStack->setCurrentWidget(ui->m_view);
    if (!ui->m_view->hasImage())
        return false;
    exitRoiEdit();

    // 恢复工具已保存的 ROI；否则放一个默认 ROI（图像中央 1/3）
    FRect r;
    QRectF want;
    if (tool->getRoiRect(&r) && r.valid())
        want = QRectF(r.x, r.y, r.w, r.h);
    else
    {
        const QRectF ir = ui->m_view->imageRect();
        want = QRectF(ir.x() + ir.width() / 6.0, ir.y() + ir.height() / 6.0,
                      ir.width() / 3.0, ir.height() / 3.0);
    }

    // 图像尺寸可能已不同于 ROI 保存时（换上游/换相机），先裁到图内
    const QRectF clamped = clampRoiToImage(want);
    if (!clamped.isValid())
        return false;

    ui->m_view->setRoi(clamped);
    ui->m_view->setRoiEditEnabled(true);
    m_roiTool = tool;
    m_roiChangedConn = connect(ui->m_view, &RoiImageViewWidget::roiChanged, this,
        [this](const QRectF&) { syncRoiToTool(); });
    syncRoiToTool(); // 首帧即把（可能被裁剪的）ROI 写回工具并刷新提示
    return true;
}

void ImageDisplayWidget::exitRoiEdit()
{
    if (m_roiChangedConn)
    {
        disconnect(m_roiChangedConn);
        m_roiChangedConn = QMetaObject::Connection();
    }
    m_roiTool = nullptr;
    ui->m_view->setRoiEditEnabled(false);
    ui->m_view->clearRoi();
    updateRoiHint();
}

bool ImageDisplayWidget::isRoiEditing(const FrameToolBase* tool) const
{
    return m_roiTool && m_roiTool == tool;
}

void ImageDisplayWidget::syncRoiToTool()
{
    if (!m_roiTool)
        return;

    const QRectF raw = ui->m_view->roiRect();
    if (raw.isValid()) // 无效 = 绘制被取消（面积过小），保留工具旧值
    {
        const QRectF clamped = clampRoiToImage(raw);
        if (clamped.isValid())
        {
            // 越界部分裁剪后回写视图，保证画面所见与工具所得一致
            if (clamped != raw)
                ui->m_view->setRoi(clamped);

            FRect fr;
            fr.x = clamped.x();
            fr.y = clamped.y();
            fr.w = clamped.width();
            fr.h = clamped.height();
            m_roiTool->setRoiRect(fr);
        }
    }
    updateRoiHint();
}