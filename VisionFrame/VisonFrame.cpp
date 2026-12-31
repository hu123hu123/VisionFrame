#include "VisonFrame.h"
#include "ui_VisonFrame.h"

#include "NodeEditor/NodeEditorView.h"
#include "NodeEditor/NodeEditorScene.h"
#include "NodeEditor/ToolPaletteWidget.h"
#include "NodeEditor/EditorToolHost.h" // 参数面板的上游数据/执行服务（v4 契约实现）
#include "NodeEditor/ToolIcons.h"     // 工具图标（工具箱/对话框共用）
#include "NodeEditor/NodeGraphicsItem.h"
#include "TerminalPicker.h"  // 终端树（与插件共源码）
#include "ToolBlockEditor.h" // ToolBlock 子图编辑器
#include "Graph/ToolBlock.h"
#include "Graph/NodeTerminals.h"   // NodeTerminalStore（终端操作落地）
#include "Graph/PortConfig.h"      // isPortConfigEmpty / collectAllPorts
#include "TerminalOps.h"           // TerminalOp / TerminalOps
#include "RecordStore.h"           // 记录库（批次 C）
#include "ToolFactory.h"
#include "ToolEditorFactory.h"   // 参数界面注册表 + IFrameToolEditor 抽象（界面程序集提供实现）
#include "Display/ImageDisplayWidget.h"
#include "VtkCloudView.h" // 3D 显示偏好（工程界面设置）
#include "Log/LogPanelWidget.h"
#include "BlockTerminalPanel.h"
#include "Display/MultiDisplayWidget.h"
#include "Display/UiPrefs.h" // 会话级界面偏好（批次 E）
#include <QActionGroup>
#include "TaskStatusPanel.h"
#include "TaskItem.h"
#include "TaskController.h"
#include "GlobalConfig.h"

#ifdef VF_HAS_COMM
#include "Comm/CommDialog.h"
#endif

#include <QToolBar>
#include <QToolButton>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QAction>
#include <QDockWidget>
#include <QDialog>
#include <QMenu>
#include <QDesktopServices>
#include <QDir>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QDesktopServices>
#include <QDir>
#include <QPair>
#include <QMessageBox>
#include <QTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHeaderView>
#include <QInputDialog>
#include <QScreen>
#include <QStatusBar>
#include <QTableWidget>

