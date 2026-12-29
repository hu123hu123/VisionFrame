#include "CloudToHeightTool.h"
#include "FJson.h"
#include "CloudUtil.h"
#include "FrameToolPlugin.h"


#include <opencv2/core.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

CloudToHeightTool::CloudToHeightTool() = default;
CloudToHeightTool::~CloudToHeightTool() = default;

void CloudToHeightTool::GetTerminals(std::vector<FTerminal>& ports) const
{
    ports.clear();
    FTerminal in;
    in.name = "Input";
    in.type = PinType::PointCloud;
    in.isInput = true;
    ports.push_back(in);

    FTerminal h;
    h.name = "HeightImage";
    h.type = PinType::Image;
    h.isInput = false;
    ports.push_back(h);

    FTerminal gw;
    gw.name = "GridWidth";
    gw.type = PinType::Int;
    gw.isInput = false;
    ports.push_back(gw);

    FTerminal gh;
    gh.name = "GridHeight";
    gh.type = PinType::Int;
    gh.isInput = false;
    ports.push_back(gh);

    FTerminal mz;
    mz.name = "MinZ";
    mz.type = PinType::Double;
    mz.isInput = false;
    mz.visibleByDefault = false;
    ports.push_back(mz);

    FTerminal xz;
    xz.name = "MaxZ";
    xz.type = PinType::Double;
    xz.isInput = false;
    xz.visibleByDefault = false;
    ports.push_back(xz);
}

ToolResult CloudToHeightTool::execute()
{
    std::map<std::string, NodeData> in, out;
    return execute(in, out);
}

ToolResult CloudToHeightTool::execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out)
{
    out.clear();
    m_lastError.clear();

    FPointCloudPtr src;
    const auto it = in.find("Input");
    if (it == in.end() || !cloudutil::fetchCloud(it->second, &src))
    {
        m_lastError = "输入终端没有点云数据";
        return ToolResult::ToolError;
    }
    if (!(m_resolution > 0.0))
    {
        m_lastError = "分辨率必须大于 0";
        return ToolResult::ToolError;
    }

    const size_t n = src->size();
    double xmin = std::numeric_limits<double>::max(), xmax = -xmin;
    double ymin = xmin, ymax = -xmin;
    double zmin = xmin, zmax = -xmin;
    for (size_t i = 0; i < n; ++i)
    {
        const double x = src->x(i), y = src->y(i), z = src->z(i);
        xmin = std::min(xmin, x); xmax = std::max(xmax, x);
        ymin = std::min(ymin, y); ymax = std::max(ymax, y);
        zmin = std::min(zmin, z); zmax = std::max(zmax, z);
    }

    const double res = m_resolution;
    const int cols = static_cast<int>(std::floor((xmax - xmin) / res)) + 1;
    const int rows = static_cast<int>(std::floor((ymax - ymin) / res)) + 1;
    if (cols <= 0 || rows <= 0)
    {
        m_lastError = "点云范围无效，无法生成高度图";
        return ToolResult::ToolError;
    }
    if (cols > 8192 || rows > 8192 || static_cast<long long>(cols) * rows > 64LL * 1024 * 1024)
    {
        m_lastError = "高度图过大（" + std::to_string(cols) + "×" + std::to_string(rows) +
                      "），请增大分辨率";
        return ToolResult::ToolError;
    }

    cv::Mat height = cv::Mat::zeros(rows, cols, CV_32FC1);
    cv::Mat occupied(rows, cols, CV_8UC1, cv::Scalar(0));
    std::vector<float> best(static_cast<size_t>(cols) * rows, -std::numeric_limits<float>::max());
    for (size_t i = 0; i < n; ++i)
    {
        const int c = static_cast<int>(std::floor((src->x(i) - xmin) / res));
        const int r = static_cast<int>(std::floor((src->y(i) - ymin) / res));
        if (c < 0 || c >= cols || r < 0 || r >= rows)
            continue;
        const float z = src->z(i);
        float& cell = best[static_cast<size_t>(r) * cols + c];
        if (z > cell)
        {
            cell = z;
            occupied.at<uint8_t>(r, c) = 1;
        }
    }

    for (int r = 0; r < rows; ++r)
    {
        float* hrow = height.ptr<float>(r);
        const float* brow = &best[static_cast<size_t>(r) * cols];
        const uint8_t* orow = occupied.ptr<uint8_t>(r);
        for (int c = 0; c < cols; ++c)
        {
            if (orow[c])
                hrow[c] = brow[c];
        }
    }

    out["HeightImage"] = height;
    out["GridWidth"] = cols;
    out["GridHeight"] = rows;
    out["MinZ"] = zmin;
    out["MaxZ"] = zmax;
    return ToolResult::ToolOk;
}

void CloudToHeightTool::LoadParam(std::string) {}
void CloudToHeightTool::SaveParam(std::string) {}

std::string CloudToHeightTool::SaveParamsToJson() const
{
    FJsonObject o;
    o["resolution"] = m_resolution;
    return FJsonDocument(o).toJson(FJsonDocument::Compact).toStdString();
}

void CloudToHeightTool::LoadParamsFromJson(const std::string& json)
{
    const FJsonObject o = FJsonDocument::fromJson(FByteArray::fromStdString(json)).object();
    m_resolution = o["resolution"].toDouble(m_resolution);
}

VF_REGISTER_TOOL_ICON(CloudToHeightTool, "CloudToHeightTool", "点云转高度图", "3D", "cloud-height");
