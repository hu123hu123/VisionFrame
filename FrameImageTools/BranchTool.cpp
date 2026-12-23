#include "BranchTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

BranchTool::BranchTool() = default;
BranchTool::~BranchTool() = default;

std::string BranchTool::ToolName()
{
    return "BranchTool";
}

void BranchTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal v;
    v.name = "Value";
    v.type = PinType::Double;
    v.isInput = true;
    v.optional = true;
    ports.push_back(v);

    FTerminal t;
    t.name = "TrueImage";
    t.type = PinType::Image;
    t.isInput = true;
    t.optional = true;
    ports.push_back(t);

    FTerminal f;
    f.name = "FalseImage";
    f.type = PinType::Image;
    f.isInput = true;
    f.optional = true;
    ports.push_back(f);

    FTerminal img;
    img.name = "OutputImage";
    img.type = PinType::Image;
    img.isInput = false;
    ports.push_back(img);

    FTerminal res;
    res.name = "Result";
    res.type = PinType::Bool;
    res.isInput = false;
    ports.push_back(res);

    FTerminal idx;
    idx.name = "BranchIndex";
    idx.type = PinType::Int;
    idx.isInput = false;
    ports.push_back(idx);
}

namespace {
const cv::Mat* findImage(const std::map<std::string, NodeData>& in, const char* name)
{
    auto it = in.find(name);
    if (it == in.end())
        return nullptr;
    const cv::Mat* m = std::any_cast<cv::Mat>(&it->second);
    return (m && !m->empty()) ? m : nullptr;
}
} // namespace

ToolResult BranchTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult BranchTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    m_lastValue = m_fallback;
    auto it = in.find("Value");
    if (it != in.end())
    {
        if (const double* d = std::any_cast<double>(&it->second))
            m_lastValue = *d;
        else if (const int* i = std::any_cast<int>(&it->second))
            m_lastValue = static_cast<double>(*i);
    }

    bool ok = false;
    switch (m_compare)
    {
    case Greater:   ok = m_lastValue > m_threshold; break;
    case Less:      ok = m_lastValue < m_threshold; break;
    case LessEqual: ok = m_lastValue <= m_threshold; break;
    case Equal:     ok = std::abs(m_lastValue - m_threshold) < 1e-9; break;
    case NotEqual:  ok = std::abs(m_lastValue - m_threshold) >= 1e-9; break;
    case GreaterEqual:
    default:        ok = m_lastValue >= m_threshold; break;
    }
    m_lastResult = ok;

    // 选通：优先取判定成立的那一路；该路没接线就退回另一路
    const cv::Mat* chosen = ok ? findImage(in, "TrueImage") : findImage(in, "FalseImage");
    if (!chosen)
        chosen = ok ? findImage(in, "FalseImage") : findImage(in, "TrueImage");

    cv::Mat canvas;
    if (chosen)
    {
        canvas = chosen->clone();
    }
    else
    {
        canvas = cv::Mat(200, 420, CV_8UC3, cv::Scalar(245, 245, 245));
    }
    if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    // 角标：一眼看出走的是哪一支
    const cv::Scalar color = ok ? cv::Scalar(80, 180, 80) : cv::Scalar(60, 60, 220);
    const std::string tag = ok ? "TRUE  branch" : "FALSE branch";
    cv::rectangle(canvas, cv::Rect(0, 0, canvas.cols, 28), color, cv::FILLED);
    cv::putText(canvas, cv::format("%s  value=%.4f  thr=%.4f", tag.c_str(), m_lastValue, m_threshold),
                cv::Point(8, 20), cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(255, 255, 255), 1, cv::LINE_AA);

    out["OutputImage"] = canvas;
    out["Result"] = ok;
    out["BranchIndex"] = ok ? 1 : 0;
    return ToolResult::ToolOk;
}

void BranchTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void BranchTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string BranchTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["compare"] = m_compare;
    o["threshold"] = m_threshold;
    o["fallbackValue"] = m_fallback;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void BranchTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_compare = o["compare"].toInt(m_compare);
    m_threshold = o["threshold"].toDouble(m_threshold);
    m_fallback = o["fallbackValue"].toDouble(m_fallback);
}

VF_REGISTER_TOOL_ICON(BranchTool, "BranchTool", "条件分支", "逻辑", "branch");