VisionFrame::VisionFrame(QWidget* parent)
    : QMainWindow(parent), ui(new Ui::VisionFrame)
{
    ui->setupUi(this);

    // Record 体系：载荷同一性判定补上 OpenCV 图像（cv::Mat 共享数据缓冲即同一对象）。
    // RecordStore 本身不依赖 OpenCV，比较器由宿主注入。
    RecordStore::instance().setPayloadIdentity([](const NodeData& data) -> const void* {
        if (const auto* m = std::any_cast<cv::Mat>(&data))
            return (m && !m->empty()) ? static_cast<const void*>(m->data) : nullptr;
        return nullptr;
    });

    // 会话级界面偏好（批次 E）：把当前工程会话的偏好对象交给 VtkCloudView，
    // 它的 displayPrefs() 就转发到这里（FrameImageView 因此不需要依赖 VisionFrame）。
    VtkCloudView::setDisplayPrefsProvider([]() -> VtkCloudView::DisplayPrefs* {
        return &UiPrefs::current().cloudDefaults();
    });

    // centralwidget 仅用于让 Designer 具备合法落点、稳定 dock 布局（规避点击 DockWidget 闪退），
    // 运行时移除，恢复纯停靠布局
    setCentralWidget(nullptr);

    // 蓝图场景与视图绑定
    m_editorScene = new NodeEditorScene(this);
    ui->m_editorView->setScene(m_editorScene);

    // 编辑器与图像显示左右分栏
    splitDockWidget(ui->m_editorDock, ui->m_displayDock, Qt::Horizontal);
    resizeDocks({ ui->m_editorDock, ui->m_displayDock }, { 820, 420 }, Qt::Horizontal);

    // 允许 dock 嵌套：单个停靠区可沿任意方向拆分，横/竖布局互转更顺手
    setDockNestingEnabled(true);

    // 页面分组切换交给各 dock 自带的 toggleViewAction：
    // 勾选 ↔ 显隐天然双向同步（自己 connect 只能单向，用 × 关掉面板后菜单会一直显示"已勾选"）。
    auto* layoutMenu = new QMenu(this);
    auto addDockToggle = [layoutMenu](QDockWidget* dock, const QString& text) {
        QAction* act = dock->toggleViewAction();
        act->setText(text);
        act->setToolTip(QString::fromUtf8("显示/隐藏%1").arg(text));
        layoutMenu->addAction(act);
    };
    addDockToggle(ui->m_paletteDock, QString::fromUtf8("工具"));
    addDockToggle(ui->m_editorDock, QString::fromUtf8("蓝图"));
    addDockToggle(ui->m_displayDock, QString::fromUtf8("显示"));

    // 设置 / 布局管理 下拉菜单
    auto* settingsMenu = new QMenu(this);
    settingsMenu->addAction(ui->actionNewProject);
    settingsMenu->addAction(ui->actionOpenProject);
    settingsMenu->addAction(ui->actionSaveProject);
    ui->m_settingsBtn->setMenu(settingsMenu);

    // 帮助菜单：示例工程快速打开（扫描 Examples 目录，加示例自动出现）
    {
        auto* helpMenu = new QMenu(this);

        QMenu* exMenu = helpMenu->addMenu(QString::fromUtf8("示例项目"));
        QStringList dirs;
        const QString appDir = QCoreApplication::applicationDirPath();
        dirs << appDir + QStringLiteral("/Examples")
             << appDir + QStringLiteral("/../Examples")
             << appDir + QStringLiteral("/../../Examples");

        QString examplesDir;
        QStringList rootProjFiles;
        QList<QPair<QString, QStringList>> categories;

        for (const QString& d : dirs)
        {
            QDir dir(d);
            if (!dir.exists())
                continue;
            const QStringList found = dir.entryList({ QStringLiteral("*.vfproj") }, QDir::Files, QDir::Name);
            QStringList rootFiles;
            for (const QString& f : found)
                rootFiles << dir.absoluteFilePath(f);

            // 分类子目录（如 01_2D图像处理/、03_3D点云检测/）：每个子目录一组菜单
            QList<QPair<QString, QStringList>> cats;
            const QStringList subDirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            for (const QString& sd : subDirs)
            {
                QDir sdir(dir.absoluteFilePath(sd));
                const QStringList sf = sdir.entryList({ QStringLiteral("*.vfproj") }, QDir::Files, QDir::Name);
                if (sf.isEmpty())
                    continue;
                QStringList paths;
                for (const QString& f : sf)
                    paths << sdir.absoluteFilePath(f);
                cats.append(QPair<QString, QStringList>(sd, paths));
            }

            if (rootFiles.isEmpty() && cats.isEmpty())
                continue;
            examplesDir = dir.absolutePath();
            rootProjFiles = rootFiles;
            categories = cats;
            break;
        }

        if (rootProjFiles.isEmpty() && categories.isEmpty())
        {
            QAction* none = exMenu->addAction(QString::fromUtf8("（未找到示例）"));
            none->setEnabled(false);
        }
        else
        {
            auto addProjAction = [this](QMenu* menu, const QString& f) {
                QAction* act = menu->addAction(QFileInfo(f).completeBaseName());
                act->setToolTip(f);
                connect(act, &QAction::triggered, this, [this, f]() {
                    if (!openProjectFile(f))
                        QMessageBox::warning(this, QString::fromUtf8("打开示例"),
                            QString::fromUtf8("无法打开：%1").arg(f));
                });
            };
            for (const QString& f : rootProjFiles)
                addProjAction(exMenu, f);
            for (const auto& cat : categories)
            {
                QMenu* catMenu = exMenu->addMenu(cat.first);
                for (const QString& f : cat.second)
                    addProjAction(catMenu, f);
            }
            exMenu->addSeparator();
            connect(exMenu->addAction(QString::fromUtf8("打开示例目录")), &QAction::triggered, this,
                [examplesDir]() { QDesktopServices::openUrl(QUrl::fromLocalFile(examplesDir)); });
        }

        ui->m_helpBtn->setMenu(helpMenu); // 帮助只放帮助相关，新建在「设置」里已有
    }

    ui->m_layoutBtn->setMenu(layoutMenu);

    // 日志面板：把 LogPanelWidget 塞进 UI 里已有的 m_logDock，并在布局菜单暴露开关。
    // 图像显示：换成支持多窗口的容器（每个窗口独立选择块/节点/输出终端）
    m_multiDisplay = new MultiDisplayWidget(this);
    ui->m_displayDock->setWidget(m_multiDisplay); // 替换 .ui 里的单个 m_display

    // 显示区的排列与增删统一收进「布局」菜单，显示区本身不放工具条（空间全给图像）
    layoutMenu->addSeparator();
    QMenu* dispLayoutMenu = layoutMenu->addMenu(QString::fromUtf8("显示排列"));
    auto* colsGroup = new QActionGroup(this);
    colsGroup->setExclusive(true);
    for (int c = 1; c <= 3; ++c)
    {
        QAction* act = dispLayoutMenu->addAction(QString::fromUtf8("%1 列").arg(c));
        act->setCheckable(true);
        act->setChecked(c == 1);
        colsGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, c]() { m_multiDisplay->setColumns(c); });
    }
    layoutMenu->addAction(QString::fromUtf8("添加显示窗口"), this, [this]() {
        m_multiDisplay->addDisplay();
    });

    m_logPanel = new LogPanelWidget(this);
    m_logPanel->registerWithLogger();

    // 底部做成"日志 / 块终端"两个标签页：不额外占 dock 空间，
    // 「块终端」看的是顶层块的对外终端（工具内部的终端在参数对话框的终端页里看）
    m_blockTermPanel = new BlockTerminalPanel(this);
    m_bottomTabs = new QTabWidget(ui->m_logDock);
    m_bottomTabs->addTab(m_logPanel, QString::fromUtf8("日志"));
    m_bottomTabs->addTab(m_blockTermPanel, QString::fromUtf8("块终端"));
    m_bottomTabs->setCurrentIndex(1); // 默认看块终端，结果一目了然；日志需要时点过去
    ui->m_logDock->setWidget(m_bottomTabs);
    ui->m_logDock->setWindowTitle(QString::fromUtf8("日志 / 终端"));
    ui->m_logDock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);

    addDockToggle(ui->m_logDock, QString::fromUtf8("日志"));

    // 运行状态：非模态弹窗，默认不显示（不再占用右侧 dock），从「布局」菜单按需打开。
    m_statusPanel = new TaskStatusPanel(this);

    m_statusDialog = new QDialog(this);
    m_statusDialog->setObjectName(QStringLiteral("m_statusDialog"));
    m_statusDialog->setWindowTitle(QString::fromUtf8("运行状态"));
    m_statusDialog->setModal(false);
    m_statusDialog->resize(420, 560);
    {
        auto* lay = new QVBoxLayout(m_statusDialog);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(m_statusPanel);
    }
    m_statusDialog->hide();

    m_statusToggleAction = new QAction(QString::fromUtf8("运行状态"), this);
    m_statusToggleAction->setCheckable(true);
    m_statusToggleAction->setChecked(false);
    connect(m_statusToggleAction, &QAction::toggled, this, [this](bool on) {
        if (on)
        {
            m_statusDialog->show();
            m_statusDialog->raise();
            m_statusPanel->refresh(allTasks());
        }
        else
        {
            m_statusDialog->hide();
        }
    });
    connect(m_statusDialog, &QDialog::finished, this, [this](int) {
        QSignalBlocker block(m_statusToggleAction);
        m_statusToggleAction->setChecked(false);
    });
    layoutMenu->addAction(m_statusToggleAction);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setInterval(200);
    connect(m_statusTimer, &QTimer::timeout, this, [this]() {
        if (m_statusDialog->isVisible())
            m_statusPanel->refresh(allTasks());

        // 底部停在「块终端」页时才刷新，避免无谓开销
        if (m_bottomTabs && m_bottomTabs->currentIndex() == 1 && m_blockTermPanel)
            m_blockTermPanel->refresh();

        // 运行中把各节点的输出刷到节点上（加锁取快照，避免与工作线程竞争）
        if (m_running && m_editorScene && m_currentTask)
        {
            for (const GraphNodeData& n : m_currentTask->graph().nodes)
            {
                std::map<std::string, NodeData> outs;
                m_currentTask->snapshotNodeOutputs(n.id, outs);
                m_editorScene->updateNodeValues(n.id, outs);
            }
        }
    });
    m_statusTimer->start();

    // 侧边 dock 只给**最大宽度**，不固定宽度——用户想多宽由拖动决定，
    // 但别让它把蓝图挤没（这才是布局该管的事）。
    // 工具树给个上限就够；图像显示不设上限：浮动后要能拉满屏，多列排布才看得清。
    ui->m_paletteDock->setMaximumWidth(280);  // 工具树：够显示完整工具名就行


    // 日志默认停到「图像显示」下方（右侧竖排：图像在上、日志在下），
    // 不再横跨整个底部——底部横条会把蓝图挤矮，而日志通常只是辅助看
    splitDockWidget(ui->m_displayDock, ui->m_logDock, Qt::Vertical);

    // 默认比例仍给个初值（构造期设置会被 .ui 覆盖，所以 show 之后再来一次）
    QTimer::singleShot(0, this, [this]() {
        resizeDocks({ ui->m_paletteDock, ui->m_editorDock, ui->m_displayDock },
                    { 200, 820, 420 }, Qt::Horizontal);
        // 右侧竖排：图像 6 成、日志 4 成
        resizeDocks({ ui->m_displayDock, ui->m_logDock }, { 380, 240 }, Qt::Vertical);
    });

    // 标题栏下方：项目功能块（通信设置 + 弹簧 + 运行/停止大按钮，定义在 VisonFrame.ui 的 m_runBar）
    connect(ui->m_runToggleBtn, &QPushButton::clicked, this, &VisionFrame::onRunToggle);

#ifdef VF_HAS_COMM
    // 通信设置与测试：非模态弹窗，与「运行状态」同一范式（不占 dock，可一直开着调链路）
    connect(ui->m_commBtn, &QPushButton::clicked, this, [this]() {
        if (!m_commDialog)
            m_commDialog = new CommDialog(this);
        m_commDialog->reload();
        m_commDialog->show();
        m_commDialog->raise();
        m_commDialog->activateWindow();
    });
#else
    ui->m_commBtn->setEnabled(false);
    ui->m_commBtn->setToolTip(QString::fromUtf8("本次构建未启用通信集成（未找到 QTCommunication）"));
