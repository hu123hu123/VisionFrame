#include "GraphicPropertyPage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

GraphicPropertyPage::GraphicPropertyPage(QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(4);

    // 第 1 行：图形类型 / 当前图形 / 新建 / 删除（内嵌模式下隐藏）
    m_rowHeader = new QWidget(this);
    auto* row1 = new QHBoxLayout(m_rowHeader);
    row1->setContentsMargins(0, 0, 0, 0);
    row1->addWidget(new QLabel(QString::fromUtf8("图形类型"), m_rowHeader));
    m_typeCombo = new QComboBox(m_rowHeader);
    m_typeCombo->setMinimumWidth(110);
    row1->addWidget(m_typeCombo);
    row1->addWidget(new QLabel(QString::fromUtf8("图形"), m_rowHeader));
    m_graphicCombo = new QComboBox(m_rowHeader);
    m_graphicCombo->setMinimumWidth(60);
    row1->addWidget(m_graphicCombo);
    m_newBtn = new QPushButton(QString::fromUtf8("新建"), m_rowHeader);
    m_delBtn = new QPushButton(QString::fromUtf8("删除"), m_rowHeader);
    row1->addWidget(m_newBtn);
    row1->addWidget(m_delBtn);
    row1->addStretch(1);
    root->addWidget(m_rowHeader);

    // 第 2 行：所选空间（无空间树：固定为输入图像空间；内嵌模式下隐藏）
    m_rowSpace = new QWidget(this);
    auto* row2 = new QHBoxLayout(m_rowSpace);
    row2->setContentsMargins(0, 0, 0, 0);
    row2->addWidget(new QLabel(QString::fromUtf8("所选空间名称"), m_rowSpace));
    m_spaceLabel = new QLabel(QString::fromUtf8("使用输入图像空间"), m_rowSpace);
    row2->addWidget(m_spaceLabel);
    row2->addStretch(1);
    root->addWidget(m_rowSpace);

    // 第 3 行：选择模式（新建时在视图里拖拽/点选的方式）
    m_rowMode = new QWidget(this);
    auto* row3 = new QHBoxLayout(m_rowMode);
    row3->setContentsMargins(0, 0, 0, 0);
    row3->addWidget(new QLabel(QString::fromUtf8("选择模式"), m_rowMode));
    m_modeOrigin = new QRadioButton(QString::fromUtf8("原点"), m_rowMode);
    m_modeCenter = new QRadioButton(QString::fromUtf8("中心"), m_rowMode);
    m_mode3Points = new QRadioButton(QString::fromUtf8("3 点"), m_rowMode);
    m_modeOrigin->setChecked(true);
    m_modeOrigin->setToolTip(QString::fromUtf8("从角点拖拽新建（起点=原点）"));
    m_modeCenter->setToolTip(QString::fromUtf8("从中心拖拽新建"));
    m_mode3Points->setToolTip(QString::fromUtf8("依次点 3 个点：第 1 点原点、第 2 点定长边方向与长度、第 3 点定宽度（支持旋转矩形）"));
    row3->addWidget(m_modeOrigin);
    row3->addWidget(m_modeCenter);
    row3->addWidget(m_mode3Points);
    row3->addStretch(1);
    root->addWidget(m_rowMode);

    // 属性区（动态）
    m_rowsHost = new QWidget(this);
    m_form = new QFormLayout(m_rowsHost);
    m_form->setContentsMargins(0, 0, 0, 0);
    m_form->setSpacing(4);
    m_form->setLabelAlignment(Qt::AlignLeft);
    root->addWidget(m_rowsHost);

    // 按钮行
    auto* row4 = new QHBoxLayout();
    m_fitBtn = new QPushButton(QString::fromUtf8("适应图像"), this);
    m_centerBtn = new QPushButton(QString::fromUtf8("中心原点"), this);
    row4->addWidget(m_fitBtn);
    row4->addWidget(m_centerBtn);
    row4->addStretch(1);
    root->addLayout(row4);
    root->addStretch(1);

    connect(m_typeCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int idx) {
        if (m_updating || idx < 0)
            return;
        emit typeChangeRequested(m_typeCombo->itemData(idx).toString());
    });
    connect(m_graphicCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_updating || idx < 0 || idx == m_current)
            return;
        m_current = idx;
        rebuildForCurrent();
        emit selectionChanged(m_current);
    });
    connect(m_newBtn, &QPushButton::clicked, this, [this]() {
        if (m_typeCombo->currentIndex() >= 0)
            emit typeChangeRequested(m_typeCombo->currentData().toString());
        else
            emit createRequested();
    });
    connect(m_delBtn, &QPushButton::clicked, this, [this]() { emit deleteRequested(); });
    connect(m_fitBtn, &QPushButton::clicked, this, [this]() {
        Frame2DGraphicBase* g = (m_current >= 0 && m_current < static_cast<int>(m_g2.size())) ? m_g2[m_current] : nullptr;
        if (g && m_imgW > 0 && m_imgH > 0)
        {
            g->fitToImage(m_imgW, m_imgH);
            refreshValues();
            emit graphicEdited();
        }
    });
    connect(m_centerBtn, &QPushButton::clicked, this, [this]() {
        Frame2DGraphicBase* g = (m_current >= 0 && m_current < static_cast<int>(m_g2.size())) ? m_g2[m_current] : nullptr;
        if (g && m_imgW > 0 && m_imgH > 0)
        {
            g->centerToImage(m_imgW, m_imgH);
            refreshValues();
            emit graphicEdited();
        }
    });
    auto onMode = [this]() { if (m_updating) return; emit createModeChanged(createMode()); };
    connect(m_modeOrigin, &QRadioButton::toggled, this, onMode);
    connect(m_modeCenter, &QRadioButton::toggled, this, onMode);
    connect(m_mode3Points, &QRadioButton::toggled, this, onMode);
}

