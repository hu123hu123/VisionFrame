#pragma once

#include <memory>

#include <opencv2/core.hpp>

#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include "PointCloud.h"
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

// 取 PCL 点云坐标轴范围：min[3] / max[3]。
void boundsOf(const PclCloud& src, double mn[3], double mx[3]);

// RANSAC 平面拟合：返回归一化平面 a*x+b*y+c*z+d=0（法向 c 取正，必要时整体翻号）。
struct PlaneModel
{
    double a{ 0 }, b{ 0 }, c{ 1 }, d{ 0 };
    bool   valid{ false };
};
PlaneModel fitPlaneRansac(const PclCloud& src, double distThreshold, int maxIter);

// Jet 色带映射：t∈[0,1] → RGB（与宿主点云视窗/高度图配色一致）。
void jetColor(double t, uint8_t& r, uint8_t& g, uint8_t& b);

// 伪彩图（俯视 XY 投影，CV_8UC3 BGR）：有点云颜色（rgb）用原色，否则按 Z 高度 Jet 色带。
// 图像尺寸随点数与 XY 包围盒自适应（长边 96~512 px），深色背景。供 3D 结果交给「格式化」叠字。
cv::Mat renderColorImage(const FPointCloud& cloud, int* outWidth = nullptr, int* outHeight = nullptr);

// 给工具追加统一的 ColorImage(Image) 输出终端（3D 结果的伪彩图显示）。
void addColorImagePort(std::vector<FTerminal>& ports);
} // namespace cloudutil
