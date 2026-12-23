#include "ConditionTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

ConditionTool::ConditionTool() = default;
ConditionTool::~ConditionTool() = default;

std::string ConditionTool::ToolName()
{
    return "ConditionTool";
}

void ConditionTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    FTerminal v;
    v.name = "Value";
    v.type = PinType::Double;
    v.isInput = true;
    v.optional = true;
    ports.push_back(v);

    FTerminal img;
    img.name = "InputImage";
    img.type = PinType::Image;
    img.isInput = true;
    img.optional = true;
    ports.push_back(img);

    FTerminal res;
    res.name = "Result";
    res.type = PinType::Bool;
    res.isInput = false;
    ports.push_back(res);

    FTerminal pass;
    pass.name = "Value";
    pass.type = PinType::Double;
    pass.isInput = false;
    ports.push_back(pass);

    FTerminal outImg;
    outImg.name = "OutputImage";
    outImg.type = PinType::Image;
    outImg.isInput = false;
    ports.push_back(outImg);
}

namespace {
double readValue(const std::map<std::string, NodeData>& in, double fallback)
{
    auto it = in.find("Value");
    if (it == in.end())
        return fallback;
    if (const double* d = std::any_cast<double>(&it->second))
        return *d;
    if (const int* i = std::any_cast<int>(&it->second))
        return static_cast<double>(*i);
    return fallback;
}
} // namespace

ToolResult ConditionTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult ConditionTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    m_lastValue = readValue(in, m_fallback);

    bool ok = false;
    switch (m_compare)
    {
    case Greater:      ok = m_lastValue > m_threshold; break;
    case Less:         ok = m_lastValue < m_threshold; break;
    case LessEqual:    ok = m_lastValue <= m_threshold; break;
    case Equal:        ok = std::abs(m_lastValue - m_threshold) < 1e-9; break;
    case NotEqual:     ok = std::abs(m_lastValue - m_threshold) >= 1e-9; break;
    case InRange:      ok = m_lastValue >= m_lower && m_lastValue <= m_upper; break;
    case GreaterEqual:
    default:           ok = m_lastValue >= m_threshold; break;
    }
    m_lastResult = ok;

    // 有输入图就叠在图上，没有就自己画一张结果卡（面板里也能一眼看到 OK/NG）
    cv::Mat canvas;
    auto it = in.find("InputImage");
    if (it != in.end())
        if (const cv::Mat* m = std::any_cast<cv::Mat>(&it->second); m && !m->empty())
            canvas = m->clone();

    if (canvas.empty())
        canvas = cv::Mat(240, 420, CV_8UC3, cv::Scalar(245, 245, 245));
    else if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    const cv::Scalar color = ok ? cv::Scalar(80, 180, 80) : cv::Scalar(60, 60, 220);
    const char* verdict = ok ? "OK" : "NG";

    const int h = canvas.rows;
    const int w = canvas.cols;
    cv::rectangle(canvas, cv::Rect(0, 0, w, h), color, 3, cv::LINE_AA);

    const double scale = std::min(w, h) / 240.0;
    const std::string head = verdict;
    int baseline = 0;
    const double fontScale = std::max(0.8, 1.8 * scale);
    const cv::Size ts = cv::getTextSize(head, cv::FONT_HERSHEY_SIMPLEX, fontScale, 3, &baseline);
    cv::putText(canvas, head, cv::Point((w - ts.width) / 2, h / 2),
                cv::FONT_HERSHEY_SIMPLEX, fontScale, color, 3, cv::LINE_AA);

    const std::string detail = cv::format("value=%.4f  %s", m_lastValue,
                                          m_compare == InRange ? cv::format("[%.3f, %.3f]", m_lower, m_upper).c_str()
                                                               : cv::format("thr=%.4f", m_threshold).c_str());
    const cv::Size ds = cv::getTextSize(detail, cv::FONT_HERSHEY_SIMPLEX, 0.5, 1, &baseline);
    cv::putText(canvas, detail, cv::Point((w - ds.width) / 2, h / 2 + ts.height + 10),
                cv::FONT_HERSHEY_SIMPLEX, 0.5, color, 1, cv::LINE_AA);

    out["Result"] = ok;
    out["Value"] = m_lastValue;
    out["OutputImage"] = canvas;
    return ToolResult::ToolOk;
}

void ConditionTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void ConditionTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string ConditionTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["compare"] = m_compare;
    o["threshold"] = m_threshold;
    o["lower"] = m_lower;
    o["upper"] = m_upper;
    o["fallbackValue"] = m_fallback;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void ConditionTool::LoadParamsFromJson(const std::string& json)
{
    QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_compare = o["compare"].toInt(m_compare);
    m_threshold = o["threshold"].toDouble(m_threshold);
    m_lower = o["lower"].toDouble(m_lower);
    m_upper = o["upper"].toDouble(m_upper);
    m_fallback = o["fallbackValue"].toDouble(m_fallback);
}

VF_REGISTER_TOOL_ICON(ConditionTool, "ConditionTool", "条件检测", "逻辑", "condition");