int GraphicPropertyPage::createMode() const
{
    if (m_mode3Points && m_mode3Points->isChecked())
        return 2;
    return m_modeCenter->isChecked() ? 1 : 0;
}

QString GraphicPropertyPage::currentTypeName() const
{
    return m_typeCombo->currentIndex() >= 0 ? m_typeCombo->currentData().toString() : QString();
}

void GraphicPropertyPage::setCreateTypeVisible(bool on)
{
    m_newBtn->setVisible(on);
    m_delBtn->setVisible(on);
}

void GraphicPropertyPage::setTypeEnabled(bool on)
{
    m_typeCombo->setEnabled(on);
}

void GraphicPropertyPage::setSupportedTypes(const std::vector<std::string>& names)
{
    m_supportedTypes = names;
    m_updating = true;
    m_typeCombo->clear();
    std::vector<std::string> list = names.empty() ? Frame2DGraphicFactory::typeNames() : names;
    for (const auto& n : list)
    {
        const QString dn = QString::fromStdString(Frame2DGraphicFactory::displayNameOf(n));
        m_typeCombo->addItem(dn.isEmpty() ? QString::fromStdString(n) : QString::fromUtf8("%1 (%2)").arg(dn, QString::fromStdString(n)),
                             QString::fromStdString(n));
    }
    m_updating = false;
}

void GraphicPropertyPage::setCompactMode(bool on)
{
    m_compact = on;
    if (m_rowHeader) m_rowHeader->setVisible(!on);
    if (m_rowSpace) m_rowSpace->setVisible(!on);
    if (m_newBtn) m_newBtn->setVisible(!on);
    if (m_delBtn) m_delBtn->setVisible(!on);
}

void GraphicPropertyPage::setPropertyFilter(const QStringList& ids)
{
    m_propFilter = ids;
    if (m_rowsBuilt)
        buildRows();
}

