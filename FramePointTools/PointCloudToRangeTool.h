#pragma once
#include "PointCloudToolBase.h"
#include "RangeImage.h"

#include <string>
#include <vector>

// 点云 → 深度图转换器（3D 分类；对齐 VisionPro Cog3DRangeImageConverter 的 ScaleOffset 栅格化部分）。
// 定位：给需要深度图输入的链路显式产生 RangeImage（14 对照路、P1-02 的深度域算法），
// 不是点云进入 3D 工具的唯一通路——5 主工具另有 InputCloud 直连入口（无栅格损失）。
// 输入：Input(PointCloud，必填)
// 输出（顺序）：OutputImage(RangeImage) → Width(Int) → Height(Int) → ValidPixels(Int，默认隐藏)
// 参数（全部显式，不做任何隐式尺度推断）：
//   xScale/yScale（米/像素）、xOffset/yOffset（米）：X = xOffset + u*xScale，Y = yOffset + v*yScale；
//     xScale/yScale 为 0 直接报错；width/height <= 0 时按投影上界自动推导。
//   zScale/zOffset（米/原始单位）：写入结果深度图的量化信息，导出 16 位时用于还原 raw。
//   invalidRaw、coordinateSpace：透传进深度图元数据。
// 同像素多点竞争策略固定取最小 Z（相机视线上的最近可见面，= FRangeImage::fromPointCloud 默认），
// 故障/重叠点由调用方用更细的栅格规避（FarthestZ/MeanZ 留 P1-02）。
class PointCloudToRangeTool : public PointCloudToolBase
{
public:
    PointCloudToRangeTool();
    ~PointCloudToRangeTool() override;

    std::string ToolName() override { return "PointCloudToRangeTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    double xScale() const { return m_xScale; }          void setXScale(double v) { m_xScale = v; }
    double yScale() const { return m_yScale; }          void setYScale(double v) { m_yScale = v; }
    double xOffset() const { return m_xOffset; }        void setXOffset(double v) { m_xOffset = v; }
    double yOffset() const { return m_yOffset; }        void setYOffset(double v) { m_yOffset = v; }
    double zScale() const { return m_zScale; }          void setZScale(double v) { m_zScale = v; }
    double zOffset() const { return m_zOffset; }        void setZOffset(double v) { m_zOffset = v; }
    double invalidRaw() const { return m_invalidRaw; }  void setInvalidRaw(double v) { m_invalidRaw = v; }
    const std::string& coordinateSpace() const { return m_coordinateSpace; }
    void setCoordinateSpace(const std::string& v) { m_coordinateSpace = v; }
    int width() const { return m_width; }               void setWidth(int v) { m_width = v; }   // <=0 = 自动推导
    int height() const { return m_height; }             void setHeight(int v) { m_height = v; } // <=0 = 自动推导

private:
    double m_xScale{ 0.0 };
    double m_yScale{ 0.0 };
    double m_xOffset{ 0.0 };
    double m_yOffset{ 0.0 };
    double m_zScale{ 0.0 };
    double m_zOffset{ 0.0 };
    double m_invalidRaw{ 0.0 };
    std::string m_coordinateSpace{ "Sensor3D" };
    int m_width{ 0 };
    int m_height{ 0 };
};
