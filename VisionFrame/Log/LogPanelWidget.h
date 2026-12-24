#pragma once

#include <QWidget>
#include <QMutex>
#include <QSortFilterProxyModel>
#include <atomic>
#include <vector>

#include "FrameLog.h"

class QTimer;
class LogTableModel;

namespace Ui {
class LogPanelWidget;
}

// 级别 + 关键字过滤代理。无 Q_OBJECT，仅覆写虚函数，由面板更新成员后 invalidateFilter()。
class LogFilterProxy : public QSortFilterProxyModel
{
public:
    explicit LogFilterProxy(QObject* parent = nullptr) : QSortFilterProxyModel(parent) {}

    int minLevel{ -1 };   // -1=不按级别过滤；>=0=只显示级别 >= minLevel 的行
    QString keyword;

    // invalidateFilter() 在基类为 protected，面板通过此公开方法触发重过滤。
    void refresh() { invalidateFilter(); }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
};

// 日志面板：订阅 vflog::Logger 的 UI sink，线程安全地把日志汇入表格视图。
class LogPanelWidget : public QWidget
{
    Q_OBJECT
public:
    explicit LogPanelWidget(QWidget* parent = nullptr);
    ~LogPanelWidget() override;

    // 注册自身为 Logger 的 UI sink，并回填最近历史。
    void registerWithLogger();

public slots:
    void setPaused(bool paused);
    void clearLogs();
    void exportLogs();
    void copySelection();

private slots:
    void onFilterChanged();
    void onDrainPending();

private:
    void applyInitialHistory();

    Ui::LogPanelWidget* ui{ nullptr };
    LogTableModel* m_model{ nullptr };
    LogFilterProxy* m_proxy{ nullptr };
    QTimer*        m_drainTimer{ nullptr };

    std::atomic<bool> m_paused{ false };

    // sink 回调在任意工作线程执行，仅追加到受互斥量保护的缓冲，由定时器在 GUI 线程批量刷入模型。
    QMutex m_pendingMutex;
    std::vector<vflog::Record> m_pending;
};