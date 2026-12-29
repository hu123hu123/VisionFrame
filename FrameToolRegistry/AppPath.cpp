#include "AppPath.h"

#include <QCoreApplication>
#include <QDir>

namespace vfpath
{

QString appDir()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath());
}

bool isAbsolute(const QString& path)
{
    if (path.trimmed().isEmpty())
        return false;
    return QDir::isAbsolutePath(path.trimmed());
}

QString toAbsolute(const QString& path)
{
    const QString p = path.trimmed();
    if (p.isEmpty())
        return QString();
    if (QDir::isAbsolutePath(p))
        return QDir::cleanPath(p);
    return QDir::cleanPath(QDir(appDir()).absoluteFilePath(p));
}

QString toRelative(const QString& path)
{
    const QString p = path.trimmed();
    if (p.isEmpty())
        return QString();
    const QString full = QDir::cleanPath(p);
    if (!QDir::isAbsolutePath(full))
        return full;
    const QString root = appDir();
    // 位于软件目录下：返回相对软件目录的写法（Windows 下盘符/大小写不敏感）
    if (full.compare(root, Qt::CaseInsensitive) == 0)
        return QStringLiteral(".");
    const QString prefix = root + QLatin1Char('/');
    if (full.startsWith(prefix, Qt::CaseInsensitive))
        return full.mid(prefix.size());
    return full;
}

} // namespace vfpath
