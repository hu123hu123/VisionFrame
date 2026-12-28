#include "CircleFindTool.h"
#include "CaliperCore.h"
#include "FJson.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>

#include <cmath>

CircleFindTool::CircleFindTool()
    : m_graphic(std::make_unique<Frame2DGraphicCircleCaliper>())
    , m_resultLabel(std::make_unique<Frame2DGraphicLabel>())
{
    m_resultLabel->readOnly = true;
    m_resultLabel->setNumber("fontSize", 14.0);
}

CircleFindTool::~CircleFindTool() = default;

std::string CircleFindTool::ToolName()
{
    return "CircleFindTool";
}

Frame2DGraphicCircleCaliper* CircleFindTool::caliper() const
{
    return static_cast<Frame2DGraphicCircleCaliper*>(m_graphic.get());
}

Frame2DGraphicBase* CircleFindTool::get2DGraphicBase(int index) const
{
    return index == 0 ? m_graphic.get() : nullptr;
}

void CircleFindTool::set2DGraphicBase(int index, Frame2DGraphicBase* g)
{
    (void)index;
    if (!g)
        return;
    if (g->typeName() != "CircleCaliper")
    {
        delete g;
        return;
    }
    m_graphic.reset(g);
}

int CircleFindTool::get2DResultGraphicCount() const
{
    return m_resultLabel ? 1 : 0;
}

Frame2DGraphicBase* CircleFindTool::get2DResultGraphicBase(int index) const
{
    return index == 0 ? m_resultLabel.get() : nullptr;
}

void CircleFindTool::GetTerminals(std::vector<FTerminal>& ports) const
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

    FTerminal cnt;
    cnt.name = "CircleCount";
    cnt.type = PinType::Int;
    cnt.isInput = false;
    ports.push_back(cnt);

    FTerminal r;
    r.name = "Radius";
    r.type = PinType::Double;
    r.isInput = false;
    ports.push_back(r);

    FTerminal cx;
    cx.name = "CenterX";
    cx.type = PinType::Double;
    cx.isInput = false;
    ports.push_back(cx);

    FTerminal cy;
    cy.name = "CenterY";
    cy.type = PinType::Double;
    cy.isInput = false;
    ports.push_back(cy);
}

ToolResult CircleFindTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult CircleFindTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_count = 0;
    m_radius = 0.0;
    m_cx = 0.0;
    m_cy = 0.0;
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
    Frame2DGraphicCircleCaliper* cal = caliper();
    const auto res = vfcaliper::findCircle(
        gray, cal->getNumber("originX"), cal->getNumber("originY"),
        cal->getNumber("innerRadius"), cal->getNumber("outerRadius"),
        cal->getNumber("startAngle"), cal->getNumber("sweepAngle"),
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
        cal->setDoubles("fitCircle", { res.cx, res.cy, res.radius });
    else
        cal->setDoubles("fitCircle", {});
    cal->setNumber("edgeCount", static_cast<double>(valid));
    cal->setNumber("fitCenterX", res.cx);
    cal->setNumber("fitCenterY", res.cy);
    cal->setNumber("fitRadius", res.radius);

    m_count = res.ok ? valid : 0;
    if (res.ok)
    {
        m_radius = res.radius;
        m_cx = res.cx;
        m_cy = res.cy;
    }

    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);
    for (const auto& e : res.edges)
        if (e.ok)
            cv::circle(vis, cv::Point(cvRound(e.x), cvRound(e.y)), 2, cv::Scalar(0, 255, 255), -1, cv::LINE_AA);
    if (res.ok)
    {
        cv::circle(vis, cv::Point(cvRound(res.cx), cvRound(res.cy)), cvRound(res.radius),
                   cv::Scalar(0, 255, 120), 2, cv::LINE_AA);
        cv::drawMarker(vis, cv::Point(cvRound(res.cx), cvRound(res.cy)), cv::Scalar(0, 160, 255),
                       cv::MARKER_CROSS, 10, 1, cv::LINE_AA);
        cv::putText(vis, cv::format("R=%.2f", res.radius),
                    cv::Point(cvRound(res.cx - res.radius), std::max(14, cvRound(res.cy - res.radius) - 6)),
                    cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(0, 220, 255), 1, cv::LINE_AA);
    }

    Frame2DGraphicLabel* label = static_cast<Frame2DGraphicLabel*>(m_resultLabel.get());
    if (res.ok)
        label->setString("text", cv::format("圆心 %.1f,%.1f  半径 %.2f  边点 %d", res.cx, res.cy, res.radius, valid));
    else
        label->setString("text", "未找到边缘");
    label->setNumber("originX", cal->getNumber("originX") - cal->getNumber("outerRadius"));
    label->setNumber("originY", cal->getNumber("originY") - cal->getNumber("outerRadius") - 6.0);

    out["OutputImage"] = vis;
    out["CircleCount"] = res.ok ? 1 : 0;
    out["Radius"] = m_radius;
    out["CenterX"] = m_cx;
    out["CenterY"] = m_cy;
    return ToolResult::ToolOk;
}

void CircleFindTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void CircleFindTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string CircleFindTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["graphic"] = FString(m_graphic->toJson());
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void CircleFindTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    if (o.contains("graphic"))
    {
        auto g = std::make_unique<Frame2DGraphicCircleCaliper>();
        if (g->fromJson(o["graphic"].toString().toStdString()))
            m_graphic = std::move(g);
        return;
    }
    // 旧工程兼容：旧 ROI 矩形转成外接圆的扇环
    if (o.contains("x") || o.contains("y") || o.contains("width") || o.contains("height"))
    {
        const double x = o["x"].toDouble(0), y = o["y"].toDouble(0);
        const double w = o["width"].toDouble(0), h = o["height"].toDouble(0);
        if (w > 0 && h > 0)
        {
            const double rr = std::min(w, h) * 0.5;
            caliper()->setNumber("originX", x + w * 0.5);
            caliper()->setNumber("originY", y + h * 0.5);
            caliper()->setNumber("outerRadius", rr);
            caliper()->setNumber("innerRadius", rr * 0.7);
            caliper()->setNumber("startAngle", 0.0);
            caliper()->setNumber("sweepAngle", 360.0);
        }
    }
}

VF_REGISTER_TOOL_ICON(CircleFindTool, "CircleFindTool", "圆查找", "定位", "circle-find");
