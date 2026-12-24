#include "PointCloudCompareTool.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <pcl/kdtree/kdtree_flann.h>

#include <vector>

PointCloudCompareTool::PointCloudCompareTool() = default;
PointCloudCompareTool::~PointCloudCompareTool() = default;

void PointCloudCompareTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    for (const char* name : { "Reference", "Test" })
    {
        FTerminal in;
        in.name = name;
        in.type = PinType::PointCloud;
        in.isInput = true;
        ports.push_back(in);
    }

    FTerminal out;
    out.name = "Output";
    out.type = PinType::PointCloud;
    out.isInput = false;
    ports.push_back(out);

    for (const char* name : { "MaxDeviation", "MeanDeviation" })
    {
        FTerminal t;
        t.name = name;
        t.type = PinType::Double;
        t.isInput = false;
        ports.push_back(t);
    }
    FTerminal ng;
    ng.name = "NgCount";
    ng.type = PinType::Int;
    ng.isInput = false;
    ports.push_back(ng);

    FTerminal res;
    res.name = "Result";
    res.type = PinType::Bool;
    res.isInput = false;
    ports.push_back(res);
    cloudutil::addColorImagePort(ports);
}

ToolResult PointCloudCompareTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult PointCloudCompareTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    FPointCloudPtr ref, test;
    const auto ir = in.find("Reference");
    const auto it = in.find("Test");
    if (ir == in.end() || !cloudutil::fetchCloud(ir->second, &ref))
    {
        m_lastError = "输入终端 Reference 没有点云数据";
        return ToolResult::ToolError;
    }
    if (it == in.end() || !cloudutil::fetchCloud(it->second, &test))
    {
        m_lastError = "输入终端 Test 没有点云数据";
        return ToolResult::ToolError;
    }
    if (!(m_threshold > 0.0))
    {
        m_lastError = "偏差阈值必须大于 0";
        return ToolResult::ToolError;
    }

    try
    {
        const auto refPcl = cloudutil::toPcl(ref);
        const auto testPcl = cloudutil::toPcl(test);
        pcl::KdTreeFLANN<pcl::PointXYZ> tree;
        tree.setInputCloud(refPcl);

        auto dst = std::make_shared<FPointCloud>();
        const size_t n = testPcl->size();
        dst->xyz.reserve(n * 3);
        dst->rgb.reserve(n * 3);

        double maxDev = 0.0, sumDev = 0.0;
        int ng = 0;
        std::vector<int> idx(1);
        std::vector<float> distSq(1);
        for (const pcl::PointXYZ& p : testPcl->points)
        {
            double dev = 0.0;
            if (tree.nearestKSearch(p, 1, idx, distSq) > 0)
                dev = std::sqrt(static_cast<double>(std::max(0.0f, distSq[0])));
            maxDev = std::max(maxDev, dev);
            sumDev += dev;

            const bool bad = dev > m_threshold;
            if (bad)
                ++ng;
            dst->xyz.push_back(p.x);
            dst->xyz.push_back(p.y);
            dst->xyz.push_back(p.z);
            // 合格=绿，NG=红（点云视窗选「原始颜色」着色可见）
            dst->rgb.push_back(bad ? 230 : 60);
            dst->rgb.push_back(bad ? 60 : 190);
            dst->rgb.push_back(bad ? 60 : 90);
        }

        out["Output"] = FPointCloudPtr(dst);
        out["ColorImage"] = cloudutil::renderColorImage(*dst);
        out["MaxDeviation"] = maxDev;
        out["MeanDeviation"] = n > 0 ? sumDev / static_cast<double>(n) : 0.0;
        out["NgCount"] = ng;
        out["Result"] = (ng == 0);
        return ToolResult::ToolOk;
    }
    catch (const std::exception& e)
    {
        m_lastError = std::string("点云比对失败：") + cloudutil::trimError(e.what());
        return ToolResult::ToolError;
    }
}

void PointCloudCompareTool::LoadParam(std::string) {}
void PointCloudCompareTool::SaveParam(std::string) {}

std::string PointCloudCompareTool::SaveParamsToJson() const
{
    QJsonObject o;
    o["threshold"] = m_threshold;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

void PointCloudCompareTool::LoadParamsFromJson(const std::string& json)
{
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    m_threshold = o["threshold"].toDouble(m_threshold);
}

VF_REGISTER_TOOL_ICON(PointCloudCompareTool, "PointCloudCompareTool", "点云比对", "3D", "cloud-compare");
