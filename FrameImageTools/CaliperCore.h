#pragma once

// =============================================================================
// CaliperCore —— 卡尺公共算法（纯 OpenCV，零 Qt）
//
// 直线卡尺：沿搜索矩形长边均布 N 个卡齿 → 每齿沿垂直方向取 1D 灰度剖面
//           （双线性亚像素）→ 平滑 → 一阶差分 → 按极性/阈值/选择规则取边点
//           （抛物线亚像素精修）→ 去粗差 → 总体最小二乘拟合直线。
// 圆弧卡尺：扇环内沿半径方向均布卡齿 → 径向剖面同上找边 → 边点 RANSAC 精修拟合圆。
//
// 供 LineFindTool / CircleFindTool / EdgeFindTool 共用；坐标=图像像素坐标。
// =============================================================================

#include <opencv2/core.hpp>
#include <vector>

namespace vfcaliper {

struct EdgePoint
{
    double x{ 0.0 };
    double y{ 0.0 };
    bool   ok{ false };
};

struct LineResult
{
    bool ok{ false };
    std::vector<EdgePoint> edges; // 每齿一个（ok=false 表示该齿未找到边）
    double x1{ 0 }, y1{ 0 }, x2{ 0 }, y2{ 0 }; // 拟合直线段（端点取边点范围）
    double angleDeg{ 0.0 };   // 直线方向角（-90~90，度）
    double offset{ 0.0 };     // 直线相对卡尺中心的法向偏移（像素）
};

struct CircleResult
{
    bool ok{ false };
    std::vector<EdgePoint> edges;
    double cx{ 0 }, cy{ 0 }, radius{ 0 };
};

// 8U/8UC3/8UC4/其它深度 → 灰度 CV_8UC1
cv::Mat toGray8(const cv::Mat& src);

// 直线卡尺：
//   cx,cy    搜索矩形中心
//   length   沿搜索方向的长度（卡齿分布范围）
//   depth    垂直搜索方向的采样深度
//   rotDeg   搜索方向与 +X 轴夹角（度，图像坐标 y 向下）
//   teeth    卡齿数量（>=1）
//   polarity 0=任意 1=由暗到亮 2=由亮到暗
//   threshold 梯度阈值（灰度/像素，0=自动取 8）
//   edgeSelect 0=沿搜索方向第一个 1=最后一个 2=最强
LineResult findLine(const cv::Mat& gray, double cx, double cy, double length, double depth,
                    double rotDeg, int teeth, int polarity, double threshold, int edgeSelect);

// 圆弧卡尺：
//   cx,cy 圆心；rInner,rOuter 扇环内外半径；startDeg/sweepDeg 起始角/扫掠角
CircleResult findCircle(const cv::Mat& gray, double cx, double cy, double rInner, double rOuter,
                        double startDeg, double sweepDeg, int teeth, int polarity,
                        double threshold, int edgeSelect);

} // namespace vfcaliper
