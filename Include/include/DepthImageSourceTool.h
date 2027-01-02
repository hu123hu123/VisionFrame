#pragma once
#include "PointCloudToolBase.h"

#include <cstdint>
#include <string>
#include <vector>

// 深度图读取（3D 分类）：把 16U / 32F 单通道深度 PNG 读成 RangeImage，可同时带出对齐彩色图。
//
// 输入：无
// 输出（顺序）：OutputImage(RangeImage) → ColorImage(Image，默认隐藏，仅 colorPath 非空时声明)
//   → ValidPixels(Int，默认隐藏，非 NaN 像素数)。
// 参数（全显式，不静默猜尺度）：
//   depthPath/colorPath：深度图与对齐彩色图路径（不收相对路径，宿主已按软件目录解析）；
//   model{ScaleOffset=0,Pinhole=1}：坐标模型。ScaleOffset 用 xScale/yScale/xOffset/yOffset，
//     Pinhole 用 fx/fy/cx/cy；
//   zScale/zOffset：depth(米) = raw * zScale + zOffset（8U/16U 必须给 zScale，否则报错）；
//   invalidRaw：等于该原始值的像素记为无效（NaN）；
//   coordinateSpace：写入深度图的坐标空间名。
// 数值规则：32F 直接作为 Z（NaN 保留）；16U/8U 按 zScale/zOffset 换算，raw==invalidRaw 为 NaN；
//   其它位深/多通道一律报错。timestamp 本批恒 0、frameId 每次成功读取自增（sidecar 属 P1-06）。
// 注意：GetTerminals 只依赖已加载参数（契约 §7.3.6）——面板改了 colorPath 必须 notifyPortsChanged()。
class DepthImageSourceTool : public PointCloudToolBase
{
public:
    enum Model { ModelScaleOffset = 0, ModelPinhole = 1 };

    DepthImageSourceTool();
    ~DepthImageSourceTool() override;

    std::string ToolName() override { return "DepthImageSourceTool"; }
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in,
                       std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;
    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    const std::string& depthPath() const { return m_depthPath; }
    void setDepthPath(const std::string& v) { m_depthPath = v; }
    const std::string& colorPath() const { return m_colorPath; }
    void setColorPath(const std::string& v) { m_colorPath = v; }
    int model() const { return m_model; }               void setModel(int v) { m_model = v; }
    double xScale() const { return m_xScale; }          void setXScale(double v) { m_xScale = v; }
    double yScale() const { return m_yScale; }          void setYScale(double v) { m_yScale = v; }
    double xOffset() const { return m_xOffset; }        void setXOffset(double v) { m_xOffset = v; }
    double yOffset() const { return m_yOffset; }        void setYOffset(double v) { m_yOffset = v; }
    double fx() const { return m_fx; }                  void setFx(double v) { m_fx = v; }
    double fy() const { return m_fy; }                  void setFy(double v) { m_fy = v; }
    double cx() const { return m_cx; }                  void setCx(double v) { m_cx = v; }
    double cy() const { return m_cy; }                  void setCy(double v) { m_cy = v; }
    double zScale() const { return m_zScale; }          void setZScale(double v) { m_zScale = v; }
    double zOffset() const { return m_zOffset; }        void setZOffset(double v) { m_zOffset = v; }
    double invalidRaw() const { return m_invalidRaw; }  void setInvalidRaw(double v) { m_invalidRaw = v; }
    const std::string& coordinateSpace() const { return m_coordinateSpace; }
    void setCoordinateSpace(const std::string& v) { m_coordinateSpace = v; }

private:
    std::string m_depthPath;
    std::string m_colorPath;
    int m_model{ ModelScaleOffset };
    double m_xScale{ 0.0 };
    double m_yScale{ 0.0 };
    double m_xOffset{ 0.0 };
    double m_yOffset{ 0.0 };
    double m_fx{ 0.0 };
    double m_fy{ 0.0 };
    double m_cx{ 0.0 };
    double m_cy{ 0.0 };
    double m_zScale{ 0.0 };
    double m_zOffset{ 0.0 };
    double m_invalidRaw{ 0.0 };
    std::string m_coordinateSpace{ "Sensor3D" };
    uint64_t m_frameId{ 0 };
};
