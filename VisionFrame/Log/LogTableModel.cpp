#include "LogTableModel.h"

#include <QColor>
#include <QDateTime>
#include <QBrush>
#include <QString>

LogTableModel::LogTableModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

int LogTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : (int)m_records.size();
}

int LogTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant LogTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= (int)m_records.size())
        return QVariant();

    const vflog::Record& r = m_records[index.row()];

    if (role == Qt::DisplayRole)
    {
        switch (index.column())
        {
        case ColTime:
            return QDateTime::fromMSecsSinceEpoch((qint64)r.timeMs)
                .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
        case ColLevel:
            return QString::fromUtf8(vflog::levelName(r.level));
        case ColCategory:
            return QString::fromStdString(r.category);
        case ColThread:
            return QString::number(r.threadId);
        case ColMessage:
            return QString::fromStdString(r.message);
        }
    }
    else if (role == Qt::ForegroundRole && index.column() == ColLevel)
    {
        switch (r.level)
        {
        case vflog::Level::Trace:
        case vflog::Level::Debug: return QColor(120, 120, 120);
        case vflog::Level::Info:  return QColor(20, 20, 20);
        case vflog::Level::Warn:  return QColor(196, 130, 0);
        case vflog::Level::Error:
        case vflog::Level::Fatal: return QColor(200, 0, 0);
        }
    }
    else if (role == Qt::UserRole)
    {
        // 供过滤代理按级别比较
        if (index.column() == ColLevel)
            return (int)r.level;
    }

    return QVariant();
}

QVariant LogTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QAbstractTableModel::headerData(section, orientation, role);

    switch (section)
    {
    case ColTime:     return QString::fromUtf8("时间");
    case ColLevel:    return QString::fromUtf8("级别");
    case ColCategory: return QString::fromUtf8("分类");
    case ColThread:   return QString::fromUtf8("线程");
    case ColMessage:  return QString::fromUtf8("消息");
    }
    return QVariant();
}

void LogTableModel::append(const vflog::Record& rec)
{
    const int at = (int)m_records.size();
    beginInsertRows(QModelIndex(), at, at);
    m_records.push_back(rec);
    endInsertRows();

    if ((int)m_records.size() > m_maxRows)
    {
        const int overflow = (int)m_records.size() - m_maxRows;
        beginRemoveRows(QModelIndex(), 0, overflow - 1);
        m_records.erase(m_records.begin(), m_records.begin() + overflow);
        endRemoveRows();
    }
}

void LogTableModel::clear()
{
    beginResetModel();
    m_records.clear();
    endResetModel();
}

vflog::Level LogTableModel::levelAt(int row) const
{
    if (row < 0 || row >= (int)m_records.size())
        return vflog::Level::Trace;
    return m_records[row].level;
}