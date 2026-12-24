#include "QtLogBridge.h"

#include <QtGlobal>
#include <QByteArray>
#include <QString>

#include "FrameLog.h"

namespace
{
    vflog::Level mapLevel(QtMsgType type)
    {
        switch (type)
        {
        case QtDebugMsg:    return vflog::Level::Debug;
        case QtInfoMsg:     return vflog::Level::Info;
        case QtWarningMsg:  return vflog::Level::Warn;
        case QtCriticalMsg: return vflog::Level::Error;
        case QtFatalMsg:    return vflog::Level::Fatal;
        }
        return vflog::Level::Debug;
    }

    void qtMessageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
    {
        const vflog::Level lvl = mapLevel(type);
        const char* category = ctx.category;
        if (!category || !*category)
            category = "qt";

        // 直接调用 Logger 核心，处理器内不得再触发任何 Qt 日志（避免递归）。
        const QByteArray utf8 = msg.toUtf8();
        vflog::Logger::instance().log(lvl, category,
                                      std::string(utf8.constData(), (size_t)utf8.size()),
                                      ctx.file, ctx.function, ctx.line);

        if (type == QtFatalMsg)
            vflog::Logger::instance().flush();
    }
} // namespace

void installQtLogBridge()
{
    qInstallMessageHandler(&qtMessageHandler);
}