#endif

    // 蓝图顶部块行按钮绑定到既有 action（自动跟随 applyMode 启用状态）
    ui->m_addTaskBtn->setDefaultAction(ui->actionAddTask);
    ui->m_delTaskBtn->setDefaultAction(ui->actionDelTask);
    ui->m_stepBtn->setDefaultAction(ui->actionStep);

    // 文件操作
    connect(ui->actionNewProject, &QAction::triggered, this, &VisionFrame::onNewProject);
    connect(ui->actionOpenProject, &QAction::triggered, this, &VisionFrame::onOpenProject);
    connect(ui->actionSaveProject, &QAction::triggered, this, &VisionFrame::onSaveProject);

    // 块管理
    connect(ui->actionAddTask, &QAction::triggered, this, &VisionFrame::onAddTask);
    connect(ui->actionDelTask, &QAction::triggered, this, &VisionFrame::onRemoveTask);
    connect(ui->m_taskCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &VisionFrame::onTaskSelectionChanged);
    ui->m_taskCombo->setEditable(true);
    ui->m_taskCombo->setInsertPolicy(QComboBox::NoInsert);
    connect(ui->m_taskCombo->lineEdit(), &QLineEdit::editingFinished, this, &VisionFrame::onTaskRename);

    // 运行控制
    connect(ui->actionStep, &QAction::triggered, this, &VisionFrame::onStepRun);

    connect(ui->m_palette, &ToolPaletteWidget::toolActivated, this, &VisionFrame::onToolActivated);
    connect(ui->m_editorView, &NodeEditorView::toolDropped, this, &VisionFrame::onToolDropped);
    connect(m_editorScene, &NodeEditorScene::nodeEditRequested, this, &VisionFrame::onNodeEditRequested);
    connect(m_editorScene, &NodeEditorScene::nodeContextMenuRequested, this, &VisionFrame::onNodeContextMenu);
    connect(m_editorScene, &NodeEditorScene::blankContextMenuRequested, this,
        [this](const QPoint& screenPos, const QPointF& scenePos) {
            if (!m_currentTask)
                return;
            QMenu menu(this);
            QMenu* toolMenu = menu.addMenu(QString::fromUtf8("添加工具"));
            for (const std::string& catStd : ToolFactory::instance().categories())
            {
                QMenu* sub = toolMenu->addMenu(QString::fromStdString(catStd));
                for (const ToolEntry& e : ToolFactory::instance().tools())
                {
                    if (e.category != catStd)
                        continue;
                    QAction* act = sub->addAction(QString::fromStdString(e.displayName));
                    const QString typeId = QString::fromStdString(e.typeId);
                    connect(act, &QAction::triggered, this,
                        [this, typeId, scenePos]() { m_editorScene->addNode(typeId, scenePos); });
                }
            }
            QAction* blockAct = menu.addAction(QString::fromUtf8("添加 ToolBlock 容器"));
            menu.addSeparator();
            QAction* exportBlockAct = menu.addAction(QString::fromUtf8("导出当前块..."));
            QAction* importToolAct = menu.addAction(QString::fromUtf8("导入工具..."));
            QAction* importBlockAct = menu.addAction(QString::fromUtf8("导入块..."));

            QAction* chosen = menu.exec(screenPos);
            if (!chosen)
                return;

            if (chosen == exportBlockAct)
            {
                const QString path = QFileDialog::getSaveFileName(this, QString::fromUtf8("导出块"),
                    m_currentTask->taskName() + QStringLiteral(".vfblock"),
                    QString::fromUtf8("VisionFrame 块 (*.vfblock)"));
                if (path.isEmpty())
                    return;
                if (ProjectConfig::instance().saveBlock(m_currentTask, path))
                    VFL_INFO("app") << "块已导出: " << path.toStdString();
                return;
            }
            if (chosen == importToolAct || chosen == importBlockAct)
            {
                const bool isBlock = (chosen == importBlockAct);
                const QString path = QFileDialog::getOpenFileName(this,
                    isBlock ? QString::fromUtf8("导入块") : QString::fromUtf8("导入工具"), QString(),
                    isBlock ? QString::fromUtf8("VisionFrame 块 (*.vfblock)")
                            : QString::fromUtf8("VisionFrame 工具 (*.vftool)"));
                if (path.isEmpty())
                    return;

                TaskGraph& g = m_currentTask->graph();
                if (isBlock)
                {
                    // 导入的块变成一个容器节点，双击进去还能继续编辑
                    TaskItem* imported = ProjectConfig::instance().loadBlock(path);
                    if (!imported)
                        return;
                    GraphNodeData n;
                    n.id = g.newId();
                    n.toolTypeId = QString::fromUtf8(kToolBlockTypeId);
                    n.title = imported->taskName();
                    n.pos = scenePos;
                    n.subGraph = std::make_shared<TaskGraph>(imported->graph());
                    normalizePortConfig(n); // 容器终端配置归一化（v2）
                    g.nodes.append(n);
                    delete imported; // 只借它的图
                }
                else if (!ProjectConfig::instance().loadNodeInto(g, path, scenePos))
                {
                    return;
                }
                m_editorScene->rebuild();
                return;
            }

            if (chosen == blockAct)
                addToolBlockAt(scenePos);
        });
    connect(m_editorScene, &NodeEditorScene::graphChanged, this, [this]() {
        m_multiDisplay->refreshCombos();
    });

    m_highlightTimer = new QTimer(this);
    connect(m_highlightTimer, &QTimer::timeout, this, &VisionFrame::onHighlightTick);
    m_highlightTimer->start(30);

    // 诊断采样：每 10s 记录进程工作集与存活工具实例数（类别 diag），用于内存排查与修复验证
    m_diagTimer = new QTimer(this);
    connect(m_diagTimer, &QTimer::timeout, this, &VisionFrame::onDiagTick);
    m_diagTimer->start(10000);

    applyMode(true);

    if (ProjectConfig::instance().taskItems.isEmpty())
        addTaskInternal(uniqueTaskName(QStringLiteral("Block")));

    refreshTaskCombo();
    updateWindowTitle();
}

VisionFrame::~VisionFrame()
{
    m_highlightTimer->stop();
    TaskController::instance().ClearAllTasks();
    delete ui;
}

void VisionFrame::applyMode(bool editMode)
{
    // 运行中只禁「改结构」的动作，视图本身保持可交互：
    // 还能滚动、缩放、点选节点、双击打开面板看参数和终端值。
    m_editorScene->setEditEnabled(editMode);
    ui->m_palette->setEnabled(editMode);
    ui->m_taskCombo->setEnabled(editMode);
    ui->actionAddTask->setEnabled(editMode);
    ui->actionDelTask->setEnabled(editMode);
    ui->actionNewProject->setEnabled(editMode);
    ui->actionOpenProject->setEnabled(editMode);
    ui->actionSaveProject->setEnabled(editMode);
    ui->actionStep->setEnabled(editMode);
    ui->m_runToggleBtn->setText(editMode ? QString::fromUtf8("运行") : QString::fromUtf8("停止"));
}

QVector<TaskItem*> VisionFrame::allTasks() const
{
    return ProjectConfig::instance().taskItems;
}

TaskItem* VisionFrame::addTaskInternal(const QString& name)
{
    auto* task = new TaskItem();
    task->setTaskName(name);
    TaskController::instance().AddTask(task);
    return task;
}

void VisionFrame::refreshTaskCombo(TaskItem* selectTask)
{
    ui->m_taskCombo->blockSignals(true);
    ui->m_taskCombo->clear();
    const auto& items = ProjectConfig::instance().taskItems;
    for (TaskItem* t : items)
        ui->m_taskCombo->addItem(t->taskName());
    ui->m_taskCombo->blockSignals(false);

    int idx = selectTask ? items.indexOf(selectTask) : 0;
    if (idx < 0)
        idx = 0;
    if (!items.isEmpty())
        ui->m_taskCombo->setCurrentIndex(idx);
    onTaskSelectionChanged(ui->m_taskCombo->currentIndex());
}

