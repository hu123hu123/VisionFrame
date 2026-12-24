#pragma once

#include <QAbstractTableModel>
#include <QVariant>
#include <vector>

#include "FrameLog.h"

// 日志表格模型：持有最近若干条 vflog::Record，供 QTableView 展示。
class LogTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        ColTime = 0,
        ColLevel,
        ColCategory,
        ColThread,
        ColMessage,
        ColCount
    };

    explicit LogTableModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    void append(const vflog::Record& rec);
    void clear();
    vflog::Level levelAt(int row) const;

private:
    std::vector<vflog::Record> m_records;
    int m_maxRows{ 10000 };
};