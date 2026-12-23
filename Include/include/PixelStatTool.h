#pragma once
#include "FrameToolBase.h"

// 像素统计（对齐 VisionMaster「像素统计」模块）：ROI 内灰度均值 / 标准差 / 最值。
// 输出：OutputImage（原图叠标注）、Mean、StdDev、Min、Max（Double）、PixelCount（Int）。
class PixelStatTool : public FrameToolBase
{
public:
    PixelStatTool();
    ~PixelStatTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    bool getRoiRect(FRect* out) const override;
    void setRoiRect(const FRect& r) override;

    double lastMean() const { return m_mean; }
    double lastStdDev() const { return m_stdDev; }
    double lastMin() const { return m_min; }
    double lastMax() const { return m_max; }

private:
    FRect  m_roi;      // invalid 表示全图
    double m_mean{ 0.0 };
    double m_stdDev{ 0.0 };
    double m_min{ 0.0 };
    double m_max{ 0.0 };
};