void VisionFrame::bindToTask(TaskItem* task)
{
    m_editorScene->setGraph(task ? &task->graph() : nullptr);
    m_multiDisplay->refreshTasks(allTasks(), task);
    if (m_blockTermPanel)
        m_blockTermPanel->setBlock(task); // 块终端面板跟随当前块
}

QString VisionFrame::uniqueTaskName(const QString& base) const
{
    const auto& items = allTasks();
    auto exists = [&items](const QString& name) {
        for (const TaskItem* t : items)
            if (t->taskName() == name)
                return true;
        return false;
    };

    if (!exists(base))
        return base;

    int counter = 2;
    while (true) {
        const QString candidate = base + QStringLiteral("_") + QString::number(counter++);
        if (!exists(candidate))
            return candidate;
    }
}

void VisionFrame::updateWindowTitle()
{
    const QString name = ProjectConfig::instance().projectName().trimmed();
    setWindowTitle(name.isEmpty() ? QStringLiteral("VisionFrame")
                                  : QStringLiteral("VisionFrame - %1").arg(name));
}

void VisionFrame::onAddTask()
{
    refreshTaskCombo(addTaskInternal(uniqueTaskName(QStringLiteral("Block"))));
}

void VisionFrame::onRemoveTask()
{
    const int idx = ui->m_taskCombo->currentIndex();
    const auto& items = ProjectConfig::instance().taskItems;
    if (idx < 0 || idx >= items.size())
        return;

    if (items.size() <= 1) {
        QMessageBox::warning(this, QString::fromUtf8("提示"), QString::fromUtf8("至少保留一个块。"));
        return;
    }

    TaskItem* t = items[idx];
    if (QMessageBox::question(this, QString::fromUtf8("确认"),
            QString::fromUtf8("确定删除块“%1”吗？").arg(t->taskName())) != QMessageBox::Yes)
        return;

    if (m_currentTask == t) {
        m_currentTask = nullptr;
        m_editorScene->setGraph(nullptr);
    }
    TaskController::instance().RemoveTask(t);
    refreshTaskCombo();
}

void VisionFrame::onTaskSelectionChanged(int idx)
{
    const auto& items = ProjectConfig::instance().taskItems;
    m_currentTask = (idx >= 0 && idx < items.size()) ? items[idx] : nullptr;
    bindToTask(m_currentTask);
}

void VisionFrame::onTaskRename()
{
    if (!m_currentTask)
        return;

    const QString newName = ui->m_taskCombo->currentText().trimmed();
    if (newName.isEmpty() || newName == m_currentTask->taskName()) {
        refreshTaskCombo(m_currentTask);
        return;
    }

    for (const TaskItem* t : allTasks()) {
        if (t != m_currentTask && t->taskName() == newName) {
            QMessageBox::warning(this, QString::fromUtf8("提示"),
                QString::fromUtf8("块名“%1”已存在。").arg(newName));
            refreshTaskCombo(m_currentTask);
            return;
        }
    }

    m_currentTask->setTaskName(newName);
    ui->m_taskCombo->setItemText(ui->m_taskCombo->currentIndex(), newName);
    m_multiDisplay->refreshTasks(allTasks(), m_currentTask);
}

void VisionFrame::onRunToggle()
{
    if (m_running)
        TaskController::instance().StopAllTasks();
    else
        TaskController::instance().StartAllTasks();
}

void VisionFrame::onStepRun()
{
    if (m_currentTask && !m_currentTask->isRunning())
        m_currentTask->runOnce();
}

void VisionFrame::onToolActivated(const QString& typeId)
{
    if (typeId == QString::fromUtf8(kToolBlockTypeId))
    {
        addToolBlockAt(ui->m_editorView->sceneCenter());
        return;
    }
    m_editorScene->addNode(typeId, ui->m_editorView->sceneCenter());
}

void VisionFrame::onToolDropped(const QString& typeId, const QPointF& scenePos)
{
    if (typeId == QString::fromUtf8(kToolBlockTypeId))
    {
        addToolBlockAt(scenePos);
        return;
    }
    m_editorScene->addNode(typeId, scenePos);
}

void VisionFrame::addToolBlockAt(const QPointF& scenePos)
{
    if (!m_currentTask)
        return;

    TaskGraph& g = m_currentTask->graph();
    GraphNodeData n;
    n.id = g.newId();
    n.toolTypeId = QString::fromUtf8(kToolBlockTypeId);
    n.title = QStringLiteral("ToolBlock");
    n.pos = scenePos;
    n.subGraph = std::make_shared<TaskGraph>(); // 空子图，双击进去搭
    normalizePortConfig(n);                     // 容器终端配置归一化（v2）
    g.nodes.append(n);
    m_editorScene->rebuild();
}

namespace {

QString pinTypeLabel(PinType t)
{
    switch (t)
    {
    case PinType::Image:  return QStringLiteral("Image");
    case PinType::Bool:   return QStringLiteral("Bool");
    case PinType::Int:    return QStringLiteral("Int");
    case PinType::Double: return QStringLiteral("Double");
    case PinType::String: return QStringLiteral("String");
    case PinType::PointCloud: return QStringLiteral("PointCloud");
    case PinType::Plane:  return QStringLiteral("Plane");
    case PinType::RangeImage: return QStringLiteral("RangeImage");
    case PinType::Any:
    default:              return QStringLiteral("Any");
    }
}

} // namespace

namespace {

// 绑定候选 key 的分隔符：nodeId + \x1f + pinName
const QChar kBindSep = QChar(0x1f);

QString makeBindingKey(const QString& nodeId, const QString& pin)
{
    return nodeId + kBindSep + pin;
}

bool splitBindingKey(const QString& key, QString* nodeId, QString* pin)
{
    if (!key.contains(kBindSep))
        return false;
    if (nodeId)
        *nodeId = key.section(kBindSep, 0, 0);
    if (pin)
        *pin = key.section(kBindSep, 1);
    return true;
}

// ToolBlock 的子图里所有可绑定的终端（节点标题.终端名）
QVector<QPair<QString, QString>> bindingCandidates(const TaskGraph& sub)
{
    QVector<QPair<QString, QString>> out;
    for (const GraphNodeData& n : sub.nodes)
    {
        const QString title = n.title.isEmpty() ? n.id : n.title;
        for (const FTerminal& t : nodeTerminals(n))
        {
            const QString pin = QString::fromStdString(t.name);
            const QString label = QStringLiteral("%1.%2  (%3 · %4)")
                                      .arg(title, pin, pinTypeLabel(t.type),
                                           t.isInput ? QString::fromUtf8("输入") : QString::fromUtf8("输出"));
            out.append(qMakePair(makeBindingKey(n.id, pin), label));
        }
    }
    return out;
}

// 在 ToolBlock 上新建用户终端（统一走 TerminalPicker 的「新建」区）
bool createBlockTerminal(QWidget* parent, TaskGraph& graph, const QString& nodeId,
                         bool isInput, bool lockDirection)
{
    GraphNodeData* node = graph.findNode(nodeId);
    if (!node || !node->subGraph)
        return false;

    const std::vector<PortInfo> all = collectAllPorts(*node);
    TerminalPicker::Options opt;
    opt.allowCreate = true;
    opt.defaultIsInput = isInput;
    opt.lockDirection = lockDirection;
    opt.bindings = bindingCandidates(*node->subGraph);
    opt.hint = QString::fromUtf8("新建的终端会出现在本 ToolBlock 的节点上；绑定指向子图里的某个终端。");

    const QString title = node->title.isEmpty() ? nodeId : node->title;
    const TerminalPickResult res = TerminalPicker::pickEx(parent, title, all, opt);
    if (res.kind != TerminalPickResult::Kind::New || res.name.isEmpty())
        return false;

    NodeTerminalStore store(graph, nodeId.toStdString());
    TerminalOp op;
    op.kind = TerminalOpKind::Add;
    op.name = res.name.toStdString();
    op.type = res.type;
    op.isInput = res.isInput;
    op.text = res.description.toStdString();

    std::string why;
    if (!store.apply(op, &why))
    {
        QMessageBox::warning(parent, QString::fromUtf8("添加终端"),
                             QString::fromUtf8("添加失败：%1").arg(QString::fromStdString(why)));
        return false;
    }

    // 绑定（可选）：把 extraTerminals 里刚加的那条记上 binding
    if (!res.bindingKey.isEmpty())
    {
        QString bNode, bPin;
        if (splitBindingKey(res.bindingKey, &bNode, &bPin))
        {
            for (int i = node->portConfig.extraTerminals.size() - 1; i >= 0; --i)
            {
                if (node->portConfig.extraTerminals[i].name != res.name)
                    continue;
                node->portConfig.extraTerminals[i].bindingNodeId = bNode;
                node->portConfig.extraTerminals[i].bindingPin = bPin;
                break;
            }
        }
    }
    return true;
}

} // namespace

