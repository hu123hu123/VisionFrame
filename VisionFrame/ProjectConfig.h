#pragma once

#include <QObject>
#include <QString>
#include <QDataStream>
#include <QJsonObject>
#include <QFile>
#include <QDebug>
#include "TaskItem.h"

class ProjectConfig : public QObject
{
    Q_OBJECT
        Q_PROPERTY(QString projectName READ projectName WRITE setProjectName)

public:
    ProjectConfig(const ProjectConfig&) = delete;
    ProjectConfig& operator=(const ProjectConfig&) = delete;

    // 顶层块列表：每个 TaskItem 就是一个顶层 ToolBlock 的运行时（各自一个线程，可并行）。
    QVector<TaskItem*> taskItems;

    static ProjectConfig& instance() {
        static ProjectConfig instance;
        return instance;
    }

    QString projectName() const { return m_projectName; }
    void setProjectName(const QString& name) { m_projectName = name; }

    // 界面设置（随工程保存）：主窗口布局/停靠面板状态 + 3D 显示偏好，存进 .vfproj 的 ui 字段。
    // 纯 UI 数据，headless 运行时不参与、不影响算法。
    const QJsonObject& uiState() const { return m_uiState; }
    void setUiState(const QJsonObject& state) { m_uiState = state; }
    QString prefix() const { return m_prefix; }

    void loadConfig(const QString& configFilePath);   // 从文件加载配置
    void saveConfig(const QString& configFilePath) const; // 保存为配置文件

    // 三粒度保存
    bool saveProject(const QString& filePath) const;  // 整个项目（*.vfproj）
    bool loadProject(const QString& filePath);
    bool saveBlock(const TaskItem* block, const QString& filePath) const;      // 单个块（*.vfblock）
    TaskItem* loadBlock(const QString& filePath);                              // 返回新块，调用方接管
    bool saveNode(const GraphNodeData& node, const QString& filePath) const;   // 单个工具（*.vftool）
    bool loadNodeInto(TaskGraph& graph, const QString& filePath, const QPointF& pos);

private:
    ProjectConfig(QObject* parent = nullptr) : QObject(parent) {
        // 注意：不传递无效 parent，保证安全
        qDebug() << "ProjectConfig singleton created.";
    }
    ~ProjectConfig() {
        qDebug() << "ProjectConfig singleton destroyed.";
    }

    void serialize(QDataStream& out) const;
    void deserialize(QDataStream& in);
    QString normPath(QString p) const;

private:
    QString m_projectName;
    QString m_prefix = "vfProj";
    QJsonObject m_uiState;
};
