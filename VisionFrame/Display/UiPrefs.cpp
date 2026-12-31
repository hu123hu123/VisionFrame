#include "UiPrefs.h"

namespace {

// VtkCloudView::DisplayPrefs ↔ JSON
QJsonObject cloudToJson(const VtkCloudView::DisplayPrefs& p)
{
    QJsonObject o;
    o["colorMode"] = p.colorMode;
    o["colorLow"] = p.colorLow;
    o["colorHigh"] = p.colorHigh;
    o["displayMode"] = p.displayMode;
    o["lodThreshold"] = static_cast<double>(p.lodThreshold);
    o["pointSize"] = p.pointSize;
    o["showResult3D"] = p.showResult3D;
    return o;
}

void cloudFromJson(const QJsonObject& o, VtkCloudView::DisplayPrefs& p)
{
    if (o.isEmpty())
        return;
    p.colorMode = o.value("colorMode").toInt(p.colorMode);
    p.colorLow = o.value("colorLow").toDouble(p.colorLow);
    p.colorHigh = o.value("colorHigh").toDouble(p.colorHigh);
    p.displayMode = o.value("displayMode").toInt(p.displayMode);
    p.lodThreshold = static_cast<float>(o.value("lodThreshold").toDouble(p.lodThreshold));
    p.pointSize = o.value("pointSize").toInt(p.pointSize);
    p.showResult3D = o.value("showResult3D").toBool(p.showResult3D);
}

} // namespace

UiPrefs::UiPrefs() = default;

UiPrefs& UiPrefs::current()
{
    static UiPrefs s_prefs;
    return s_prefs;
}

void UiPrefs::reset()
{
    m_cloud = VtkCloudView::DisplayPrefs();
    m_toolDialogs.clear();
}

QJsonObject UiPrefs::toolDialog(const QString& typeId) const
{
    return m_toolDialogs.value(typeId);
}

void UiPrefs::setToolDialog(const QString& typeId, const QRect& rect)
{
    if (typeId.isEmpty())
        return;
    QJsonObject o;
    o["w"] = rect.width();
    o["h"] = rect.height();
    o["x"] = rect.x();
    o["y"] = rect.y();
    m_toolDialogs.insert(typeId, o);
}

void UiPrefs::setToolDialogJson(const QString& typeId, const QJsonObject& obj)
{
    if (typeId.isEmpty() || obj.isEmpty())
        return;
    m_toolDialogs.insert(typeId, obj);
}

QJsonObject UiPrefs::toJson() const
{
    QJsonObject ui;
    ui["pointCloudDefaults"] = cloudToJson(m_cloud);
    if (!m_toolDialogs.isEmpty())
    {
        QJsonObject dlg;
        for (auto it = m_toolDialogs.constBegin(); it != m_toolDialogs.constEnd(); ++it)
            if (!it.key().isEmpty() && !it.value().isEmpty())
                dlg[it.key()] = it.value();
        if (!dlg.isEmpty())
            ui["toolDialogs"] = dlg;
    }
    return ui;
}

void UiPrefs::fromJson(const QJsonObject& ui)
{
    if (ui.isEmpty())
        return;

    // v2 用 pointCloudDefaults；旧工程是 pointCloud（单对象）
    QJsonObject cloud = ui.value("pointCloudDefaults").toObject();
    if (cloud.isEmpty())
        cloud = ui.value("pointCloud").toObject();
    cloudFromJson(cloud, m_cloud);

    m_toolDialogs.clear();
    const QJsonObject dlgs = ui.value("toolDialogs").toObject();
    for (auto it = dlgs.constBegin(); it != dlgs.constEnd(); ++it)
    {
        const QJsonObject o = it.value().toObject();
        if (!it.key().isEmpty() && !o.isEmpty())
            m_toolDialogs.insert(it.key(), o);
    }
}