void VisionFrame::onTerminalsChanged(const QString& nodeId)
{
    if (!m_currentTask)
        return;

    if (m_running)
    {
        // 运行中不改图结构：只提示，停止后再重建
        statusBar()->showMessage(QString::fromUtf8("终端已修改：请停止运行后重建连线"), 6000);
        VFL_WARN("app") << "终端已修改，停止运行后重建连线";
        return;
    }

    const int dropped = m_currentTask->graph().dropDanglingEdges();
    if (dropped > 0)
        VFL_INFO("app") << "终端变更：清理失效连线 " << dropped << " 条";
    if (m_editorScene)
        m_editorScene->refreshNodePins(nodeId);
    if (m_multiDisplay)
        m_multiDisplay->refreshCombos();
}

void VisionFrame::onNodeContextMenu(const QString& nodeId, const QPoint& screenPos)
{
    if (!m_currentTask || !m_editorScene)
        return;

    GraphNodeData* node = m_currentTask->graph().findNode(nodeId);
    if (!node || (!node->tool && !node->subGraph))
        return;

    const bool isBlock = node->subGraph != nullptr;

    QMenu menu(this);
    QAction* editAct = menu.addAction(isBlock ? QString::fromUtf8("编辑子图...")
                                              : QString::fromUtf8("参数 / 终端..."));
    QAction* addInputAct = nullptr;
    QAction* addOutputAct = nullptr;
    QAction* addTermAct = nullptr;
    QAction* manageAct = nullptr;
    QAction* exportToolAct = nullptr;
    if (isBlock)
    {
        addInputAct = menu.addAction(QString::fromUtf8("添加输入终端..."));
        addOutputAct = menu.addAction(QString::fromUtf8("添加输出终端..."));
        manageAct = menu.addAction(QString::fromUtf8("管理终端..."));
    }
    else
    {
        addTermAct = menu.addAction(QString::fromUtf8("添加终端..."));
        exportToolAct = menu.addAction(QString::fromUtf8("导出此工具..."));
    }

    QAction* resetAct = nullptr;
    const bool hasPortConfig = !isPortConfigEmpty(node->portConfig);
    if (hasPortConfig)
    {
        menu.addSeparator();
        resetAct = menu.addAction(QString::fromUtf8("重置终端布局"));
    }

    QAction* chosen = menu.exec(screenPos);
    if (!chosen)
        return;

    if (chosen == editAct)
    {
        onNodeEditRequested(nodeId);
    }
    else if (exportToolAct && chosen == exportToolAct)
    {
        const QString path = QFileDialog::getSaveFileName(this, QString::fromUtf8("导出工具"),
            (node->title.isEmpty() ? node->id : node->title) + QStringLiteral(".vftool"),
            QString::fromUtf8("VisionFrame 工具 (*.vftool)"));
        if (path.isEmpty())
            return;
        if (ProjectConfig::instance().saveNode(*node, path))
            VFL_INFO("app") << "工具已导出: " << path.toStdString();
        return;
    }
    else if (addTermAct && chosen == addTermAct)
    {
        // 终端树：根节点为工具类名、按类型分组，已显示的终端置灰
        const QString pin = TerminalPicker::pick(this, node->toolTypeId, collectAllPorts(*node));
        if (pin.isEmpty())
            return;
        NodeTerminalStore store(m_currentTask->graph(), nodeId.toStdString());
        TerminalOp op;
        op.kind = TerminalOpKind::Show;
        op.id = pin.toStdString();
        op.name = pin.toStdString();
        std::string why;
        if (!store.apply(op, &why))
        {
            QMessageBox::warning(this, QString::fromUtf8("添加终端"),
                                 QString::fromUtf8("操作失败：%1").arg(QString::fromStdString(why)));
            return;
        }
        onTerminalsChanged(nodeId);
    }
    else if (addInputAct && chosen == addInputAct)
    {
        if (createBlockTerminal(this, m_currentTask->graph(), nodeId, true, true))
            onTerminalsChanged(nodeId);
    }
    else if (addOutputAct && chosen == addOutputAct)
    {
        if (createBlockTerminal(this, m_currentTask->graph(), nodeId, false, true))
            onTerminalsChanged(nodeId);
    }
    else if (manageAct && chosen == manageAct)
    {
        // 终端管理：显示/隐藏、改显示名、改类型、绑定、删除（用户自定义终端）
        TaskGraph& graph = m_currentTask->graph();
        QDialog dlg(this);
        dlg.setWindowTitle(QString::fromUtf8("管理终端 - %1").arg(node->title.isEmpty() ? nodeId : node->title));
        dlg.resize(720, 380);

        auto* lay = new QVBoxLayout(&dlg);
        auto* table = new QTableWidget(&dlg);
        table->setColumnCount(4);
        table->setHorizontalHeaderLabels({ QString::fromUtf8("名称"), QString::fromUtf8("方向"),
                                           QString::fromUtf8("类型"), QString::fromUtf8("来源/绑定") });
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
        lay->addWidget(table, 1);

        auto* btns = new QHBoxLayout();
        auto* visBtn = new QPushButton(QString::fromUtf8("显示/隐藏"), &dlg);
        auto* renameBtn = new QPushButton(QString::fromUtf8("改显示名"), &dlg);
        auto* typeBtn = new QPushButton(QString::fromUtf8("改类型"), &dlg);
        auto* bindBtn = new QPushButton(QString::fromUtf8("绑定..."), &dlg);
        auto* delBtn = new QPushButton(QString::fromUtf8("删除"), &dlg);
        btns->addWidget(visBtn);
        btns->addWidget(renameBtn);
        btns->addWidget(typeBtn);
        btns->addWidget(bindBtn);
        btns->addWidget(delBtn);
        btns->addStretch(1);
        lay->addLayout(btns);

        // 表格重建：列出全部终端（含隐藏），隐藏项置灰
        std::function<void()> reload;
        reload = [&]() {
            GraphNodeData* cur = graph.findNode(nodeId);
            if (!cur)
            {
                table->setRowCount(0);
                return;
            }
            const std::vector<PortInfo> all = collectAllPorts(*cur);
            table->setRowCount(static_cast<int>(all.size()));
            for (int row = 0; row < static_cast<int>(all.size()); ++row)
            {
                const PortInfo& p = all[row];
                auto* nameItem = new QTableWidgetItem(QString::fromStdString(
                    p.label.empty() ? p.name : p.label));
                nameItem->setData(Qt::UserRole, QString::fromStdString(p.name));
                nameItem->setData(Qt::UserRole + 1, QString::fromStdString(p.owner));
                nameItem->setData(Qt::UserRole + 2, p.visible);
                if (!p.visible)
                {
                    QFont f = nameItem->font();
                    f.setStrikeOut(true);
                    nameItem->setFont(f);
                }
                table->setItem(row, 0, nameItem);
                table->setItem(row, 1, new QTableWidgetItem(p.isInput ? QString::fromUtf8("输入")
                                                                       : QString::fromUtf8("输出")));
                table->setItem(row, 2, new QTableWidgetItem(pinTypeLabel(static_cast<PinType>(p.type))));

                QString src = p.owner == "block" ? QString::fromUtf8("用户自定义")
                                                 : QString::fromUtf8("自动推导");
                if (p.owner == "block")
                {
                    for (const ExtraTerminal& e : cur->portConfig.extraTerminals)
                        if (e.name == QString::fromStdString(p.name) && !e.bindingNodeId.isEmpty())
                        {
                            const GraphNodeData* bn = cur->subGraph
                                                          ? cur->subGraph->findNode(e.bindingNodeId)
                                                          : nullptr;
                            const QString bt = bn && !bn->title.isEmpty() ? bn->title : e.bindingNodeId;
                            src += QString::fromUtf8(" · 绑定 %1.%2").arg(bt, e.bindingPin);
                            break;
                        }
                }
                table->setItem(row, 3, new QTableWidgetItem(src));
            }
        };
        reload();

        auto selectedKey = [&]() -> QPair<QString, bool> {
            const int row = table->currentRow();
            const QTableWidgetItem* it = row >= 0 ? table->item(row, 0) : nullptr;
            if (!it)
                return qMakePair(QString(), false);
            return qMakePair(it->data(Qt::UserRole).toString(),
                             it->data(Qt::UserRole + 1).toString() == "block");
        };
        auto applyOp = [&](const TerminalOp& op) {
            NodeTerminalStore store(graph, nodeId.toStdString());
            std::string why;
            if (!store.apply(op, &why))
                QMessageBox::warning(&dlg, QString::fromUtf8("终端"),
                                     QString::fromUtf8("操作失败：%1").arg(QString::fromStdString(why)));
            reload();
        };

        connect(visBtn, &QPushButton::clicked, &dlg, [&]() {
            const QPair<QString, bool> sel = selectedKey();
            if (sel.first.isEmpty())
                return;
            // 取当前可见状态取反
            GraphNodeData* cur = graph.findNode(nodeId);
            bool visible = true;
            if (cur)
                for (const PortInfo& p : collectAllPorts(*cur))
                    if (QString::fromStdString(p.name) == sel.first)
                        visible = p.visible;
            TerminalOp op;
            op.kind = visible ? TerminalOpKind::Hide : TerminalOpKind::Show;
            op.id = sel.first.toStdString();
            op.name = sel.first.toStdString();
            applyOp(op);
        });
        connect(renameBtn, &QPushButton::clicked, &dlg, [&]() {
            const QPair<QString, bool> sel = selectedKey();
            if (sel.first.isEmpty())
                return;
            bool ok = false;
            const QString label = QInputDialog::getText(&dlg, QString::fromUtf8("改显示名"),
                QString::fromUtf8("显示名（终端名 %1 不变）：").arg(sel.first), QLineEdit::Normal,
                QString(), &ok);
            if (!ok)
                return;
            TerminalOp op;
            op.kind = TerminalOpKind::Rename;
            op.id = sel.first.toStdString();
            op.name = sel.first.toStdString();
            op.text = label.trimmed().toStdString();
            applyOp(op);
        });
        connect(typeBtn, &QPushButton::clicked, &dlg, [&]() {
            const QPair<QString, bool> sel = selectedKey();
            if (sel.first.isEmpty())
                return;
            if (!sel.second)
            {
                QMessageBox::information(&dlg, QString::fromUtf8("改类型"),
                                         QString::fromUtf8("自动推导的终端类型由子图决定，不能改。"));
                return;
            }
            const QStringList types = { QStringLiteral("Image"), QStringLiteral("PointCloud"),
                                        QStringLiteral("Plane"), QStringLiteral("Bool"),
                                        QStringLiteral("Int"), QStringLiteral("Double"),
                                        QStringLiteral("String"), QStringLiteral("Any") };
            bool ok = false;
            const QString t = QInputDialog::getItem(&dlg, QString::fromUtf8("改类型"),
                                                    QString::fromUtf8("终端类型："), types, 0, false, &ok);
            if (!ok)
                return;
            TerminalOp op;
            op.kind = TerminalOpKind::SetType;
            op.id = sel.first.toStdString();
            op.name = sel.first.toStdString();
            op.type = types.indexOf(t);
            applyOp(op);
        });
        connect(bindBtn, &QPushButton::clicked, &dlg, [&]() {
            const QPair<QString, bool> sel = selectedKey();
            if (sel.first.isEmpty())
                return;
            if (!sel.second)
            {
                QMessageBox::information(&dlg, QString::fromUtf8("绑定"),
                                         QString::fromUtf8("只有用户自定义终端可以绑定到子图终端。"));
                return;
            }
            GraphNodeData* cur = graph.findNode(nodeId);
            if (!cur || !cur->subGraph)
                return;
            const QVector<QPair<QString, QString>> cand = bindingCandidates(*cur->subGraph);
            if (cand.isEmpty())
            {
                QMessageBox::information(&dlg, QString::fromUtf8("绑定"),
                                         QString::fromUtf8("子图里还没有可绑定的终端。"));
                return;
            }
            QStringList labels;
            labels << QString::fromUtf8("（不绑定）");
            for (const auto& c : cand)
                labels << c.second;
            bool ok = false;
            const QString pick = QInputDialog::getItem(&dlg, QString::fromUtf8("绑定"),
                                                       QString::fromUtf8("绑定到子图终端："), labels, 0, false, &ok);
            if (!ok)
                return;
            QString bNode, bPin;
            if (labels.indexOf(pick) > 0)
            {
                const QString key = cand.at(labels.indexOf(pick) - 1).first;
                splitBindingKey(key, &bNode, &bPin);
            }
            for (ExtraTerminal& e : cur->portConfig.extraTerminals)
                if (e.name == sel.first)
                {
                    e.bindingNodeId = bNode;
                    e.bindingPin = bPin;
                    break;
                }
            reload();
        });
        connect(delBtn, &QPushButton::clicked, &dlg, [&]() {
            const QPair<QString, bool> sel = selectedKey();
            if (sel.first.isEmpty())
                return;
            TerminalOp op;
            op.kind = TerminalOpKind::Remove;
            op.id = sel.first.toStdString();
            op.name = sel.first.toStdString();
            applyOp(op);
        });

        dlg.exec();
        onTerminalsChanged(nodeId);
    }
    else if (resetAct && chosen == resetAct)
    {
        NodeTerminalStore store(m_currentTask->graph(), nodeId.toStdString());
        TerminalOp op;
        op.kind = TerminalOpKind::Reset;
        store.apply(op, nullptr);
        onTerminalsChanged(nodeId);
    }
}

