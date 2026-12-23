#pragma once
#include "FrameToolBase.h"

// 图像截取工具：按 ROI（图像像素坐标）裁剪输入图像。
// ROI 值经 FrameToolBase 的 getRoiRect/setRoiRect 契约与宿主显示视图双向同步，
// 工具自身不依赖任何视图类。
class ImageShotTool : public FrameToolBase
{
public:
    ImageShotTool();
    ~ImageShotTool() override;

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

private:
    FRect m_roiRect;      // 当前 ROI（图像像素坐标），invalid 表示未设置
};
