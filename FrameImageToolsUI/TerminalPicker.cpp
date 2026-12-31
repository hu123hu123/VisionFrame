#include "TerminalPicker.h"
#include "ui_TerminalPicker.h"

#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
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
    case PinType::RangeImage: return QColor(0xc9, 0x7a, 0x3d);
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
    case PinType::RangeImage: return QStringLiteral("RangeImage");
    case PinType::Any:
    default:              return QStringLiteral("Any");
    }
}

// 类型分组的固定顺序（与终端页、引脚配色一致）
const int kTypeOrder[] = { static_cast<int>(PinType::Image),
                           static_cast<int>(PinType::PointCloud),
                           static_cast<int>(PinType::Plane),
                           static_cast<int>(PinType::RangeImage),
                           static_cast<int>(PinType::Bool),
                           static_cast<int>(PinType::Int),
                           static_cast<int>(PinType::Double),
                           static_cast<int>(PinType::String),
                           static_cast<int>(PinType::Any) };

} // namespace

TerminalPicker::TerminalPicker(QWidget* parent, const QString& toolClassName,
                               const std::vector<PortInfo>& all, const Options& options)
    : QDialog(parent)
    , ui(new Ui::TerminalPicker)
    , m_toolClassName(toolClassName)
    , m_options(options)
{
    ui->setupUi(this);
    setWindowTitle(options.allowCreate ? QString::fromUtf8("终端") : QString::fromUtf8("添加终端"));

    ui->m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->m_tree->header()->setStretchLastSection(false);
    ui->m_tree->setColumnWidth(0, 240);

    // 根节点 = 工具类名
    auto* root = new QTreeWidgetItem(ui->m_tree, { toolClassName });
    root->setFlags(Qt::ItemIsEnabled);
    QFont f = root->font(0);
    f.setBold(true);
    root->setFont(0, f);

    // ---- 按数据类型分组 ---------------------------------------------------
    int available = 0;
    for (int type : kTypeOrder)
    {
        std::vector<PortInfo> bucket;
        for (const PortInfo& info : all)
            if (info.type == type)
                bucket.push_back(info);
        if (bucket.empty())
            continue;

        auto* group = new QTreeWidgetItem(root, { QStringLiteral("%1 (%2)")
                                                      .arg(typeLabel(type))
                                                      .arg(int(bucket.size())) });
        group->setFlags(Qt::ItemIsEnabled);
        group->setForeground(0, typeColor(type));
        QFont gf = group->font(0);
        gf.setBold(true);
        group->setFont(0, gf);

        for (const PortInfo& info : bucket)
        {
            auto* item = new QTreeWidgetItem(group, {
                QString::fromStdString(info.label.empty() ? info.name : info.label),
                typeLabel(info.type),
                info.isInput ? QString::fromUtf8("输入") : QString::fromUtf8("输出"),
                info.removed || !info.visible ? QString::fromUtf8("可添加") : QString::fromUtf8("已显示") });

            // 类型用颜色标出来，和节点引脚一致
            item->setForeground(1, typeColor(info.type));

            // VisionPro 风格的全名，如 FormatTool.V2
            const QString fullName = QStringLiteral("%1.%2")
                                         .arg(toolClassName, QString::fromStdString(info.name));
            const QString desc = QString::fromStdString(info.description);
            QString tip = info.label != info.name
                              ? QStringLiteral("%1\n原名：%2").arg(fullName, QString::fromStdString(info.name))
                              : fullName;
            if (!desc.isEmpty())
                tip += QStringLiteral("\n%1").arg(desc);
            if (info.owner == "block")
                tip += QString::fromUtf8("\n（用户自定义终端）");
            item->setToolTip(0, tip);

            if (info.removed || !info.visible)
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
        group->setExpanded(true);
    }
    root->setExpanded(true);

    if (available == 0)
    {
        auto* none = new QTreeWidgetItem(root, { QString::fromUtf8("（全部终端都已显示）") });
        none->setFlags(Qt::NoItemFlags);
        none->setForeground(0, QColor(0xa8, 0xa8, 0xa8));
    }

    if (!options.hint.isEmpty())
    {
        auto* hint = new QLabel(options.hint, this);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:#666;"));
        ui->rootLayout->insertWidget(0, hint);
    }

    // ToolBlock：新建自定义终端区
    if (options.allowCreate)
        buildCreateSection();

    connect(ui->m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->m_addBtn, &QPushButton::clicked, this, [this]() { acceptCurrent(); });
    connect(ui->m_tree, &QTreeWidget::itemDoubleClicked, this,
        [this](QTreeWidgetItem*, int) { acceptCurrent(); });

    // 默认选中第一个可添加项
    for (int gi = 0; gi < root->childCount(); ++gi)
    {
        QTreeWidgetItem* group = root->child(gi);
        for (int i = 0; i < group->childCount(); ++i)
        {
            QTreeWidgetItem* child = group->child(i);
            if (!child->data(0, Qt::UserRole).toString().isEmpty())
            {
                ui->m_tree->setCurrentItem(child);
                gi = root->childCount();
                break;
            }
        }
    }
}

TerminalPicker::~TerminalPicker()
{
    delete ui;
}

void TerminalPicker::buildCreateSection()
{
    auto* box = new QGroupBox(QString::fromUtf8("新建终端（ToolBlock 用户自定义）"), this);
    auto* grid = new QGridLayout(box);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);

    m_newName = new QLineEdit(box);
    m_newName->setPlaceholderText(QString::fromUtf8("标识名，如 Width / OutMask（字母、数字、下划线）"));
    grid->addWidget(new QLabel(QString::fromUtf8("名称"), box), 0, 0);
    grid->addWidget(m_newName, 0, 1);

    m_newDir = new QComboBox(box);
    m_newDir->addItem(QString::fromUtf8("输入"), true);
    m_newDir->addItem(QString::fromUtf8("输出"), false);
    m_newDir->setCurrentIndex(m_options.defaultIsInput ? 0 : 1);
    if (m_options.lockDirection)
        m_newDir->setEnabled(false);
    grid->addWidget(new QLabel(QString::fromUtf8("方向"), box), 0, 2);
    grid->addWidget(m_newDir, 0, 3);

    m_newType = new QComboBox(box);
    for (int type : kTypeOrder)
        m_newType->addItem(typeLabel(type), type);
    m_newType->setCurrentIndex(0);
    grid->addWidget(new QLabel(QString::fromUtf8("类型"), box), 1, 0);
    grid->addWidget(m_newType, 1, 1);

    m_newBind = new QComboBox(box);
    m_newBind->addItem(QString::fromUtf8("（不绑定）"), QString());
    for (const auto& b : m_options.bindings)
        m_newBind->addItem(b.second, b.first);
    m_newBind->setEnabled(!m_options.bindings.isEmpty());
    grid->addWidget(new QLabel(QString::fromUtf8("绑定"), box), 1, 2);
    grid->addWidget(m_newBind, 1, 3);

    m_createBtn = new QPushButton(QString::fromUtf8("新建并添加"), box);
    grid->addWidget(m_createBtn, 2, 3);

    m_createHint = new QLabel(QString::fromUtf8("绑定：把该终端连到子图里某个节点的终端（执行时按绑定取值）"), box);
    m_createHint->setStyleSheet(QStringLiteral("color:#666;"));
    m_createHint->setWordWrap(true);
    grid->addWidget(m_createHint, 2, 0, 1, 3);

    // 插到按钮行之前
    ui->rootLayout->insertWidget(ui->rootLayout->count() - 1, box);

    connect(m_newName, &QLineEdit::textChanged, this, [this](const QString&) { refreshCreateState(); });
    connect(m_createBtn, &QPushButton::clicked, this, [this]() { acceptCreate(); });
    connect(m_newName, &QLineEdit::returnPressed, this, [this]() { acceptCreate(); });
    refreshCreateState();
}