void VisionFrame::onNodeEditRequested(const QString& nodeId)
{
    if (!m_currentTask)
        return;
    GraphNodeData* node = m_currentTask->graph().findNode(nodeId);
    if (!node)
        return;

    // ToolBlock 容器：双击进入子图编辑（容器没有 tool，必须放在下面的 tool 判空之前）
    if (node->subGraph)
    {
        ToolBlockEditorDialog dlg(node->subGraph.get(), node->title, this);
        dlg.exec();
        if (dlg.changed())
            m_editorScene->refreshNodePins(nodeId); // 容器的对外终端可能变了
        return;
    }

    if (!node->tool)
        return;

    // 入口优先级（VisionMaster 范式）：参数面板 > 主视图 ROI 编辑。
    // 所有工具都在面板里调参、执行、看结果；只有「没有面板」的工具才退回主视图 ROI 编辑。
    m_multiDisplay->exitRoiEdit();

    // ---- 界面与执行分离 ----
    // 面板操作的是一份「参数副本」，不是执行线程手上的实例。
    // 关闭对话框后再整体替换 node->tool；执行线程持着旧的 shared_ptr 跑完本轮，无竞争。
    FrameToolBase* editCopy = ToolFactory::instance().create(node->toolTypeId.toStdString());
    if (!editCopy)
        return;
    editCopy->LoadParamsFromJson(node->tool->SaveParamsToJson());

    IFrameToolEditor* editor =
        ToolEditorFactory::instance().create(node->toolTypeId, editCopy);
    if (!editor)
    {
        delete editCopy; // 没有面板的工具走主视图 ROI 编辑，副本没用上
        return;
    }
    {
        QWidget* w = editor->widget();
        if (w)
        {
            // v4：把「能取上游图、能用当前参数执行一次」的服务交给面板。
            // host 与对话框同生命周期（栈上对象，exec() 返回后失效）。
            EditorToolHost host(m_currentTask, nodeId, editCopy);
            // 终端集合变更：面板/终端树改完立刻同步蓝图引脚、失效连线与显示下拉
            host.setTerminalsChangedCallback([this](const std::string& changedId) {
                onTerminalsChanged(QString::fromStdString(changedId));
            });
            editor->setHost(&host);

            QDialog dlg(this);
            dlg.setWindowTitle(node->title);
            if (const ToolEntry* entry = ToolFactory::instance().find(node->toolTypeId.toStdString()))
                dlg.setWindowIcon(ToolIcons::icon(QString::fromStdString(entry->icon), 24));
            // 对话框尺寸/位置记忆（UiPrefs，随工程 ui.toolDialogs 保存）
            const QJsonObject savedDlg = UiPrefs::current().toolDialog(node->toolTypeId);
            dlg.resize(savedDlg.contains("w") ? qMax(480, savedDlg.value("w").toInt())
                                              : 980,
                       savedDlg.contains("h") ? qMax(360, savedDlg.value("h").toInt())
                                              : 720);
            if (savedDlg.contains("x") && savedDlg.contains("y"))
            {
                const QPoint pos(savedDlg.value("x").toInt(), savedDlg.value("y").toInt());
                // 只在窗口落点仍可见时恢复位置（换显示器后别把对话框丢到屏幕外）
                if (QGuiApplication::screenAt(pos + QPoint(24, 24)))
                    dlg.move(pos);
            }
            auto* lay = new QVBoxLayout(&dlg);
            lay->addWidget(w); // 容器接管控件（编辑器即控件，随对话框销毁）
            auto* closeBtn = new QPushButton(QString::fromUtf8("关闭"), &dlg);
            lay->addWidget(closeBtn);
            connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
            dlg.exec();

            // 记住对话框尺寸/位置（下次打开同一工具回到原位）
            UiPrefs::current().setToolDialog(node->toolTypeId, dlg.frameGeometry());

            // 试运行记录：关闭/确定 → 提交为 LastRun；取消（Esc/关窗）→ 回滚到进入前快照
            if (dlg.result() == QDialog::Accepted)
                host.commitRecords();
            else
                host.restoreRecords();

            // 把编辑副本换成节点上的实例（原子替换，执行线程手上那份继续用到本轮结束）
            m_currentTask->replaceTool(nodeId, std::shared_ptr<FrameToolBase>(editCopy));

            // 编辑器里改过「终端数量」→ 工具的终端集合变了，重建节点终端并清理失效连线。
            // 运行中不重建（会动图结构），停止后再生效。
            if (editor->takePortsChanged())
            {
                if (m_running)
                    VFL_WARN("app") << "终端数量已改，停止运行后生效";
                else
                    m_editorScene->refreshNodePins(nodeId);
            }
            return;
        }
    }

    // 无参数面板但支持 ROI 的工具（历史插件）：双击进入/退出主视图 ROI 编辑。
    FRect roiProbe;
    if (!node->tool->getRoiRect(&roiProbe))
    {
        QMessageBox::information(this, QString::fromUtf8("参数"),
            QString::fromUtf8("该工具无参数界面（或未安装界面程序集）。"));
        return;
    }

    if (m_multiDisplay->isRoiEditing(node->tool.get()))
    {
        m_multiDisplay->exitRoiEdit();
        return;
    }

    // 取工具声明的第一个图像输入终端，不硬编码终端名
    QString inPin;
    {
        std::vector<FTerminal> ports;
        node->tool->GetTerminals(ports);
        for (const auto& p : ports)
            if (p.isInput && p.type == PinType::Image)
            {
                inPin = QString::fromStdString(p.name);
                break;
            }
    }
    if (inPin.isEmpty())
    {
        QMessageBox::information(this, QString::fromUtf8("ROI 编辑"),
            QString::fromUtf8("该工具未声明图像输入终端，无法在原图上编辑 ROI。"));
        return;
    }
    if (!m_multiDisplay->showNodeInput(nodeId, inPin))
    {
        QMessageBox::information(this, QString::fromUtf8("ROI 编辑"),
            QString::fromUtf8("请先将该工具的图像输入终端（%1）连接到上游图像输出。").arg(inPin));
        return;
    }
    if (!m_multiDisplay->enterRoiEdit(node->tool.get()))
    {
        QMessageBox::information(this, QString::fromUtf8("ROI 编辑"),
            QString::fromUtf8("请先运行块，待输入图像显示后再编辑 ROI。"));
        return;
    }
}

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "psapi.lib")
#endif

