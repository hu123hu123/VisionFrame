#pragma once
#include "FrameToolBase.h"

#include <opencv2/core.hpp>
#include <vector>

// 直线查找（对齐 VisionMaster「直线查找」模块）：ROI 内 Canny + 概率霍夫，取最长直线。
// 输出：OutputImage（画线）、LineCount(Int)、Angle(Double，最长线角度)。
class LineFindTool : public FrameToolBase
{
public:
    LineFindTool();
    ~LineFindTool() override;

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

    double cannyLow() const { return m_cannyLow; }
    void   setCannyLow(double v) { m_cannyLow = v; }
    double cannyHigh() const { return m_cannyHigh; }
    void   setCannyHigh(double v) { m_cannyHigh = v; }
    int    houghThreshold() const { return m_houghThreshold; }
    void   setHoughThreshold(int v) { m_houghThreshold = v; }
    double minLineLength() const { return m_minLength; }
    void   setMinLineLength(double v) { m_minLength = v; }
    double maxLineGap() const { return m_maxGap; }
    void   setMaxLineGap(double v) { m_maxGap = v; }
    int    maxLines() const { return m_maxLines; }
    void   setMaxLines(int v) { m_maxLines = v; }

    int    lastLineCount() const { return static_cast<int>(m_lines.size()); }
    double lastAngle() const { return m_angle; }

private:
    double m_cannyLow{ 50.0 };
    double m_cannyHigh{ 150.0 };
    int    m_houghThreshold{ 80 };
    double m_minLength{ 40.0 };
    double m_maxGap{ 10.0 };
    int    m_maxLines{ 20 };

    FRect m_roi;
    std::vector<cv::Vec4i> m_lines;
    double m_angle{ 0.0 };
};
