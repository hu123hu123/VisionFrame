#include "ToolIcons.h"

#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

QIcon ToolIcons::icon(const QString& name, int size)
{
    if (name.isEmpty())
        return QIcon();

    static QHash<QString, QIcon> cache;
    const QString key = name + QLatin1Char('@') + QString::number(size);
    const auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return it.value();

    // 含 ':' 或 '/' 视为路径，否则按内置资源名解析
    const QString path = (name.startsWith(QLatin1Char(':')) || name.contains(QLatin1Char('/')))
                             ? name
                             : QStringLiteral(":/vf/icons/%1.svg").arg(name);

    QIcon result;
    QSvgRenderer renderer(path);
    if (renderer.isValid())
    {
        const int scale = 2; // 高 DPI
        QPixmap pm(size * scale, size * scale);
        pm.fill(Qt::transparent);
        {
            QPainter painter(&pm);
            painter.setRenderHint(QPainter::Antialiasing, true);
            renderer.render(&painter);
        }
        pm.setDevicePixelRatio(scale);
        result = QIcon(pm);
    }

    cache.insert(key, result);
    return result;
}