static unsigned long long currentProcessRssBytes()
{
    PROCESS_MEMORY_COUNTERS pmc{};
    return GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) ? pmc.WorkingSetSize : 0;
}
#else
#include <unistd.h>

// Linux：/proc/self/statm 第二个字段为常驻内存页数
static unsigned long long currentProcessRssBytes()
{
    long rssPages = 0;
    FILE* f = fopen("/proc/self/statm", "r");
    if (f)
    {
        if (fscanf(f, "%*lu %lu", &rssPages) != 1)
            rssPages = 0;
        fclose(f);
    }
    return (unsigned long long)rssPages * (unsigned long long)sysconf(_SC_PAGESIZE);
}
#endif

void VisionFrame::onDiagTick()
{
    const unsigned long long rssMB = currentProcessRssBytes() / (1024ULL * 1024ULL);
    VFL_INFO("diag") << "workingSet=" << rssMB
                     << "MB, liveTools=" << FrameToolBase::liveToolCount();
}

void VisionFrame::onHighlightTick()
{
    bool running = false;
    for (const TaskItem* t : allTasks()) {
        if (t->isRunning()) { running = true; break; }
    }
    if (running != m_running) {
        m_running = running;
        applyMode(!running);
    }

    // Record 体系：把执行线程产出的记录快照 drain 进 RecordStore（只在 GUI 线程写库）
    drainPendingRecords();

    if (!m_currentTask)
        return;
    m_editorScene->applyRunStates(m_currentTask->nodeRunStates());
}

