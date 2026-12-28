#pragma once
#include "PointCloudToolBase.h"
#include "PointCloud.h"
#include "Frame3DGraphic.h"

#include <memory>

// 3D 直线卡尺（3D 分类）：在点云上按 3D 卡尺搜索框逐齿沿深度方向找最外侧点，
// 去粗差后拟合 3D 直线。搜索框/方向/卡齿都在工具内的 LineCaliper3D 图形上（图形契约）。
// 输入：Input(PointCloud)；输出：EdgeCount(Int)、DirX/DirY/DirZ(Double，拟合直线方向)。
class PointCloudLineCaliperTool : public PointCloudToolBase
{
public:
    PointCloudLineCaliperTool();
    ~PointCloudLineCaliperTool() override;

    std::string ToolName() override { return "PointCloudLineCaliperTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string) override {}
    void SaveParam(std::string) override {}
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // 图形契约：唯一可编辑图形 = 3D 直线卡尺
    int get3DGraphicCount() const override { return 1; }
    Frame3DGraphicBase* get3DGraphicBase(int index) const override;
    void set3DGraphicBase(int index, Frame3DGraphicBase* g) override;

    Frame3DGraphicLineCaliper* caliper() const;
    int lastEdgeCount() const { return m_edgeCount; }

private:
    std::unique_ptr<Frame3DGraphicBase> m_graphic;
    int m_edgeCount{ 0 };
};
