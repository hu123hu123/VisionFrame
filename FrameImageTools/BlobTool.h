#pragma once
#include "FrameToolBase.h"

#include <opencv2/core.hpp>
#include <vector>

// 单个斑点（连通域）的结果。
struct BlobItem
{
    cv::Rect    box;
    cv::Point2f center;
    double      area{ 0.0 };
};

// Blob 斑点分析（对齐 VisionMaster「斑点分析」模块）：
// 灰度 -> 二值化 -> 连通域 -> 按面积过滤 -> 标注并输出统计。
// 输出：OutputImage（带框与序号）、Count(Int)。面板可读 lastBlobs() 显示明细表。
class BlobTool : public FrameToolBase
{
public:
    BlobTool();
    ~BlobTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    bool otsu() const { return m_otsu; }
    void setOtsu(bool v) { m_otsu = v; }

    double threshold() const { return m_threshold; }
    void   setThreshold(double v) { m_threshold = v; }

    bool inverse() const { return m_inverse; }
    void setInverse(bool v) { m_inverse = v; }

    double minArea() const { return m_minArea; }
    void   setMinArea(double v) { m_minArea = v; }

    double maxArea() const { return m_maxArea; }
    void   setMaxArea(double v) { m_maxArea = v; }

    int  maxCount() const { return m_maxCount; }
    void setMaxCount(int v) { m_maxCount = v; }

    const std::vector<BlobItem>& lastBlobs() const { return m_lastBlobs; }

private:
    bool   m_otsu{ true };
    double m_threshold{ 128.0 };
    bool   m_inverse{ false };
    double m_minArea{ 50.0 };
    double m_maxArea{ 1e9 };
    int    m_maxCount{ 200 };

    std::vector<BlobItem> m_lastBlobs;
};
