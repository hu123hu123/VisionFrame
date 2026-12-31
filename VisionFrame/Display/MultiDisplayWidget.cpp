#include "MultiDisplayWidget.h"
#include "ui_MultiDisplayWidget.h"
#include "ui_DisplayCard.h"

#include "ImageDisplayWidget.h"

#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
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

    addDisplay(); // 启动时先给一个窗口（打开工程后会由 restore() 重建）
}

MultiDisplayWidget::~MultiDisplayWidget()
{
    delete ui;
}

ImageDisplayWidget* MultiDisplayWidget::primaryDisplay() const
{
    return m_displays.isEmpty() ? nullptr : m_displays.first();
}

void MultiDisplayWidget::addDisplay(const QString& recordPath, const QString& kind)
{
    auto* card = new QFrame;
    Ui::DisplayCard cardUi;
    cardUi.setupUi(card);

    ImageDisplayWidget* display = cardUi.m_display;
    if (!kind.isEmpty())
        display->setKind(kind);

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

    // 点击卡片 = 设为当前活动卡（工程保存 active 用）
    display->installEventFilter(this);

    if (!recordPath.isEmpty())
        display->setRecordPath(recordPath); // 下拉还没这条时由卡片记住、重建时补选

    relayout();
}

void MultiDisplayWidget::removeDisplayAt(int index)
{
    if (index < 0 || index >= m_cards.size())
        return;
    removeDisplay(m_cards.at(index));
}

void MultiDisplayWidget::clearDisplays()
{
    while (!m_cards.isEmpty())
    {
        QWidget* card = m_cards.takeLast();
        m_displays.removeLast();
        ui->m_gridLayout->removeWidget(card);
        card->setParent(nullptr);
        card->deleteLater();
    }
    m_active = 0;
}

void MultiDisplayWidget::setActiveIndex(int index)
{
    m_active = qBound(0, index, qMax(0, m_displays.size() - 1));
}

bool MultiDisplayWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (event && event->type() == QEvent::MouseButtonPress)
    {
        const int idx = m_displays.indexOf(qobject_cast<ImageDisplayWidget*>(watched));
        if (idx >= 0)
            m_active = idx;
    }
    return QWidget::eventFilter(watched, event);
}

QJsonObject MultiDisplayWidget::serialize() const
{
    QJsonObject o;
    o["columns"] = m_cols;
    o["active"] = qBound(0, m_active, qMax(0, m_displays.size() - 1));

    QJsonArray cards;
    for (ImageDisplayWidget* d : m_displays)
    {
        if (!d)
            continue;
        QJsonObject c;
        c["recordPath"] = d->recordPath();
        c["kind"] = d->kind();
        c["camera"] = d->cameraState();
        c["cloud"] = d->cloudState();
        cards.append(c);
    }
    o["cards"] = cards;
    return o;
}

void MultiDisplayWidget::restore(const QJsonObject& displays)
{
    clearDisplays();

    const QJsonArray cards = displays.value("cards").toArray();
    for (const QJsonValue& v : cards)
    {
        const QJsonObject c = v.toObject();
        addDisplay(c.value("recordPath").toString(), c.value("kind").toString());
        ImageDisplayWidget* d = m_displays.isEmpty() ? nullptr : m_displays.last();
        if (!d)
            continue;
        d->restoreCloudState(c.value("cloud").toObject());
        d->restoreCamera(c.value("camera").toObject());
    }

    if (m_displays.isEmpty())
    {
        // 老工程没有 displays 字段：回落 1 窗 1 列
        m_cols = 1;
        addDisplay();
        setActiveIndex(0);
        return;
    }

    m_cols = qBound(1, displays.value("columns").toInt(1), 3);
    setActiveIndex(displays.value("active").toInt(0));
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

void MultiDisplayWidget::clearTaskCache()
{
    m_tasks.clear();
    m_current = nullptr;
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
