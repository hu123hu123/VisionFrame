#pragma once

#include <memory>

#include <opencv2/core.hpp>

#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include "PointCloud.h"
#include "Plane3D.h"
#include "FrameToolBase.h"

// FPointCloud（公开 ABI）与 pcl::PointCloud<pcl::PointXYZ>（算法内部）的互转。
// 注意：第一批 3D 工具的算法不保留颜色，转换后 rgb 为空。
namespace cloudutil
{
using PclCloud = pcl::PointCloud<pcl::PointXYZ>;

// 输入：终端载荷（shared_ptr<const FPointCloud>），空指针返回空云。
PclCloud::Ptr toPcl(const FPointCloudPtr& src);

// 输出：过滤掉非有限点（NaN/Inf），避免下游算法把脏点带进去。
FPointCloudPtr fromPcl(const PclCloud& src);

// 从 std::map 的输入终端里取点云；取不到/类型不符/空云返回 false。
bool fetchCloud(const NodeData& data, FPointCloudPtr* out);

// 失败原因拼接：把 PCL 标准错误里的空行去掉，只留有用信息。
std::string trimError(const std::string& s);

// 最小二乘平面拟合（PCA 协方差）：输出质心、单位法向、均方根距离与最大绝对距离。
struct PlaneFit
{
    double centroid[3]{ 0, 0, 0 };
    double normal[3]{ 0, 0, 1 };
    double rms{ 0.0 };
    double maxDist{ 0.0 };
    bool   valid{ false };
};
PlaneFit fitPlaneLS(const PclCloud& src);

// 仅用下标子集做最小二乘平面拟合（RANSAC 内点重拟合）。
PlaneFit fitPlaneSubsetLS(const PclCloud& src, const std::vector<int>& indices);

// PlaneFit → FPlane3D（法向单位化，offset = -n·centroid）。
FPlane3D planeFromFit(const PlaneFit& fit);

// 终端取平面：终端载荷 std::any<FPlane3DPtr>，失败返回 false。
bool fetchPlane(const NodeData& data, FPlane3D* out);
FPlane3DPtr makePlanePtr(const FPlane3D& p);

// 估计点云邻域间距（中位数最近邻距离）：抽样若干点暴力最近邻，用作像素/栅格边长。
double estimateSpacing(const PclCloud& src);

// 有序序列分位数（线性插值，q∈[0,1]；空集返回 0）。
double quantileSorted(const std::vector<double>& sorted, double q);

// 点云平面投影到 XY 栅格后按 ZLookupMethod 取 Z，生成规则栅格点云（对应 VP 的 Area 拟合输入）：
//   zLookup: 0=SinglePixel(格内离格心最近点) 1=NeighborhoodMedian 2=Neighborhood(均值)
//   winX/winY: 邻域窗口像素数（Neighborhood* 时使用，至少 1）
bool pixelateXY(const PclCloud& src, double pixelSize, int zLookup, int winX, int winY, PclCloud& out);

// 取 PCL 点云坐标轴范围：min[3] / max[3]。
void boundsOf(const PclCloud& src, double mn[3], double mx[3]);

// 点是否落在 XY 平面仿射矩形内（中心 cx/cy、局部边长 sideX/sideY、绕 Z 旋转 rotDeg 度）。
// 对应 VisionPro 的 CogRectangleAffine 映射到点云 XY 平面。
bool inRectXY(double x, double y, double cx, double cy, double sideX, double sideY, double rotDeg);

// 仿射矩形（XY 平面）四角点：x y 各 4 点，顺序 (-,-) (+,-) (+,+) (-,+)。
void rectXYCorners(double cx, double cy, double sideX, double sideY, double rotDeg, double out[8]);

// RANSAC 平面拟合：返回归一化平面 a*x+b*y+c*z+d=0（法向 c 取正，必要时整体翻号）。
// probability 对应 VisionPro RobustFitParameters.Assurance（区间 (0,1]，默认 0.99）。
struct PlaneModel
{
    double a{ 0 }, b{ 0 }, c{ 1 }, d{ 0 };
    bool   valid{ false };
};
PlaneModel fitPlaneRansac(const PclCloud& src, double distThreshold, int maxIter, double probability = 0.99);

// Jet 色带映射：t∈[0,1] → RGB（与宿主点云视窗/高度图配色一致）。
void jetColor(double t, uint8_t& r, uint8_t& g, uint8_t& b);
} // namespace cloudutil
