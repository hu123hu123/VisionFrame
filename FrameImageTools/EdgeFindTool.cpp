#include "EdgeFindTool.h"
#include "CaliperCore.h"
#include "FJson.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>

#include <cmath>

EdgeFindTool::EdgeFindTool()
    : m_graphic(std::make_unique<Frame2DGraphicLineCaliper>())
    , m_resultLabel(std::make_unique<Frame2DGraphicLabel>())
{
    // 默认：垂直扫描（找水平方向的边）→ 卡尺方向 0°
    caliper()->setNumber("rotation", 0.0);
    caliper()->setNumber("originX", 160.0);
    caliper()->setNumber("originY", 140.0);
    caliper()->setNumber("sizeX", 140.0);
    caliper()->setNumber("sizeY", 40.0);
    m_resultLabel->readOnly = true;
    m_resultLabel->setNumber("fontSize", 14.0);
}

EdgeFindTool::~EdgeFindTool() = default;

std::string EdgeFindTool::ToolName()
{
    return "EdgeFindTool";
}

Frame2DGraphicLineCaliper* EdgeFindTool::caliper() const
{
    return static_cast<Frame2DGraphicLineCaliper*>(m_graphic.get());
}

Frame2DGraphicBase* EdgeFindTool::get2DGraphicBase(int index) const
{
    return index == 0 ? m_graphic.get() : nullptr;
}

void EdgeFindTool::set2DGraphicBase(int index, Frame2DGraphicBase* g)
{
    (void)index;
    if (!g)
        return;
    if (g->typeName() != "LineCaliper")
    {
        delete g;
        return;
    }
    m_graphic.reset(g);
}

int EdgeFindTool::get2DResultGraphicCount() const
{
    return m_resultLabel ? 1 : 0;
}

Frame2DGraphicBase* EdgeFindTool::get2DResultGraphicBase(int index) const
{
    return index == 0 ? m_resultLabel.get() : nullptr;
}

void EdgeFindTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);

    FTerminal img;
    img.name = "OutputImage";
    img.type = PinType::Image;
    img.isInput = false;
    ports.push_back(img);

    FTerminal count;
    count.name = "PointCount";
    count.type = PinType::Int;
    count.isInput = false;
    ports.push_back(count);

    FTerminal angle;
    angle.name = "Angle";
    angle.type = PinType::Double;
    angle.isInput = false;
    ports.push_back(angle);
}

ToolResult EdgeFindTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult EdgeFindTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_count = 0;
    m_angle = 0.0;
    m_lastError.clear();

    auto it = in.find("InputImage");
    if (it == in.end())
    {
        m_lastError = "缺少输入图像";
        return ToolResult::ToolError;
    }
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
    {
        m_lastError = "输入图像为空";
        return ToolResult::ToolError;
    }

    const cv::Mat gray = vfcaliper::toGray8(*src);
    Frame2DGraphicLineCaliper* cal = caliper();
    const auto res = vfcaliper::findLine(
        gray, cal->getNumber("originX"), cal->getNumber("originY"),
        cal->getNumber("sizeX"), cal->getNumber("sizeY"), cal->getNumber("rotation"),
        static_cast<int>(std::lround(cal->getNumber("teeth"))),
        static_cast<int>(std::lround(cal->getNumber("polarity"))),
        cal->getNumber("edgeThreshold"),
        static_cast<int>(std::lround(cal->getNumber("edgeSelect"))));

    std::vector<double> ep;
    int valid = 0;
    for (const auto& e : res.edges)
    {
        ep.push_back(e.x);
        ep.push_back(e.y);
        ep.push_back(e.ok ? 1.0 : 0.0);
        if (e.ok)
            ++valid;
    }
    cal->setDoubles("edgePoints", ep);
    if (res.ok)
        cal->setDoubles("fitLine", { res.x1, res.y1, res.x2, res.y2 });
    else
        cal->setDoubles("fitLine", {});
    cal->setNumber("edgeCount", static_cast<double>(valid));
    cal->setNumber("fitAngle", res.angleDeg);
    cal->setNumber("fitOffset", res.offset);

    m_count = valid;
    m_angle = res.ok ? res.angleDeg : 0.0;

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);
    for (const auto& e : res.edges)
        if (e.ok)
            cv::circle(vis, cv::Point(cvRound(e.x), cvRound(e.y)), 2, cv::Scalar(0, 255, 255), -1, cv::LINE_AA);
    if (res.ok)
    {
        cv::line(vis, cv::Point(cvRound(res.x1), cvRound(res.y1)),
                 cv::Point(cvRound(res.x2), cvRound(res.y2)), cv::Scalar(0, 255, 120), 2, cv::LINE_AA);
        cv::putText(vis, cv::format("%.2fdeg", res.angleDeg),
                    cv::Point(cvRound(std::min(res.x1, res.x2)), std::max(14, cvRound(std::min(res.y1, res.y2)) - 8)),
                    cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
    }

    Frame2DGraphicLabel* label = static_cast<Frame2DGraphicLabel*>(m_resultLabel.get());
    if (res.ok)
        label->setString("text", cv::format("角度 %.2f°  边点 %d", res.angleDeg, valid));
    else
        label->setString("text", "未找到边缘");
    label->setNumber("originX", cal->getNumber("originX") - cal->getNumber("sizeX") * 0.5);
    label->setNumber("originY", cal->getNumber("originY") - cal->getNumber("sizeY") * 0.5 - 6.0);

    out["OutputImage"] = vis;
    out["PointCount"] = m_count;
    out["Angle"] = m_angle;
    return ToolResult::ToolOk;
}

void EdgeFindTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void EdgeFindTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string EdgeFindTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["graphic"] = FString(m_graphic->toJson());
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void EdgeFindTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    if (o.contains("graphic"))
    {
        auto g = std::make_unique<Frame2DGraphicLineCaliper>();
        if (g->fromJson(o["graphic"].toString().toStdString()))
            m_graphic = std::move(g);
        return;
    }
    // 旧工程兼容：旧 ROI + 扫描方向/极性/阈值 → 直线卡尺
    const double x = o["x"].toDouble(0), y = o["y"].toDouble(0);
    const double w = o["width"].toDouble(0), h = o["height"].toDouble(0);
    if (w > 0 && h > 0)
    {
        caliper()->setNumber("originX", x + w * 0.5);
        caliper()->setNumber("originY", y + h * 0.5);
        caliper()->setNumber("sizeX", w);
        caliper()->setNumber("sizeY", h);
    }
    if (o.contains("direction"))
        caliper()->setNumber("rotation", o["direction"].toInt(0) == 0 ? 90.0 : 0.0);
    if (o.contains("polarity"))
        caliper()->setNumber("polarity", o["polarity"].toInt(0));
    if (o.contains("threshold"))
        caliper()->setNumber("edgeThreshold", o["threshold"].toDouble(20.0));
}

VF_REGISTER_TOOL_ICON(EdgeFindTool, "EdgeFindTool", "边缘查找", "定位", "edge-find");