void GraphicPropertyPage::setCreateMode(int mode)
{
    m_updating = true;
    if (mode == 2 && m_mode3Points) m_mode3Points->setChecked(true);
    else if (mode == 1 && m_modeCenter) m_modeCenter->setChecked(true);
    else if (m_modeOrigin) m_modeOrigin->setChecked(true);
    m_updating = false;
}

void GraphicPropertyPage::clearRows()
{
    for (const Row& r : m_rows)
    {
        m_form->removeRow(r.widget);
        r.widget->deleteLater();
    }
    m_rows.clear();
    m_rowsBuilt = false;
    m_rowG2 = nullptr;
    m_rowG3 = nullptr;
}

void GraphicPropertyPage::buildRows()
{
    clearRows();
    std::vector<FrameGraphicProperty> props;
    Frame2DGraphicBase* g2 = (m_current >= 0 && m_current < static_cast<int>(m_g2.size())) ? m_g2[m_current] : nullptr;
    Frame3DGraphicBase* g3 = (m_current >= 0 && m_current < static_cast<int>(m_g3.size())) ? m_g3[m_current] : nullptr;
    if (g2)
        props = g2->properties();
    else if (g3)
        props = g3->properties();
    // 属性过滤：只保留指定 id，并按给定顺序排列（空 = 全部、按图形定义顺序）
    if (!m_propFilter.isEmpty())
    {
        std::vector<FrameGraphicProperty> ordered;
        for (const QString& id : m_propFilter)
        {
            for (const auto& p : props)
            {
                if (p.id == id.toStdString())
                {
                    ordered.push_back(p);
                    break;
                }
            }
        }
        props = ordered;
    }
    m_rowG2 = g2;
    m_rowG3 = g3;

    for (const FrameGraphicProperty& p : props)
    {
        QWidget* w = nullptr;
        switch (p.type)
        {
        case FrameGraphicPropType::Bool:
            w = new QCheckBox(m_rowsHost);
            connect(static_cast<QCheckBox*>(w), &QCheckBox::toggled, this, [this](bool) { applyEdit(); });
            break;
        case FrameGraphicPropType::Enum:
        {
            auto* cb = new QComboBox(m_rowsHost);
            for (const auto& n : p.enumNames)
                cb->addItem(QString::fromStdString(n));
            connect(cb, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { applyEdit(); });
            w = cb;
            break;
        }
        case FrameGraphicPropType::String:
        {
            auto* le = new QLineEdit(m_rowsHost);
            connect(le, &QLineEdit::editingFinished, this, [this]() { applyEdit(); });
            w = le;
            break;
        }
        case FrameGraphicPropType::Int:
        {
            auto* sp = new QSpinBox(m_rowsHost);
            sp->setRange(static_cast<int>(p.min), static_cast<int>(p.max));
            sp->setSingleStep(static_cast<int>(std::max(1.0, p.step)));
            if (!p.unit.empty())
                sp->setSuffix(QString::fromUtf8(" ") + QString::fromStdString(p.unit));
            sp->setKeyboardTracking(false);
            sp->setReadOnly(p.readOnly);
            sp->setEnabled(!p.readOnly);
            connect(sp, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { applyEdit(); });
            w = sp;
            break;
        }
        default:
        {
            auto* sp = new QDoubleSpinBox(m_rowsHost);
            sp->setDecimals(2);
            sp->setRange(p.min, p.max);
            sp->setSingleStep(p.step <= 0 ? 1.0 : p.step);
            if (!p.unit.empty())
                sp->setSuffix(QString::fromUtf8(" ") + QString::fromStdString(p.unit));
            sp->setKeyboardTracking(false);
            sp->setReadOnly(p.readOnly);
            sp->setEnabled(!p.readOnly);
            connect(sp, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { applyEdit(); });
            w = sp;
            break;
        }
        }
        m_rowsHost->setEnabled(true);
        m_form->addRow(new QLabel(QString::fromStdString(p.label), m_rowsHost), w);
        m_rows.push_back({ p, w });
    }
    m_rowsBuilt = true;
    refreshValues();
}

