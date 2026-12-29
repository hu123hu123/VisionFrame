#include "TerminalPicker.h"
#include "ui_TerminalPicker.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {

// 与蓝图引脚、终端页保持一致的配色
QColor typeColor(int type)
{
    switch (static_cast<PinType>(type))
    {
    case PinType::Image:  return QColor(0x4d, 0xb8, 0x4d);
    case PinType::Bool:   return QColor(0xd9, 0x4b, 0x4b);
    case PinType::Int:    return QColor(0x4b, 0xc6, 0xd9);
    case PinType::Double: return QColor(0x4b, 0x7b, 0xd9);
    case PinType::String: return QColor(0xe0, 0xa7, 0x00);
    case PinType::PointCloud: return QColor(0x9b, 0x59, 0xb6);
    case PinType::Plane:      return QColor(0x2f, 0x9e, 0x8f);
    case PinType::Any:
    default:              return QColor(0x99, 0x99, 0x99);
    }
}

QString typeLabel(int type)
{
    switch (static_cast<PinType>(type))
    {
    case PinType::Image:  return QStringLiteral("Image");
    case PinType::Bool:   return QStringLiteral("Bool");
    case PinType::Int:    return QStringLiteral("Int");
    case PinType::Double: return QStringLiteral("Double");
    case PinType::String: return QStringLiteral("String");
    case PinType::PointCloud: return QStringLiteral("PointCloud");
    case PinType::Plane:  return QStringLiteral("Plane");
    case PinType::Any:
    default:              return QStringLiteral("Any");
    }
}

} // namespace

TerminalPicker::TerminalPicker(QWidget* parent, const QString& toolClassName,
                               const std::vector<PortInfo>& all)
    : QDialog(parent)
    , ui(new Ui::TerminalPicker)
    , m_toolClassName(toolClassName)
{
    ui->setupUi(this);

    ui->m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->m_tree->header()->setStretchLastSection(false);
    ui->m_tree->setColumnWidth(0, 220);

    // 根节点 = 工具类名
    auto* root = new QTreeWidgetItem(ui->m_tree, { toolClassName });
    root->setFlags(Qt::ItemIsEnabled);
    QFont f = root->font(0);
    f.setBold(true);
    root->setFont(0, f);

    int available = 0;
    for (const PortInfo& info : all)
    {
        auto* item = new QTreeWidgetItem(root, {
            QString::fromStdString(info.label),
            typeLabel(info.type),
            info.isInput ? QString::fromUtf8("输入") : QString::fromUtf8("输出"),
            info.removed ? QString::fromUtf8("可添加") : QString::fromUtf8("已显示") });

        // 类型用颜色标出来，和节点引脚一致
        item->setForeground(1, typeColor(info.type));

        // VisionPro 风格的全名，如 FormatTool.V2
        const QString fullName = QStringLiteral("%1.%2")
                                     .arg(toolClassName, QString::fromStdString(info.name));
        item->setToolTip(0, info.label != info.name
                                ? QStringLiteral("%1\n原名：%2").arg(fullName, QString::fromStdString(info.name))
                                : fullName);

        if (info.removed)
        {
            item->setData(0, Qt::UserRole, QString::fromStdString(info.name));
            ++available;
        }
        else
        {
            // 已显示的终端：置灰、不可选中。
            // 类型列（1）保留配色，否则整行一片灰，看不出数据类型
            item->setFlags(Qt::NoItemFlags);
            for (int c : { 0, 2, 3 })
                item->setForeground(c, QColor(0xa8, 0xa8, 0xa8));
        }
    }
    root->setExpanded(true);

    if (available == 0)
    {
        auto* none = new QTreeWidgetItem(root, { QString::fromUtf8("（全部终端都已显示）") });
        none->setFlags(Qt::NoItemFlags);
        none->setForeground(0, QColor(0xa8, 0xa8, 0xa8));
    }

    connect(ui->m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->m_addBtn, &QPushButton::clicked, this, [this]() { acceptCurrent(); });
    connect(ui->m_tree, &QTreeWidget::itemDoubleClicked, this,
        [this](QTreeWidgetItem*, int) { acceptCurrent(); });

    // 默认选中第一个可添加项
    for (int i = 0; i < root->childCount(); ++i)
    {
        QTreeWidgetItem* child = root->child(i);
        if (!child->data(0, Qt::UserRole).toString().isEmpty())
        {
            ui->m_tree->setCurrentItem(child);
            break;
        }
    }
}

TerminalPicker::~TerminalPicker()
{
    delete ui;
}

void TerminalPicker::acceptCurrent()
{
    QTreeWidgetItem* item = ui->m_tree->currentItem();
    if (!item)
        return;

    const QString pin = item->data(0, Qt::UserRole).toString();
    if (pin.isEmpty())
        return; // 已显示的项或占位项

    m_picked = pin;
    accept();
}

QString TerminalPicker::pick(QWidget* parent, const QString& toolClassName,
                             const std::vector<PortInfo>& all)
{
    TerminalPicker dlg(parent, toolClassName, all);
    if (dlg.exec() != QDialog::Accepted)
        return QString();
    return dlg.pickedName();
}
