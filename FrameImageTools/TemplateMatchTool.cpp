#include "TemplateMatchTool.h"
#include "FJson.h"
#include "FrameToolPlugin.h"
#include "MatchOverlay.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>


#include <algorithm>
#include <string>

TemplateMatchTool::TemplateMatchTool()
    : m_region(std::make_unique<Frame2DGraphicRotatedRect>())
{
}

TemplateMatchTool::~TemplateMatchTool() = default;

Frame2DGraphicBase* TemplateMatchTool::get2DGraphicBase(int index) const
{
    return index == 0 ? m_region.get() : nullptr;
}

void TemplateMatchTool::set2DGraphicBase(int index, Frame2DGraphicBase* g)
{
    (void)index;
    if (!g)
        return;
    const std::string t = g->typeName();
    if (t != "RotatedRect" && t != "Rect")
    {
        delete g;
        return;
    }
    m_region.reset(g);
}

std::string TemplateMatchTool::ToolName()
{
    return "TemplateMatchTool";
}

void TemplateMatchTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();

    // 前 6 个终端名是旧版（cv::matchTemplate 版）已发布契约，不可改名
    FTerminal in;
    in.name = "InputImage";
    in.type = PinType::Image;
    in.isInput = true;
    ports.push_back(in);

    FTerminal outImg;
    outImg.name = "OutputImage";
    outImg.type = PinType::Image;
    outImg.isInput = false;
    ports.push_back(outImg);

    FTerminal outScore;
    outScore.name = "Score";
    outScore.type = PinType::Double;
    outScore.isInput = false;
    ports.push_back(outScore);

    FTerminal outX;
    outX.name = "X";
    outX.type = PinType::Double;
    outX.isInput = false;
    ports.push_back(outX);

    FTerminal outY;
    outY.name = "Y";
    outY.type = PinType::Double;
    outY.isInput = false;
    ports.push_back(outY);

    FTerminal outFound;
    outFound.name = "Found";
    outFound.type = PinType::Bool;
    outFound.isInput = false;
    ports.push_back(outFound);

    // 形状匹配新增输出
    FTerminal outAngle;
    outAngle.name = "Angle";
    outAngle.type = PinType::Double;
    outAngle.isInput = false;
    ports.push_back(outAngle);

    FTerminal outScale;
    outScale.name = "Scale";
    outScale.type = PinType::Double;
    outScale.isInput = false;
    ports.push_back(outScale);

    FTerminal outCount;
    outCount.name = "Count";
    outCount.type = PinType::Int;
    outCount.isInput = false;
    ports.push_back(outCount);
}

void TemplateMatchTool::ensureTrained()
{
    if (m_trained)
        return;

    m_matcher.clear();
    if (!m_template.empty())
        m_matcher.train(m_template, m_train);
    m_trained = true; // 训练失败也标记：失败结果同样可缓存，参数变更会重新置 false
}

ToolResult TemplateMatchTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult TemplateMatchTool::execute(const std::map<std::string, NodeData>& in,
                                     std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastCount = 0;
    m_lastDetections.clear();

    if (m_template.empty())
        return ToolResult::ToolError;

    auto it = in.find("InputImage");
    if (it == in.end())
        return ToolResult::ToolError;
    const cv::Mat* src = std::any_cast<cv::Mat>(&it->second);
    if (!src || src->empty())
        return ToolResult::ToolError;

    ensureTrained();
    if (m_matcher.empty())
        return ToolResult::ToolError; // 训练失败（梯度不足/模板过小）

    const float threshold = static_cast<float>(m_threshold * 100.0);
    std::vector<vfsm::Detection> dets = m_matcher.match(*src, threshold, m_maxMatches);
    m_lastCount = static_cast<int>(dets.size());
    m_lastDetections = dets; // 供参数面板的结果表使用（避免界面再算一遍）

    // 可视化：命中框全部画出（旋转框，贴合目标），最高分加粗并标注
    cv::Mat vis = src->clone();
    if (vis.channels() == 1)
        cv::cvtColor(vis, vis, cv::COLOR_GRAY2BGR);
    vfsm::drawDetections(vis, dets);

    out["OutputImage"] = vis;
    out["Found"] = !dets.empty();
    out["Count"] = static_cast<int>(dets.size());

    if (dets.empty())
    {
        // 未命中也要写满所有输出终端：Score 记 0，坐标为 -1 便于下游判断
        out["Score"] = 0.0;
        out["X"] = -1.0;
        out["Y"] = -1.0;
        out["Angle"] = 0.0;
        out["Scale"] = 0.0;
        return ToolResult::ToolOk;
    }

    const vfsm::Detection& best = dets.front();
    out["Score"] = static_cast<double>(best.similarity) / 100.0;
    out["X"] = static_cast<double>(best.box.x);
    out["Y"] = static_cast<double>(best.box.y);
    out["Angle"] = static_cast<double>(best.angle);
    out["Scale"] = static_cast<double>(best.scale);
    return ToolResult::ToolOk;
}

