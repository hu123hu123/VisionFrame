#include "ToolPaletteWidget.h"
#include "Graph/ToolBlock.h"
#include "ToolFactory.h"
#include "ToolIcons.h"
#include <QMimeData>
#include <QTreeWidgetItem>

ToolPaletteWidget::ToolPaletteWidget(QWidget* parent)
    : QTreeWidget(parent)
{
    setHeaderHidden(true);
    setDragEnabled(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setUniformRowHeights(true);
    setIconSize(QSize(20, 20));
    reload();
    connect(this, &QTreeWidget::itemDoubleClicked, this, &ToolPaletteWidget::onItemDoubleClicked);
}

void ToolPaletteWidget::reload()
{
    clear();
    const std::vector<std::string> cats = ToolFactory::instance().categories();
    for (const std::string& catStd : cats)
    {
        const QString cat = QString::fromStdString(catStd);
        auto* top = new QTreeWidgetItem(this, { cat });
        top->setFlags(Qt::ItemIsEnabled);
        for (const auto& e : ToolFactory::instance().tools())
        {
            if (e.category != catStd)
                continue;
            const QString dn = QString::fromStdString(e.displayName);
            const QString tid = QString::fromStdString(e.typeId);
            auto* child = new QTreeWidgetItem(top, { dn });
            child->setData(0, Qt::UserRole, tid);
            child->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
            const QIcon ic = ToolIcons::icon(QString::fromStdString(e.icon));
            if (!ic.isNull())
                child->setIcon(0, ic);
            child->setToolTip(0, QStringLiteral("%1  (%2)").arg(dn, tid));
        }
        addTopLevelItem(top);
        top->setExpanded(true);
    }

    // 容器单独一组：ToolBlock 不是工具（不在 ToolFactory 里注册），但要能从工具树拖出来
    auto* boxTop = new QTreeWidgetItem(this, { QString::fromUtf8("容器") });
    boxTop->setFlags(Qt::ItemIsEnabled);
    auto* boxItem = new QTreeWidgetItem(boxTop, { QStringLiteral("ToolBlock") });
    boxItem->setData(0, Qt::UserRole, QString::fromUtf8(kToolBlockTypeId));
    boxItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
    boxItem->setToolTip(0, QString::fromUtf8(
        "ToolBlock 容器：内部是一张子图，双击进入编辑；对外终端由子图自动推导"));
    const QIcon boxIcon = ToolIcons::icon(QStringLiteral("block"));
    if (!boxIcon.isNull())
        boxItem->setIcon(0, boxIcon);
    addTopLevelItem(boxTop);
    boxTop->setExpanded(true);
}

void ToolPaletteWidget::onItemDoubleClicked(QTreeWidgetItem* item, int column)
{
    Q_UNUSED(column);
    if (!item)
        return;
    const QString typeId = item->data(0, Qt::UserRole).toString();
    if (!typeId.isEmpty())
        emit toolActivated(typeId);
}

QMimeData* ToolPaletteWidget::mimeData(const QList<QTreeWidgetItem*> items) const
{
    if (items.isEmpty())
        return nullptr;
    const QString typeId = items.first()->data(0, Qt::UserRole).toString();
    if (typeId.isEmpty())
        return nullptr;
    auto* md = new QMimeData();
    md->setData(QStringLiteral("application/x-vf-tool"), typeId.toUtf8());
    return md;
}