void GraphicPropertyPage::applyEdit()
{
    if (m_updating || !m_rowsBuilt)
        return;
    Frame2DGraphicBase* g2 = (m_current >= 0 && m_current < static_cast<int>(m_g2.size())) ? m_g2[m_current] : nullptr;
    Frame3DGraphicBase* g3 = (m_current >= 0 && m_current < static_cast<int>(m_g3.size())) ? m_g3[m_current] : nullptr;
    if (!g2 && !g3)
        return;
    for (const Row& r : m_rows)
    {
        if (r.prop.readOnly)
            continue;
        switch (r.prop.type)
        {
        case FrameGraphicPropType::Bool:
        {
            const bool v = static_cast<QCheckBox*>(r.widget)->isChecked();
            if (g2) g2->setBool(r.prop.id, v); else g3->setBool(r.prop.id, v);
            break;
        }
        case FrameGraphicPropType::Enum:
        {
            const int v = static_cast<QComboBox*>(r.widget)->currentIndex();
            if (g2) g2->setNumber(r.prop.id, v); else g3->setNumber(r.prop.id, v);
            break;
        }
        case FrameGraphicPropType::String:
        {
            const std::string v = static_cast<QLineEdit*>(r.widget)->text().toStdString();
            if (g2) g2->setString(r.prop.id, v); else g3->setString(r.prop.id, v);
            break;
        }
        case FrameGraphicPropType::Int:
        {
            const double v = static_cast<QSpinBox*>(r.widget)->value();
            if (g2) g2->setNumber(r.prop.id, v); else g3->setNumber(r.prop.id, v);
            break;
        }
        default:
        {
            const double v = static_cast<QDoubleSpinBox*>(r.widget)->value();
            if (g2) g2->setNumber(r.prop.id, v); else g3->setNumber(r.prop.id, v);
            break;
        }
        }
    }
    emit graphicEdited();
}

void GraphicPropertyPage::refreshValues()
{
    if (!m_rowsBuilt)
        return;
    m_updating = true;
    Frame2DGraphicBase* g2 = (m_current >= 0 && m_current < static_cast<int>(m_g2.size())) ? m_g2[m_current] : nullptr;
    Frame3DGraphicBase* g3 = (m_current >= 0 && m_current < static_cast<int>(m_g3.size())) ? m_g3[m_current] : nullptr;
    for (const Row& r : m_rows)
    {
        double num = 0.0;
        bool b = false;
        std::string s;
        if (g2)
        {
            num = g2->getNumber(r.prop.id);
            b = g2->getBool(r.prop.id);
            s = g2->getString(r.prop.id);
        }
        else if (g3)
        {
            num = g3->getNumber(r.prop.id);
            b = g3->getBool(r.prop.id);
            s = g3->getString(r.prop.id);
        }
        switch (r.prop.type)
        {
        case FrameGraphicPropType::Bool:
            static_cast<QCheckBox*>(r.widget)->setChecked(b);
            break;
        case FrameGraphicPropType::Enum:
            static_cast<QComboBox*>(r.widget)->setCurrentIndex(static_cast<int>(std::lround(num)));
            break;
        case FrameGraphicPropType::String:
            static_cast<QLineEdit*>(r.widget)->setText(QString::fromStdString(s));
            break;
        case FrameGraphicPropType::Int:
            static_cast<QSpinBox*>(r.widget)->setValue(static_cast<int>(std::lround(num)));
            break;
        default:
            static_cast<QDoubleSpinBox*>(r.widget)->setValue(num);
            break;
        }
    }
    m_updating = false;
}

