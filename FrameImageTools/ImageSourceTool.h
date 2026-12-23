#pragma once
#include "FrameToolBase.h"

// 图像源工具：无输入，输出一个 Image 终端（cv::Mat）。
// 参数：图片文件路径。
class ImageSourceTool : public FrameToolBase
{
public:
    ImageSourceTool();
    ~ImageSourceTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // 参数访问器内联：界面程序集只依赖本头，不链接工具程序集。
    std::string imagePath() const { return m_imagePath; }
    void setImagePath(const std::string& path) { m_imagePath = path; }

private:
    std::string m_imagePath;
};