void TerminalPicker::refreshCreateState()
{
    if (!m_createBtn || !m_newName)
        return;
    const QString name = m_newName->text().trimmed();
    bool ok = !name.isEmpty();
    if (ok)
    {
        // 与 ToolBlock 侧的校验一致：字母/下划线开头，只含字母数字下划线
        const QChar c0 = name.at(0);
        ok = (c0.isLetter() && c0.unicode() < 128) || c0 == QLatin1Char('_');
        for (int i = 1; ok && i < name.size(); ++i)
        {
            const QChar c = name.at(i);
            ok = (c.isLetterOrNumber() && c.unicode() < 128) || c == QLatin1Char('_');
        }
        if (name.size() > 64)
            ok = false;
    }
    m_createBtn->setEnabled(ok);
}

void TerminalPicker::acceptCreate()
{
    if (!m_newName || !m_newType)
        return;
    const QString name = m_newName->text().trimmed();
    if (name.isEmpty())
        return;

    m_result = TerminalPickResult();
    m_result.kind = TerminalPickResult::Kind::New;
    m_result.name = name;
    m_result.type = m_newType->currentData().toInt();
    m_result.isInput = m_newDir ? m_newDir->currentData().toBool() : true;
    m_result.bindingKey = m_newBind ? m_newBind->currentData().toString() : QString();
    accept();
}

void TerminalPicker::acceptCurrent()
{
    QTreeWidgetItem* item = ui->m_tree->currentItem();
    if (!item)
        return;

    const QString pin = item->data(0, Qt::UserRole).toString();
    if (pin.isEmpty())
        return; // 已显示的项或占位项

    m_result = TerminalPickResult();
    m_result.kind = TerminalPickResult::Kind::Existing;
    m_result.name = pin;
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

TerminalPickResult TerminalPicker::pickEx(QWidget* parent, const QString& toolClassName,
                                          const std::vector<PortInfo>& all, const Options& options)
{
    TerminalPicker dlg(parent, toolClassName, all, options);
    if (dlg.exec() != QDialog::Accepted)
        return TerminalPickResult();
    return dlg.result();
}
