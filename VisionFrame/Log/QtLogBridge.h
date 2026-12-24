#pragma once

// 安装 Qt 消息处理器：把现有的 qDebug/qWarning/qCritical/qFatal 等统一桥接到 vflog::Logger。
// 调用后无需改动既有 qDebug/qWarning 调用点即可汇入日志系统。
void installQtLogBridge();