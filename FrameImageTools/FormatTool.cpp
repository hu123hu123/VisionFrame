#include "FormatTool.h"
#include "FrameToolPlugin.h"

#include <opencv2/imgproc.hpp>
#include "FJson.h"
#include <string>

FormatTool::FormatTool() = default;
FormatTool::~FormatTool() = default;

std::string FormatTool::ToolName()
{
    return "FormatTool";
}

void FormatTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    // 输入终端数量自动跟随格式模板（{0}..{n} → n+1 个）
    for (int i = 0; i < requiredInputCount(); ++i)
    {
        FTerminal p;
        p.name = "V" + std::to_string(i);
        p.type = PinType::Double;
        p.isInput = true;
        p.optional = true;
        ports.push_back(p);
    }

    FTerminal img;
    img.name = "InputImage";
    img.type = PinType::Image;
    img.isInput = true;
    img.optional = true;
    ports.push_back(img);

    FTerminal text;
    text.name = "Text";
    text.type = PinType::String;
    text.isInput = false;
    ports.push_back(text);

    FTerminal outImg;
    outImg.name = "OutputImage";
    outImg.type = PinType::Image;
    outImg.isInput = false;
    ports.push_back(outImg);
}

namespace {
double takeNumber(const std::map<std::string, NodeData>& in, const std::string& name)
{
    auto it = in.find(name);
    if (it == in.end())
        return 0.0;
    if (const double* d = std::any_cast<double>(&it->second))
        return *d;
    if (const int* i = std::any_cast<int>(&it->second))
        return static_cast<double>(*i);
    if (const bool* b = std::any_cast<bool>(&it->second))
        return *b ? 1.0 : 0.0;
    return 0.0;
}
} // namespace

ToolResult FormatTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult FormatTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();

    // 占位符 {0} {1} ... 逐个替换为对应输入值（固定小数位，纯 std::string 实现）
    std::string text = m_format;
    for (int i = 0; i < requiredInputCount(); ++i)
    {
        const double v = takeNumber(in, "V" + std::to_string(i));
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.*f", m_decimals < 0 ? 0 : m_decimals, v);
        const std::string ph = "{" + std::to_string(i) + "}";
        size_t pos = 0;
        while ((pos = text.find(ph, pos)) != std::string::npos)
        {
            text.replace(pos, ph.size(), buf);
            pos += std::char_traits<char>::length(buf);
        }
    }

    m_lastText = text;

    cv::Mat canvas;
    auto it = in.find("InputImage");
    if (it != in.end())
        if (const cv::Mat* m = std::any_cast<cv::Mat>(&it->second); m && !m->empty())
            canvas = m->clone();
    if (canvas.empty())
        canvas = cv::Mat(120, 520, CV_8UC3, cv::Scalar(40, 40, 40));
    else if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    // 文字压一条半透明底色，保证在亮/暗图上都清楚
    const cv::Size ts = cv::getTextSize(m_lastText, cv::FONT_HERSHEY_SIMPLEX, 0.55, 1, nullptr);
    const int barH = ts.height + 14;
    cv::Mat overlay = canvas.clone();
    cv::rectangle(overlay, cv::Rect(0, 0, canvas.cols, barH), cv::Scalar(0, 0, 0), cv::FILLED);
    cv::addWeighted(overlay, 0.55, canvas, 0.45, 0, canvas);
    cv::putText(canvas, m_lastText, cv::Point(8, ts.height + 5),
                cv::FONT_HERSHEY_SIMPLEX, 0.55, cv::Scalar(0, 255, 120), 1, cv::LINE_AA);

    out["Text"] = m_lastText;
    out["OutputImage"] = canvas;
    return ToolResult::ToolOk;
}

void FormatTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void FormatTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string FormatTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["format"] = FString(m_format);
    o["decimals"] = m_decimals;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void FormatTool::LoadParamsFromJson(const std::string& json)
{
    FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_format = o["format"].toString(FString(m_format)).toStdString();
    m_decimals = o["decimals"].toInt(m_decimals);
    // 终端数量不再存参数，由 format 自动推导（旧工程里的 inputCount 字段直接忽略）
}

VF_REGISTER_TOOL_CUSTOM_PORTS(FormatTool, "FormatTool", "格式化", "逻辑", "format");
