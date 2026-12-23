#pragma once
#include "FrameToolBase.h"

// 直方图均衡（对齐 VisionMaster「图像增强」里的均衡化）：全局均衡 / CLAHE。
// 彩色图在 YCrCb 的 Y 通道上做，保持色度不变。
class HistogramTool : public FrameToolBase
{
public:
    enum Mode
    {
        Equalize = 0,
        Clahi = 1 // CLAHE（限制对比度的自适应均衡）
    };

    HistogramTool();
    ~HistogramTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    int  mode() const { return m_mode; }
    void setMode(int v) { m_mode = v; }

    double clipLimit() const { return m_clipLimit; }
    void   setClipLimit(double v) { m_clipLimit = v; }

    int  tileSize() const { return m_tileSize; }
    void setTileSize(int v) { m_tileSize = v; }

private:
    int    m_mode{ Clahi };
    double m_clipLimit{ 2.0 };
    int    m_tileSize{ 8 };
};
