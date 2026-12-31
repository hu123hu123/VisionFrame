#include "BlockTerminalPanel.h"
#include "ui_BlockTerminalPanel.h"

#include "Graph/TaskGraph.h"
#include "Graph/ToolBlock.h"
#include "TaskItem.h"

#include <QColor>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <any>
#include <opencv2/core.hpp>
#include "PointCloud.h"

namespace {

QString typeName(PinType t)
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

QColor typeColor(PinType t)
{
    switch (t)
    {
    case PinType::Image:  return QColor(0x4d, 0xb8, 0x4d);
    case PinType::Bool:   return QColor(0xd9, 0x4b, 0x4b);
    case PinType::Int:    return QColor(0x4b, 0xc6, 0xd9);
    case PinType::Double: return QColor(0x4b, 0x7b, 0xd9);
    case PinType::String: return QColor(0xe0, 0xa7, 0x00);
    case PinType::PointCloud: return QColor(0x9b, 0x59, 0xb6);
    case PinType::Plane:      return QColor(0x2f, 0x9e, 0x8f);
    case PinType::RangeImage: return QColor(0xc9, 0x7a, 0x3d);
    case PinType::Any:
    default:              return QColor(0x99, 0x99, 0x99);
    }
}

QString formatValue(const NodeData& data)
{
    if (const auto* c = std::any_cast<FPointCloudPtr>(&data))
        return (!c || !*c || (*c)->empty()) ? QString::fromUtf8("空点云")
                                            : QString::fromUtf8("%1 点").arg(qulonglong((*c)->size()));
    if (const auto* m = std::any_cast<cv::Mat>(&data))
        return m->empty() ? QString::fromUtf8("空图像")
                          : QString::fromUtf8("%1×%2 · %3ch").arg(m->cols).arg(m->rows).arg(m->channels());
    if (const auto* d = std::any_cast<double>(&data))
        return QString::number(*d, 'f', 4);
    if (const auto* i = std::any_cast<int>(&data))
        return QString::number(*i);
    if (const auto* b = std::any_cast<bool>(&data))
        return *b ? QStringLiteral("true") : QStringLiteral("false");
    if (const auto* s = std::any_cast<std::string>(&data))
        return QString::fromStdString(*s);
    return QStringLiteral("—");
}

} // namespace

BlockTerminalPanel::BlockTerminalPanel(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::BlockTerminalPanel)
{
    ui->setupUi(this);

    QHeaderView* header = ui->m_table->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(3, QHeaderView::Stretch);
}

BlockTerminalPanel::~BlockTerminalPanel()
{
    delete ui;
}

void BlockTerminalPanel::setBlock(TaskItem* block)
{
    m_block = block;
    refresh();
}

void BlockTerminalPanel::refresh()
{
    if (!m_block)
    {
        ui->m_table->setRowCount(0);
        ui->m_hint->setText(QString::fromUtf8("没有选中的块"));
        return;
    }

    const TaskGraph& graph = m_block->graph();
    const auto bindings = graphPortBindings(graph);
    const auto terminals = graphTerminals(graph);

    ui->m_table->setRowCount(static_cast<int>(bindings.size()));

    int outputs = 0;
    for (int row = 0; row < static_cast<int>(bindings.size()); ++row)
    {
        const BlockPortBinding& b = bindings[row];

        // 按终端名找到它的类型定义
        PinType type = PinType::Any;
        for (const FTerminal& t : terminals)
            if (t.name == b.terminalName)
            {
                type = t.type;
                break;
            }

        auto* nameItem = new QTableWidgetItem(QString::fromStdString(b.terminalName));
        nameItem->setToolTip(QString::fromUtf8("%1.%2")
                                 .arg(b.nodeId, b.pinName));
        ui->m_table->setItem(row, 0, nameItem);

        auto* typeItem = new QTableWidgetItem(typeName(type));
        typeItem->setForeground(typeColor(type));
        ui->m_table->setItem(row, 1, typeItem);

        ui->m_table->setItem(row, 2, new QTableWidgetItem(b.isInput ? QString::fromUtf8("输入")
                                                                 : QString::fromUtf8("输出")));

        QString text;
        bool hasValue = false;
        if (b.isInput)
        {
            text = QString::fromUtf8("（待外部输入）");
        }
        else
        {
            ++outputs;
            // 从该节点的输出缓存里取值（内部已加锁）
            std::map<std::string, NodeData> outs;
            m_block->snapshotNodeOutputs(b.nodeId, outs);
            auto it = outs.find(b.pinName.toStdString());
            if (it != outs.end())
            {
                text = formatValue(it->second);
                hasValue = true;
            }
            else
            {
                text = QString::fromUtf8("（尚未运行）");
            }
        }

        auto* valueItem = new QTableWidgetItem(text);
        valueItem->setForeground(hasValue ? QColor(0x1f, 0x7a, 0x3d) : QColor(0x90, 0x90, 0x90));
        ui->m_table->setItem(row, 3, valueItem);
    }

    ui->m_hint->setText(QString::fromUtf8("块「%1」：%2 个对外终端（%3 个输出）")
                        .arg(m_block->taskName())
                        .arg(bindings.size())
                        .arg(outputs));
}
