#include "LogPanelWidget.h"
#include "ui_LogPanelWidget.h"

#include "LogTableModel.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>

bool LogFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const QModelIndex lvlIdx = sourceModel()->index(sourceRow, LogTableModel::ColLevel, sourceParent);
    const int lvl = sourceModel()->data(lvlIdx, Qt::UserRole).toInt();
    if (minLevel >= 0 && lvl < minLevel)
        return false;

    if (!keyword.isEmpty())
    {
        const QString msg = sourceModel()->index(sourceRow, LogTableModel::ColMessage, sourceParent)
            .data(Qt::DisplayRole).toString();
        const QString cat = sourceModel()->index(sourceRow, LogTableModel::ColCategory, sourceParent)
            .data(Qt::DisplayRole).toString();
        if (!(msg + QChar(' ') + cat).contains(keyword, Qt::CaseInsensitive))
            return false;
    }
    return true;
}

LogPanelWidget::LogPanelWidget(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::LogPanelWidget)
{
    ui->setupUi(this);

    // 级别过滤项（-1 = 全部）
    ui->m_levelFilter->addItem(QString::fromUtf8("全部"), -1);
    ui->m_levelFilter->addItem(QStringLiteral("TRACE"), (int)vflog::Level::Trace);
    ui->m_levelFilter->addItem(QStringLiteral("DEBUG"), (int)vflog::Level::Debug);
    ui->m_levelFilter->addItem(QStringLiteral("INFO"),  (int)vflog::Level::Info);
    ui->m_levelFilter->addItem(QStringLiteral("WARN"),  (int)vflog::Level::Warn);
    ui->m_levelFilter->addItem(QStringLiteral("ERROR"), (int)vflog::Level::Error);
    ui->m_levelFilter->addItem(QStringLiteral("FATAL"), (int)vflog::Level::Fatal);
    ui->m_levelFilter->setCurrentIndex(0);

    // 表格视图：模型与代理
    m_model = new LogTableModel(this);
    m_proxy = new LogFilterProxy(this);
    m_proxy->setSourceModel(m_model);

    ui->m_view->setModel(m_proxy);
    ui->m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    ui->m_view->horizontalHeader()->setSectionResizeMode(
        LogTableModel::ColMessage, QHeaderView::Stretch);

    connect(ui->m_levelFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &LogPanelWidget::onFilterChanged);
    connect(ui->m_search, &QLineEdit::textChanged, this, &LogPanelWidget::onFilterChanged);
    connect(ui->m_pauseBtn, &QToolButton::toggled, this, &LogPanelWidget::setPaused);
    connect(ui->m_clearBtn, &QToolButton::clicked, this, &LogPanelWidget::clearLogs);
    connect(ui->m_copyBtn, &QToolButton::clicked, this, &LogPanelWidget::copySelection);
    connect(ui->m_exportBtn, &QToolButton::clicked, this, &LogPanelWidget::exportLogs);

    m_drainTimer = new QTimer(this);
    m_drainTimer->setInterval(80);
    connect(m_drainTimer, &QTimer::timeout, this, &LogPanelWidget::onDrainPending);
    m_drainTimer->start();
}

LogPanelWidget::~LogPanelWidget()
{
    vflog::Logger::instance().clearUiSink();
    delete ui;
}

void LogPanelWidget::registerWithLogger()
{
    vflog::Logger& logger = vflog::Logger::instance();
    logger.setUiSink([this](const vflog::Record& rec) {
        QMutexLocker lock(&m_pendingMutex);
        if (m_pending.size() < 20000)
            m_pending.push_back(rec);
    }, 5000);

    applyInitialHistory();
}

void LogPanelWidget::applyInitialHistory()
{
    const std::vector<vflog::Record> hist = vflog::Logger::instance().history();
    for (const auto& r : hist)
        m_model->append(r);
    if (ui->m_autoScroll->isChecked())
        ui->m_view->scrollToBottom();
}

void LogPanelWidget::onDrainPending()
{
    if (m_paused.load(std::memory_order_relaxed))
        return;

    std::vector<vflog::Record> batch;
    {
        QMutexLocker lock(&m_pendingMutex);
        batch.swap(m_pending);
    }
    if (batch.empty())
        return;

    for (const auto& r : batch)
        m_model->append(r);

    if (ui->m_autoScroll->isChecked())
        ui->m_view->scrollToBottom();
}

void LogPanelWidget::onFilterChanged()
{
    m_proxy->minLevel = ui->m_levelFilter->currentData().toInt();
    m_proxy->keyword = ui->m_search->text().trimmed();
    m_proxy->refresh();
    if (ui->m_autoScroll->isChecked())
        ui->m_view->scrollToBottom();
}

void LogPanelWidget::setPaused(bool paused)
{
    m_paused.store(paused, std::memory_order_relaxed);
    ui->m_pauseBtn->setText(paused ? QString::fromUtf8("继续") : QString::fromUtf8("暂停"));
}

void LogPanelWidget::clearLogs()
{
    m_model->clear();
}

void LogPanelWidget::copySelection()
{
    const QModelIndexList rows = ui->m_view->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;

    QStringList lines;
    for (const QModelIndex& idx : rows)
    {
        QStringList cols;
        for (int c = 0; c < LogTableModel::ColCount; ++c)
            cols << idx.sibling(idx.row(), c).data(Qt::DisplayRole).toString();
        lines << cols.join(QChar('\t'));
    }
    QApplication::clipboard()->setText(lines.join(QChar('\n')));
}

void LogPanelWidget::exportLogs()
{
    const QString path = QFileDialog::getSaveFileName(
        this, QString::fromUtf8("导出日志"), QString(),
        QString::fromUtf8("日志文件 (*.log);;制表符分隔 (*.txt)"));
    if (path.isEmpty())
        return;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;

    QTextStream out(&f);

    QStringList header;
    for (int c = 0; c < LogTableModel::ColCount; ++c)
        header << m_model->headerData(c, Qt::Horizontal, Qt::DisplayRole).toString();
    out << header.join(QChar('\t')) << "\n";

    // 导出当前视图所见（过滤后的代理行）
    const QAbstractItemModel* m = ui->m_view->model();
    for (int i = 0; i < m->rowCount(); ++i)
    {
        QStringList cols;
        for (int c = 0; c < LogTableModel::ColCount; ++c)
            cols << m->index(i, c).data(Qt::DisplayRole).toString();
        out << cols.join(QChar('\t')) << "\n";
    }
}