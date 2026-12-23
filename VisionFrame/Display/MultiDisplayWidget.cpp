#include "MultiDisplayWidget.h"
#include "ui_MultiDisplayWidget.h"
#include "ui_DisplayCard.h"

#include "ImageDisplayWidget.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

MultiDisplayWidget::MultiDisplayWidget(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::MultiDisplayWidget)
{
    ui->setupUi(this);

    addDisplay(); // 默认给一个窗口
}

MultiDisplayWidget::~MultiDisplayWidget()
{
    delete ui;
}

ImageDisplayWidget* MultiDisplayWidget::primaryDisplay() const
{
    return m_displays.isEmpty() ? nullptr : m_displays.first();
}

void MultiDisplayWidget::addDisplay()
{
    auto* card = new QFrame;
    Ui::DisplayCard cardUi;
    cardUi.setupUi(card);

    ImageDisplayWidget* display = cardUi.m_display;

    // 新窗口立刻拿到当前的块列表，否则「块 → 节点 → 终端」三级下拉全是空的，
    // 新加的显示窗口根本没法选东西（要等下一次切换块才有人调 refreshTasks）。
    if (!m_tasks.isEmpty())
    {
        TaskItem* current = m_tasks.contains(m_current) ? m_current : m_tasks.first();
        display->refreshTasks(m_tasks, current);
    }

    m_displays.append(display);
    m_cards.append(card);

    connect(cardUi.m_closeBtn, &QToolButton::clicked, this, [this, card]() { removeDisplay(card); });

    relayout();
}

void MultiDisplayWidget::removeDisplay(QWidget* card)
{
    if (m_cards.size() <= 1)
        return; // 至少保留一个

    const int idx = m_cards.indexOf(card);
    if (idx < 0)
        return;

    m_cards.removeAt(idx);
    m_displays.removeAt(idx);

    ui->m_gridLayout->removeWidget(card);
    card->setParent(nullptr);
    card->deleteLater();

    relayout();
}

void MultiDisplayWidget::setColumns(int cols)
{
    const int c = qBound(1, cols, 3);
    if (c == m_cols)
        return;
    m_cols = c;
    relayout();
}

void MultiDisplayWidget::removeAllBut(int keepCount)
{
    const int keep = qMax(1, keepCount);
    while (m_cards.size() > keep)
    {
        QWidget* card = m_cards.last();
        m_cards.removeLast();
        m_displays.removeLast();
        ui->m_gridLayout->removeWidget(card);
        card->setParent(nullptr);
        card->deleteLater();
    }
    relayout();
}

void MultiDisplayWidget::relayout()
{
    // 先全部摘下来，再按当前列数填格
    for (QWidget* card : m_cards)
        ui->m_gridLayout->removeWidget(card);

    const int cols = qMax(1, m_cols);
    for (int i = 0; i < m_cards.size(); ++i)
        ui->m_gridLayout->addWidget(m_cards[i], i / cols, i % cols);

    // 行、列等分拉伸，避免最后一格被压扁
    for (int c = 0; c < 8; ++c)
        ui->m_gridLayout->setColumnStretch(c, c < cols ? 1 : 0);
    const int rows = (m_cards.size() + cols - 1) / cols;
    for (int r = 0; r < 8; ++r)
        ui->m_gridLayout->setRowStretch(r, r < rows ? 1 : 0);

    // 序号与删除按钮状态
    for (int i = 0; i < m_cards.size(); ++i)
    {
        QWidget* card = m_cards[i];
        if (!card)
            continue;
        if (auto* title = card->findChild<QLabel*>(QStringLiteral("m_title")))
            title->setText(QString::fromUtf8("显示 %1").arg(i + 1));
        if (auto* closeBtn = card->findChild<QToolButton*>(QStringLiteral("m_closeBtn")))
            closeBtn->setEnabled(m_cards.size() > 1);
    }
}

void MultiDisplayWidget::refreshTasks(const QVector<TaskItem*>& tasks, TaskItem* current)
{
    m_tasks = tasks;
    m_current = current;
    for (ImageDisplayWidget* d : m_displays)
        if (d)
            d->refreshTasks(tasks, current);
}

void MultiDisplayWidget::refreshCombos()
{
    for (ImageDisplayWidget* d : m_displays)
        if (d)
            d->refreshCombos();
}

bool MultiDisplayWidget::showNodeInput(const QString& nodeId, const QString& inPin)
{
    ImageDisplayWidget* d = primaryDisplay();
    return d ? d->showNodeInput(nodeId, inPin) : false;
}

bool MultiDisplayWidget::enterRoiEdit(FrameToolBase* tool)
{
    ImageDisplayWidget* d = primaryDisplay();
    return d ? d->enterRoiEdit(tool) : false;
}

void MultiDisplayWidget::exitRoiEdit()
{
    for (ImageDisplayWidget* d : m_displays)
        if (d)
            d->exitRoiEdit();
}

bool MultiDisplayWidget::isRoiEditing(const FrameToolBase* tool) const
{
    ImageDisplayWidget* d = primaryDisplay();
    return d ? d->isRoiEditing(tool) : false;
}
