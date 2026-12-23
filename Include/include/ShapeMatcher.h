#pragma once

// 形状模板匹配（shape-based matching / LINEMOD）算法核心。
//
// 移植自 https://github.com/meiqua/shape_based_matching （BSD-2-Clause,
// Copyright (c) 2018），原算法见 "Gradient Response Maps for Real-Time Detection
// of Textureless Objects"（Hinterstoisser et al.）。
// 与原实现的差异：
//   1. 去掉 MIPP，热点累加改用 OpenCV universal intrinsics（SSE/AVX2/NEON 同一份代码）；
//   2. 不提供 FileStorage 模板读写：模板由「模板图 + 训练参数」重建，
//      工程持久化只需保存这两样，避免特征文件与参数不同步；
//   3. 多角度由特征点旋转派生（不重复重采样图像），多尺度按缩放后重提特征；
//   4. match() 自行把输入 padding 到各层步长的整数倍，调用方无需预裁剪图像。
//
// 思路：只用梯度方向（而非边缘）做相似度。模板在梯度响应图上按方向量化成
// label（8 个方向桶），每个 label 预计算一张「扩散后响应图」，再按 T×T 网格
// 线性化内存，使得模板卷积退化为对内存的连续累加——这是它能实时匹配上千个
// 模板的原因。

#include <opencv2/core.hpp>

#include <string>
#include <vector>

namespace vfsm {

// 训练参数。角度/尺度范围写「起止相等」表示该维度不遍历。
struct TrainParams
{
    int   numFeatures     = 63;    // 最细层提取的特征点数（<64 走 8 位累加快路径）
    float weakThreshold   = 30.f;  // 梯度幅度弱阈值：低于此值不参与方向量化
    float strongThreshold = 60.f;  // 特征点强阈值：只有超过它才可能被选为特征
    float angleStart      = 0.f;   // 旋转范围（度）
    float angleEnd        = 0.f;
    float angleStep       = 1.f;
    float scaleStart      = 1.f;   // 缩放范围
    float scaleEnd        = 1.f;
    float scaleStep       = 0.1f;
};

// 一个特征点：模板内坐标 + 量化方向 label（0..7）+ 原始梯度方向
struct Feature
{
    int   x = 0;
    int   y = 0;
    int   label = 0;
    float theta = 0.f;
};

// 金字塔某一层的模板：crop 后的宽高、相对原模板的左上角偏移、特征点
struct TemplateLevel
{
    int   width = 0;
    int   height = 0;
    int   tl_x = 0;
    int   tl_y = 0;
    int   pyramidLevel = 0;
    std::vector<Feature> features;
};

using TemplatePyramid = std::vector<TemplateLevel>; // 下标 = 金字塔层

// 一次检测结果
struct Detection
{
    cv::Rect2f  box;              // 命中模板的轴对齐包围盒（搜索图像素坐标）
    cv::Point2f center;           // 目标中心
    cv::Size2f  baseSize;         // 该模板 0° 时的裁剪尺寸——配 angle 画贴合目标的旋转框
    float       similarity = 0.f; // 0..100，越高越像
    float       angle = 0.f;      // 命中的模板角度（度）
    float       scale = 1.f;      // 命中的模板尺度
};

// 形状模板匹配器：train() 一次性训练，match() 可反复调用（线程不安全，需各自实例）。
class ShapeMatcher
{
public:
    ShapeMatcher();
    ~ShapeMatcher();
    ShapeMatcher(const ShapeMatcher&) = delete;
    ShapeMatcher& operator=(const ShapeMatcher&) = delete;

    // 用模板图训练。templ 支持单通道或三通道；mask 可空（默认整幅图有效）。
    // 失败不抛异常，返回 false 并可用 error() 取原因。
    bool train(const cv::Mat& templ, const TrainParams& params, const cv::Mat& mask = cv::Mat());

    bool empty() const { return m_templates.empty(); }
    void clear();

    int  pyramidLevels() const { return static_cast<int>(m_T.size()); }
    int  templateCount() const { return static_cast<int>(m_templates.size()); }
    int  featureCount() const;                     // 基准模板最细层的特征点数
    const std::string& error() const { return m_error; }
    const TrainParams& params() const { return m_params; }

    // 在 src 上匹配。threshold 为相似度阈值（0..100），maxMatches<=0 表示不限。
    // 返回按相似度降序、已做重叠抑制的检测结果；未命中返回空。
    std::vector<Detection> match(const cv::Mat& src, float threshold, int maxMatches = 0) const;

    // 训练预览：基准模板最细层的特征点坐标（模板图像素坐标，已加 tl 偏移）。
    std::vector<cv::Point2f> previewFeatures() const;

private:
    struct TemplateEntry
    {
        TemplatePyramid pyramid;
        cv::Size2f baseSize;   // 该尺度下 0° 模板的裁剪尺寸
        float angle = 0.f;
        float scale = 1.f;
    };

    // 响应图金字塔：level → [0]=方向响应图，内层为 8 个 label 的线性化内存
    using LinearMemories = std::vector<cv::Mat>;
    using LinearMemoryPyramid = std::vector<LinearMemories>;

    bool addTemplate(const cv::Mat& src, const cv::Mat& mask, int numFeatures, float angle, float scale);
    bool addTemplateRotated(int zeroIndex, float theta, cv::Point2f center);

    void buildLinearMemories(const cv::Mat& src, LinearMemoryPyramid& lmPyramid,
                             std::vector<cv::Size>& sizes) const;

    void matchOneTemplate(const LinearMemoryPyramid& lmPyramid, const std::vector<cv::Size>& sizes,
                          const TemplateEntry& entry, float threshold,
                          std::vector<Detection>& out) const;

    std::vector<int>     m_T;          // 各层步长（默认 4、8）
    std::vector<TemplateEntry> m_templates;
    TrainParams          m_params;
    std::string          m_error;
};

// 把「起止步长」展开成序列，含端点（角度循环到 360° 时不含重复端点）。
std::vector<float> expandRange(float start, float end, float step);

} // namespace vfsm