void TemplateMatchTool::LoadParam(std::string strFilePath)
{
    (void)strFilePath;
}

void TemplateMatchTool::SaveParam(std::string strFilePath)
{
    (void)strFilePath;
}

std::string TemplateMatchTool::SaveParamsToJson() const
{
    FJsonObject o;

    if (m_template.empty())
    {
        o["template"] = FString();
    }
    else
    {
        std::vector<uchar> buf;
        if (cv::imencode(".png", m_template, buf))
        {
            const FByteArray data(reinterpret_cast<const char*>(buf.data()), static_cast<int>(buf.size()));
            o["template"] = FString::fromLatin1(data.toBase64());
        }
    }

    o["threshold"] = m_threshold;
    o["maxMatches"] = m_maxMatches;

    o["numFeatures"] = m_train.numFeatures;
    o["weakThreshold"] = m_train.weakThreshold;
    o["strongThreshold"] = m_train.strongThreshold;
    o["angleStart"] = m_train.angleStart;
    o["angleEnd"] = m_train.angleEnd;
    o["angleStep"] = m_train.angleStep;
    o["scaleStart"] = m_train.scaleStart;
    o["scaleEnd"] = m_train.scaleEnd;
    o["scaleStep"] = m_train.scaleStep;

    if (m_region)
        o["region"] = FString(m_region->toJson());

    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void TemplateMatchTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();

    // 旧工程的 "method" 字段（cv::matchTemplate 匹配方式）不再使用，忽略即可
    m_threshold = o["threshold"].toDouble(m_threshold);
    m_maxMatches = std::max(1, o["maxMatches"].toInt(m_maxMatches));

    m_train.numFeatures = o["numFeatures"].toInt(m_train.numFeatures);
    m_train.weakThreshold = static_cast<float>(o["weakThreshold"].toDouble(m_train.weakThreshold));
    m_train.strongThreshold = static_cast<float>(o["strongThreshold"].toDouble(m_train.strongThreshold));
    m_train.angleStart = static_cast<float>(o["angleStart"].toDouble(m_train.angleStart));
    m_train.angleEnd = static_cast<float>(o["angleEnd"].toDouble(m_train.angleEnd));
    m_train.angleStep = static_cast<float>(o["angleStep"].toDouble(m_train.angleStep));
    m_train.scaleStart = static_cast<float>(o["scaleStart"].toDouble(m_train.scaleStart));
    m_train.scaleEnd = static_cast<float>(o["scaleEnd"].toDouble(m_train.scaleEnd));
    m_train.scaleStep = static_cast<float>(o["scaleStep"].toDouble(m_train.scaleStep));

    if (o.contains("region"))
    {
        auto g = std::make_unique<Frame2DGraphicRotatedRect>();
        if (g->fromJson(o["region"].toString().toStdString()))
            m_region = std::move(g);
    }

    const FByteArray b64 = o["template"].toString().toLatin1();
    if (!b64.isEmpty())
    {
        const FByteArray raw = FByteArray::fromBase64(b64);
        std::vector<uchar> buf(raw.begin(), raw.end());
        m_template = cv::imdecode(buf, cv::IMREAD_COLOR);
    }
    else
    {
        m_template = cv::Mat();
    }

    m_trained = false;
}

// 参数界面由界面程序集（FrameImageToolsUI）按 typeId 注册，工具侧不含任何 UI 代码。
VF_REGISTER_TOOL_ICON(TemplateMatchTool, "TemplateMatchTool", "模板匹配", "定位", "template-match");