void VisionFrame::drainPendingRecords()
{
    for (TaskItem* t : allTasks())
    {
        if (!t)
            continue;
        const QHash<QString, PendingNodeRecord> patches = t->takePendingRecords();
        for (auto it = patches.constBegin(); it != patches.constEnd(); ++it)
        {
            const PendingNodeRecord& p = it.value();

            std::vector<RecordInput> ins;
            ins.reserve(p.inputs.size());
            for (const PendingRecordInput& pi : p.inputs)
            {
                RecordInput ri;
                ri.terminalId = pi.name.toStdString();
                ri.name = pi.name.toStdString();
                ri.type = static_cast<PinType>(pi.type);
                ri.value = pi.value;
                // 上游记录指针（不深拷）：按上游节点 id + 终端名在库里找
                if (!pi.fromNodeId.isEmpty())
                    ri.src = RecordStore::instance().terminalRecord(pi.fromNodeId.toStdString(),
                                                                    pi.fromPin.toStdString());
                ins.push_back(ri);
            }

            std::vector<RecordOutput> outs;
            outs.reserve(p.outputs.size());
            for (const PendingRecordOutput& po : p.outputs)
            {
                RecordOutput ro;
                ro.name = po.name.toStdString();
                ro.type = static_cast<PinType>(po.type);
                ro.value = po.value;
                outs.push_back(ro);
            }

            // 工具的 outputByReference：按本轮快照里的标记复现
            const std::function<bool(const std::string&)> byRef =
                [&p](const std::string& pin) -> bool {
                    for (const PendingRecordOutput& po : p.outputs)
                        if (po.byRef && po.name.toStdString() == pin)
                            return true;
                    return false;
                };

            RecordStore::instance().nodeRan(p.nodeId.toStdString(), p.title.toStdString(),
                                            ins, outs, byRef, /*preview*/false);
        }
    }
}

void VisionFrame::onNewProject()
{
    TaskController::instance().StopAllTasks();
    TaskController::instance().ClearAllTasks();
    applyMode(true);
    RecordStore::instance().clear(); // 记录随工程切换整体清空
    if (m_multiDisplay)
        m_multiDisplay->clearTaskCache(); // 任务已删除：清掉显示区缓存的 TaskItem*

    // 新建工程：会话偏好恢复默认，显示区回到 1 窗 1 列（架构 §3.4）
    UiPrefs::current().reset();
    VtkCloudView::applyDisplayPrefs(UiPrefs::current().cloudDefaults());
    if (m_multiDisplay)
        m_multiDisplay->restore(QJsonObject());

    addTaskInternal(uniqueTaskName(QStringLiteral("Block")));
    m_projectFilePath.clear();
    ProjectConfig::instance().setProjectName(QString());
#ifdef VF_HAS_COMM
    // 新建工程不带任何通信通道（链路先断开，避免残留连接指向已删工程）
    GlobalConfig::instance().comm().clearChannels();
#endif
    refreshTaskCombo();
    updateWindowTitle();
}

void VisionFrame::onOpenProject()
{
    const QString p = QFileDialog::getOpenFileName(this,
        QString::fromUtf8("打开项目"), QString(), QString::fromUtf8("VisionFrame 项目 (*.vfProj)"));
    if (p.isEmpty())
        return;

    openProjectFile(p);
}

void VisionFrame::startAllBlocks()
{
    if (!m_running)
        onRunToggle();
}

bool VisionFrame::openProjectFile(const QString& path)
{
    if (path.isEmpty())
        return false;

    TaskController::instance().StopAllTasks();
    applyMode(true);
    m_editorScene->setGraph(nullptr);
    RecordStore::instance().clear(); // 记录随工程切换整体清空
    // loadProject 会 delete 旧任务；先清掉显示区缓存的 TaskItem*（否则恢复卡片时会用悬空指针）
    if (m_multiDisplay)
        m_multiDisplay->clearTaskCache();

    if (!ProjectConfig::instance().loadProject(path))
        return false;

    // 打开工程的界面恢复顺序（架构 §3.4）：
    //   ① 先布局：会话偏好（新画布取当前工程值）+ 显示卡片（列数/绑定/相机）
    //   ② 后窗口：主窗口 geometry/state + 工具对话框尺寸位置
    const QJsonObject uiState = ProjectConfig::instance().uiState();
    UiPrefs::current().fromJson(uiState);
    if (m_multiDisplay)
        m_multiDisplay->restore(uiState.value("displays").toObject()); // 空 → 1 窗 1 列
    applyUiState(uiState);

    m_projectFilePath = path;
    ProjectConfig::instance().setProjectName(QFileInfo(path).completeBaseName());
    refreshTaskCombo();
    updateWindowTitle();

    // 打开工程后把蓝图缩放到可见全部节点，避免节点落在视口外看不到
    if (m_editorScene && ui->m_editorView)
    {
        const QRectF bounds = m_editorScene->itemsBoundingRect().adjusted(-40, -40, 40, 40);
        if (!bounds.isEmpty())
            ui->m_editorView->fitInView(bounds, Qt::KeepAspectRatio);
    }
    return true;
}

QJsonObject VisionFrame::collectUiState() const
{
    // ui v2（架构 §3.1）：主窗口 + 多显示卡片布局 + 点云默认偏好 + 工具对话框尺寸位置
    QJsonObject ui;
    ui["version"] = 2;

    QJsonObject mw;
    mw["geometry"] = QString::fromLatin1(saveGeometry().toBase64());
    mw["state"] = QString::fromLatin1(saveState().toBase64());
    ui["mainWindow"] = mw;
    // 兼容字段：老版本宿主/人工排查仍可读（v2 读取以 mainWindow 为准）
    ui["windowGeometry"] = mw.value("geometry");
    ui["windowState"] = mw.value("state");

    if (m_multiDisplay)
        ui["displays"] = m_multiDisplay->serialize();

    const QJsonObject prefs = UiPrefs::current().toJson();
    ui["pointCloudDefaults"] = prefs.value("pointCloudDefaults");
    if (prefs.contains("toolDialogs"))
        ui["toolDialogs"] = prefs.value("toolDialogs");
    // 兼容字段：旧版只认 ui.pointCloud
    ui["pointCloud"] = prefs.value("pointCloudDefaults");
    return ui;
}

void VisionFrame::applyUiState(const QJsonObject& ui)
{
    if (ui.isEmpty())
        return;

    // 主窗口：v2 读 mainWindow{geometry,state}；旧工程回落 windowGeometry/windowState
    const QJsonObject mw = ui.value("mainWindow").toObject();
    QByteArray geo = QByteArray::fromBase64(mw.value("geometry").toString().toLatin1());
    if (geo.isEmpty())
        geo = QByteArray::fromBase64(ui.value("windowGeometry").toString().toLatin1());
    if (!geo.isEmpty())
        restoreGeometry(geo);
    QByteArray state = QByteArray::fromBase64(mw.value("state").toString().toLatin1());
    if (state.isEmpty())
        state = QByteArray::fromBase64(ui.value("windowState").toString().toLatin1());
    if (!state.isEmpty())
        restoreState(state);

    // 点云默认偏好：v2 读 pointCloudDefaults，旧工程回落 pointCloud；
    // 同时合并 toolDialogs（UiPrefs 内部处理），然后广播给已有画布。
    UiPrefs::current().fromJson(ui);
    VtkCloudView::applyDisplayPrefs(UiPrefs::current().cloudDefaults());
}

void VisionFrame::onSaveProject()
{
    QString p = m_projectFilePath;
    if (p.isEmpty())
        p = QFileDialog::getSaveFileName(this,
            QString::fromUtf8("保存项目"), QString(), QString::fromUtf8("VisionFrame 项目 (*.vfProj)"));
    if (p.isEmpty())
        return;

    // 保存前采集当前界面设置（窗口布局/停靠面板 + 3D 显示偏好）随工程写入
    ProjectConfig::instance().setUiState(collectUiState());
    if (ProjectConfig::instance().saveProject(p)) {
        m_projectFilePath = p;
        ProjectConfig::instance().setProjectName(QFileInfo(p).completeBaseName());
        updateWindowTitle();
    }
}