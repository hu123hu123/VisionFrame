#pragma once

#include <QObject>
#include "ProjectConfig.h"   // 需要注册的头文件

#ifdef VF_HAS_COMM
#include "CommManager.h"     // 全局通信设置（通道表，进程唯一）
#endif

class GlobalConfig : public QObject
{
    Q_OBJECT

public:
    // 禁止拷贝
    GlobalConfig(const GlobalConfig&) = delete;
    GlobalConfig& operator=(const GlobalConfig&) = delete;

    // 单例模式
    static GlobalConfig& instance() {
        static GlobalConfig instance;
        return instance;
    }

    // 注意：全局接口，只允许读取，不允许直接修改
    ProjectConfig& projectConfig() const { return m_projectConfig; }

#ifdef VF_HAS_COMM
    // 全局通信设置：通道表由「通信」弹窗编辑，随工程保存；收发工具只读引用
    CommManager& comm() const { return CommManager::instance(); }
#endif

    // 未来可添加更多：OtherConfig& otherConfig() const;

private:
    // 私有构造函数
    GlobalConfig(QObject* parent = nullptr) : QObject(parent) {
        qDebug() << "GlobalConfig singleton created.";
    }
    ~GlobalConfig() {
        qDebug() << "GlobalConfig destroyed.";
    }

    // 全局配置注册的全局引用，避免使用时访问时出现问题
    ProjectConfig& m_projectConfig = ProjectConfig::instance();
};
