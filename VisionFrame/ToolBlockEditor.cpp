#include "ToolBlockEditor.h"
#include "ui_ToolBlockEditor.h"

#include "Graph/TaskGraph.h"
#include "NodeEditor/NodeEditorScene.h"
#include "NodeEditor/NodeEditorView.h"
#include "Graph/ToolBlock.h"
#include "NodeEditor/EditorToolHost.h"
#include "NodeEditor/ToolIcons.h"
#include "ToolEditorFactory.h"
#include "ToolFactory.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QDialog>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

ToolBlockEditorDialog::ToolBlockEditorDialog(TaskGraph* subGraph, const QString& blockTitle, QWidget* parent)
    : QDialog(parent)
    , ui(new Ui::ToolBlockEditorDialog)
    , m_graph(subGraph)
{
    ui->setupUi(this);
    setWindowTitle(QString::fromUtf8("编辑容器：%1").arg(blockTitle));

    // 蓝图
    m_scene = new NodeEditorScene(this);
    ui->m_view->setScene(m_scene);
    m_scene->setGraph(m_graph);
    m_scene->rebuild();

    connect(m_scene, &NodeEditorScene::graphChanged, this, [this]() { m_changed = true; });
    connect(ui->m_delBtn, &QPushButton::clicked, m_scene, &NodeEditorScene::deleteSelection);
    connect(ui->m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    connect(ui->m_addBtn, &QPushButton::clicked, this, [this]() {
        showAddMenu(ui->m_addBtn->mapToGlobal(QPoint(0, ui->m_addBtn->height())));
    });

    // 子图里的节点双击：容器递归进入（支持任意嵌套），工具打开参数面板
    connect(m_scene, &NodeEditorScene::nodeEditRequested, this, [this](const QString& nodeId) {
        if (!m_graph)
            return;
        GraphNodeData* n = m_graph->findNode(nodeId);
        if (!n)
            return;

        if (n->subGraph)
        {
            // 嵌套容器：再开一层编辑器
            ToolBlockEditorDialog sub(n->subGraph.get(), n->title, this);
            sub.exec();
            if (sub.changed())
            {
                m_changed = true;
                m_scene->refreshNodePins(nodeId);
            }
            return;
        }

        if (!n->tool)
            return;

        // 子图里的工具：用参数副本编辑，关闭后替换实例
        FrameToolBase* copy = ToolFactory::instance().create(n->toolTypeId.toStdString());
        if (!copy)
            return;
        copy->LoadParamsFromJson(n->tool->SaveParamsToJson());

        IFrameToolEditor* editor = ToolEditorFactory::instance().create(n->toolTypeId, copy);
        if (!editor)
        {
            delete copy;
            return;
        }

        // 子图节点不属于任何 TaskItem，host 的任务上下文为空：
        // 面板可以改参数，但「执行」不可用（试运行需要块级上下文）
        EditorToolHost host(nullptr, nodeId, copy, [this, nodeId]() {
            m_changed = true;
            m_scene->refreshNodePins(nodeId);
        });
        editor->setHost(&host);

        QDialog dlg(this);
        if (const ToolEntry* entry = ToolFactory::instance().find(n->toolTypeId.toStdString()))
            dlg.setWindowIcon(ToolIcons::icon(QString::fromStdString(entry->icon), 24));
        dlg.setWindowTitle(n->title.isEmpty() ? n->toolTypeId : n->title);
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(editor->widget());
        auto* closeBtn = new QPushButton(QString::fromUtf8("关闭"), &dlg);
        auto* btnRow = new QHBoxLayout;
        btnRow->addStretch(1);
        btnRow->addWidget(closeBtn);
        lay->addLayout(btnRow);
        QObject::connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
        dlg.resize(980, 720);
        dlg.exec();

        n->tool = std::shared_ptr<FrameToolBase>(copy);
        m_changed = true;
        if (editor->takePortsChanged())
            m_scene->refreshNodePins(nodeId);
    });

    // 场景空白处右键也能加
    connect(m_scene, &NodeEditorScene::blankContextMenuRequested, this,
        [this](const QPoint& screenPos, const QPointF&) { showAddMenu(screenPos); });
}

ToolBlockEditorDialog::~ToolBlockEditorDialog()
{
    delete ui;
}

void ToolBlockEditorDialog::showEvent(QShowEvent* e)
{
    QDialog::showEvent(e);

    // 构造期视口尺寸还没确定，fitInView 算出来不准；等窗口真正显示后再做一次
    if (!m_fitted)
    {
        m_fitted = true;
        QTimer::singleShot(0, this, [this]() { fitToContent(); });
    }
}

void ToolBlockEditorDialog::fitToContent()
{
    if (!ui->m_view || !m_scene)
        return;

    QRectF r = m_scene->itemsBoundingRect();
    if (r.isEmpty())
    {
        // 空子图：回到原点
        ui->m_view->resetTransform();
        ui->m_view->centerOn(0, 0);
        return;
    }

    r.adjust(-60, -60, 60, 60);
    ui->m_view->fitInView(r, Qt::KeepAspectRatio);

    // 节点很少时别放大到夸张的比例，保持 1:1 看着舒服
    if (ui->m_view->transform().m11() > 1.2)
    {
        ui->m_view->resetTransform();
        ui->m_view->centerOn(r.center());
    }
}

void ToolBlockEditorDialog::showAddMenu(const QPoint& globalPos)
{
    QMenu menu(this);

    // 按分类分组的工具列表
    const std::vector<std::string> cats = ToolFactory::instance().categories();
    for (const std::string& catStd : cats)
    {
        QMenu* sub = menu.addMenu(QString::fromStdString(catStd));
        for (const ToolEntry& e : ToolFactory::instance().tools())
        {
            if (e.category != catStd)
                continue;
            QAction* act = sub->addAction(QString::fromStdString(e.displayName));
            const QString typeId = QString::fromStdString(e.typeId);
            connect(act, &QAction::triggered, this, [this, typeId]() { addNode(typeId); });
        }
    }

    menu.addSeparator();
    QAction* boxAct = menu.addAction(QString::fromUtf8("ToolBlock 容器"));
    connect(boxAct, &QAction::triggered, this, [this]() { addNode(QString::fromUtf8(kToolBlockTypeId)); });

    menu.exec(globalPos);
}

void ToolBlockEditorDialog::addNode(const QString& typeId)
{
    if (!m_scene || !m_graph)
        return;

    // 放在视野中心附近，避免全叠在一起
    const QPointF center = ui->m_view ? ui->m_view->mapToScene(ui->m_view->viewport()->rect().center())
                                  : QPointF(80, 80);
    const double jitter = (m_graph->nodes.size() % 6) * 24.0;
    const QPointF pos = center + QPointF(jitter, jitter);

    if (typeId == QString::fromUtf8(kToolBlockTypeId))
    {
        // 嵌套容器：直接往子图里加一个空容器节点
        GraphNodeData n;
        n.id = m_graph->newId();
        n.toolTypeId = typeId;
        n.title = QStringLiteral("ToolBlock");
        n.pos = pos;
        n.subGraph = std::make_shared<TaskGraph>();
        normalizePortConfig(n);
        m_graph->nodes.append(n);
        m_scene->rebuild();
        m_changed = true;
        return;
    }

    m_scene->addNode(typeId, pos);
    m_changed = true;
}