void GraphicPropertyPage::rebuildForCurrent()
{
    const int n = m_is3D ? static_cast<int>(m_g3.size()) : static_cast<int>(m_g2.size());
    if (m_current >= n)
        m_current = n > 0 ? n - 1 : -1;
    m_updating = true;
    m_graphicCombo->clear();
    for (int i = 0; i < n; ++i)
    {
        const QString dn = m_is3D
            ? QString::fromStdString(m_g3[i]->displayName())
            : QString::fromStdString(m_g2[i]->displayName());
        m_graphicCombo->addItem(QString::fromUtf8("%1/%2 %3").arg(i + 1).arg(n).arg(dn));
    }
    m_graphicCombo->setCurrentIndex(m_current);
    // 当前图形类型回显到类型下拉
    const std::string curType = m_is3D
        ? (m_current >= 0 && m_current < static_cast<int>(m_g3.size()) ? m_g3[m_current]->typeName() : std::string())
        : (m_current >= 0 && m_current < static_cast<int>(m_g2.size()) ? m_g2[m_current]->typeName() : std::string());
    const int ti = curType.empty() ? -1 : m_typeCombo->findData(QString::fromStdString(curType));
    if (ti >= 0)
        m_typeCombo->setCurrentIndex(ti);
    m_updating = false;

    buildRows();

    const bool hasGraphic = (curType.size() > 0);
    m_fitBtn->setEnabled(hasGraphic && !m_is3D);
    m_delBtn->setEnabled(hasGraphic);
    m_graphicCombo->setEnabled(n > 0);
}

void GraphicPropertyPage::setGraphics2D(const std::vector<Frame2DGraphicBase*>& graphics, int currentIndex, int imgW, int imgH)
{
    const bool was3D = m_is3D;
    m_is3D = false;
    m_g2 = graphics;
    m_g3.clear();
    m_imgW = imgW;
    m_imgH = imgH;
    if (currentIndex >= 0 && currentIndex < static_cast<int>(m_g2.size()))
        m_current = currentIndex;
    else if (m_current >= static_cast<int>(m_g2.size()))
        m_current = m_g2.empty() ? -1 : static_cast<int>(m_g2.size()) - 1;
    if (m_supportedTypes.empty() && m_typeCombo->count() == 0)
        setSupportedTypes({});
    if (was3D || !m_rowsBuilt || m_rowG2 != ((m_current >= 0 && m_current < static_cast<int>(m_g2.size())) ? m_g2[m_current] : nullptr))
        rebuildForCurrent();
    else
        refreshValues();
}

void GraphicPropertyPage::setGraphics3D(const std::vector<Frame3DGraphicBase*>& graphics, int currentIndex)
{
    const bool was3D = m_is3D;
    m_is3D = true;
    m_g3 = graphics;
    m_g2.clear();
    if (currentIndex >= 0 && currentIndex < static_cast<int>(m_g3.size()))
        m_current = currentIndex;
    else if (m_current >= static_cast<int>(m_g3.size()))
        m_current = m_g3.empty() ? -1 : static_cast<int>(m_g3.size()) - 1;
    if (m_typeCombo->count() == 0)
    {
        m_updating = true;
        m_typeCombo->clear();
        for (const auto& n : Frame3DGraphicFactory::typeNames())
        {
            const QString dn = QString::fromStdString(Frame3DGraphicFactory::displayNameOf(n));
            m_typeCombo->addItem(QString::fromUtf8("%1 (%2)").arg(dn, QString::fromStdString(n)), QString::fromStdString(n));
        }
        m_updating = false;
    }
    if (!was3D || !m_rowsBuilt || m_rowG3 != ((m_current >= 0 && m_current < static_cast<int>(m_g3.size())) ? m_g3[m_current] : nullptr))
        rebuildForCurrent();
    else
        refreshValues();
}

void GraphicPropertyPage::setImageSize(int imgW, int imgH)
{
    m_imgW = imgW;
    m_imgH = imgH;
}

void GraphicPropertyPage::setSelectedIndex(int index)
{
    if (index == m_current)
        return;
    const int n = m_is3D ? static_cast<int>(m_g3.size()) : static_cast<int>(m_g2.size());
    if (index < -1 || index >= n)
        return;
    m_current = index;
    m_updating = true;
    m_graphicCombo->setCurrentIndex(index);
    m_updating = false;
    rebuildForCurrent();
}
