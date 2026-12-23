#include "ShapeMatcher.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

// 本文件是对 meiqua/shape_based_matching 中 line2Dup.cpp 的移植（BSD-2-Clause,
// Copyright (c) 2018）。算法段落保持与原实现一致，仅移除 MIPP 依赖：
// 热点循环改用 OpenCV universal intrinsics，非 SIMD 平台自动退化为标量。

namespace vfsm {
namespace {

constexpr int kDirections = 8;         // 量化方向数
constexpr int kNeighborThreshold = 5;  // 3x3 邻域内少数服从多数的票数门槛
constexpr int kNmsKernel = 5;          // 特征点非极大抑制窗口

// 单方向位相对模板 label 的相似度贡献：同向 4，相邻桶 3，其余 0。
// 这是原实现 SIMILARITY_LUT 的生成规则（已逐项核对），动态生成避免手抄 256 项。
inline int directionScore(int label, int dir)
{
    const int d = std::abs(label - dir);
    const int circular = std::min(d, kDirections - d);
    if (circular == 0)
        return 4;
    if (circular == 1)
        return 3;
    return 0;
}

// 布局：每个模板方向 label 占 32 项，前 16 项索引低 4 位的组合（方向 0..3），
// 后 16 项索引高 4 位（方向 4..7），与扩散图的 lsb4/msb4 拆半一致。
const unsigned char* similarityLut()
{
    static unsigned char lut[256];
    static const bool ready = []() {
        for (int label = 0; label < kDirections; ++label)
        {
            unsigned char* base = lut + 32 * label;
            for (int mask = 0; mask < 16; ++mask)
            {
                int low = 0, high = 0;
                for (int b = 0; b < 4; ++b)
                {
                    if (mask & (1 << b))
                    {
                        low = std::max(low, directionScore(label, b));
                        high = std::max(high, directionScore(label, b + 4));
                    }
                }
                base[mask] = static_cast<unsigned char>(low);
                base[16 + mask] = static_cast<unsigned char>(high);
            }
        }
        return true;
    }();
    (void)ready;
    return lut;
}

// 量化方向（单一置位）-> label
inline int getLabel(int quantized)
{
    switch (quantized)
    {
    case 1:   return 0;
    case 2:   return 1;
    case 4:   return 2;
    case 8:   return 3;
    case 16:  return 4;
    case 32:  return 5;
    case 64:  return 6;
    case 128: return 7;
    default:  return -1;
    }
}

/****************************************************************************************\
*                                    梯度方向量化                                       *
\****************************************************************************************/

// 把梯度方向量化为 8 个方向桶，并用 3x3 邻域投票压制噪声方向。
void hysteresisGradient(const cv::Mat& magnitude, cv::Mat& quantizedAngle,
                        const cv::Mat& angle, float threshold)
{
    cv::Mat_<unsigned char> quantizedUnfiltered;
    angle.convertTo(quantizedUnfiltered, CV_8U, 16.0 / 360.0);

    // 首末行/列置零，避免边界上的方向随机
    std::memset(quantizedUnfiltered.ptr(), 0, quantizedUnfiltered.cols);
    std::memset(quantizedUnfiltered.ptr(quantizedUnfiltered.rows - 1), 0, quantizedUnfiltered.cols);
    for (int r = 0; r < quantizedUnfiltered.rows; ++r)
    {
        quantizedUnfiltered(r, 0) = 0;
        quantizedUnfiltered(r, quantizedUnfiltered.cols - 1) = 0;
    }

    // 16 桶折叠成 8 桶（相差 180° 视为同向，梯度方向无符号）
    for (int r = 1; r < angle.rows - 1; ++r)
    {
        unsigned char* row = quantizedUnfiltered.ptr<unsigned char>(r);
        for (int c = 1; c < angle.cols - 1; ++c)
            row[c] &= 7;
    }

    quantizedAngle = cv::Mat::zeros(angle.size(), CV_8U);
    for (int r = 1; r < angle.rows - 1; ++r)
    {
        const float* magRow = magnitude.ptr<float>(r);
        for (int c = 1; c < angle.cols - 1; ++c)
        {
            if (magRow[c] <= threshold)
                continue;

            int histogram[kDirections] = { 0, 0, 0, 0, 0, 0, 0, 0 };
            const unsigned char* patch = &quantizedUnfiltered(r - 1, c - 1);
            histogram[patch[0]]++;
            histogram[patch[1]]++;
            histogram[patch[2]]++;
            patch += quantizedUnfiltered.step1();
            histogram[patch[0]]++;
            histogram[patch[1]]++;
            histogram[patch[2]]++;
            patch += quantizedUnfiltered.step1();
            histogram[patch[0]]++;
            histogram[patch[1]]++;
            histogram[patch[2]]++;

            int maxVotes = 0, index = -1;
            for (int i = 0; i < kDirections; ++i)
            {
                if (maxVotes < histogram[i])
                {
                    index = i;
                    maxVotes = histogram[i];
                }
            }
            if (maxVotes >= kNeighborThreshold && index >= 0)
                quantizedAngle.at<unsigned char>(r, c) = static_cast<unsigned char>(1 << index);
        }
    }
}

// 计算梯度方向图；彩色图取三个通道中梯度模最大的那一路，与灰度图口径一致。
void quantizedOrientations(const cv::Mat& src, cv::Mat& magnitude,
                           cv::Mat& angle, cv::Mat& angleOri, float threshold)
{
    const int kernelSize = 7;
    cv::Mat smoothed;
    cv::GaussianBlur(src, smoothed, cv::Size(kernelSize, kernelSize), 0, 0, cv::BORDER_REPLICATE);

    if (src.channels() == 1)
    {
        cv::Mat sobelDx, sobelDy, sobelAg;
        cv::Sobel(smoothed, sobelDx, CV_32F, 1, 0, 3, 1.0, 0.0, cv::BORDER_REPLICATE);
        cv::Sobel(smoothed, sobelDy, CV_32F, 0, 1, 3, 1.0, 0.0, cv::BORDER_REPLICATE);
        magnitude = sobelDx.mul(sobelDx) + sobelDy.mul(sobelDy);
        cv::phase(sobelDx, sobelDy, sobelAg, true);
        hysteresisGradient(magnitude, angle, sobelAg, threshold * threshold);
        angleOri = sobelAg;
        return;
    }

    magnitude.create(src.size(), CV_32F);
    const cv::Size size = src.size();
    cv::Mat sobel3dx, sobel3dy, sobelDx(size, CV_32F), sobelDy(size, CV_32F), sobelAg;

    cv::Sobel(smoothed, sobel3dx, CV_16S, 1, 0, 3, 1.0, 0.0, cv::BORDER_REPLICATE);
    cv::Sobel(smoothed, sobel3dy, CV_16S, 0, 1, 3, 1.0, 0.0, cv::BORDER_REPLICATE);

    const short* ptrxBase = reinterpret_cast<const short*>(sobel3dx.data);
    const short* ptryBase = reinterpret_cast<const short*>(sobel3dy.data);
    float* ptr0xBase = reinterpret_cast<float*>(sobelDx.data);
    float* ptr0yBase = reinterpret_cast<float*>(sobelDy.data);
    float* ptrmgBase = reinterpret_cast<float*>(magnitude.data);

    const int length1 = static_cast<int>(sobel3dx.step1());
    const int length2 = static_cast<int>(sobel3dy.step1());
    const int length3 = static_cast<int>(sobelDx.step1());
    const int length4 = static_cast<int>(sobelDy.step1());
    const int length5 = static_cast<int>(magnitude.step1());
    const int length0 = sobel3dy.cols * 3;

    for (int r = 0; r < sobel3dy.rows; ++r)
    {
        const short* ptrx = ptrxBase + static_cast<size_t>(r) * length1;
        const short* ptry = ptryBase + static_cast<size_t>(r) * length2;
        float* ptr0x = ptr0xBase + static_cast<size_t>(r) * length3;
        float* ptr0y = ptr0yBase + static_cast<size_t>(r) * length4;
        float* ptrmg = ptrmgBase + static_cast<size_t>(r) * length5;

        int ind = 0;
        for (int i = 0; i < length0; i += 3)
        {
            const int mag1 = ptrx[i + 0] * ptrx[i + 0] + ptry[i + 0] * ptry[i + 0];
            const int mag2 = ptrx[i + 1] * ptrx[i + 1] + ptry[i + 1] * ptry[i + 1];
            const int mag3 = ptrx[i + 2] * ptrx[i + 2] + ptry[i + 2] * ptry[i + 2];

            if (mag1 >= mag2 && mag1 >= mag3)
            {
                ptr0x[ind] = ptrx[i];
                ptr0y[ind] = ptry[i];
                ptrmg[ind] = static_cast<float>(mag1);
            }
            else if (mag2 >= mag1 && mag2 >= mag3)
            {
                ptr0x[ind] = ptrx[i + 1];
                ptr0y[ind] = ptry[i + 1];
                ptrmg[ind] = static_cast<float>(mag2);
            }
            else
            {
                ptr0x[ind] = ptrx[i + 2];
                ptr0y[ind] = ptry[i + 2];
                ptrmg[ind] = static_cast<float>(mag3);
            }
            ++ind;
        }
    }

    cv::phase(sobelDx, sobelDy, sobelAg, true);
    hysteresisGradient(magnitude, angle, sobelAg, threshold * threshold);
    angleOri = sobelAg;
}

// 模板/搜索图的一层梯度信息
struct GradientImage
{
    cv::Mat src;
    cv::Mat mask;
    int     level = 0;
    cv::Mat magnitude;
    cv::Mat angle;    // 量化方向（位掩码）
    cv::Mat angleOri; // 原始梯度方向（度）
    float   weakThreshold = 30.f;
};

GradientImage makeGradientImage(const cv::Mat& src, const cv::Mat& mask, float weakThreshold)
{
    GradientImage g;
    g.src = src;
    g.mask = mask;
    g.weakThreshold = weakThreshold;
    quantizedOrientations(g.src, g.magnitude, g.angle, g.angleOri, weakThreshold);
    return g;
}

void pyrDownGradient(GradientImage& g)
{
    ++g.level;
    const cv::Size size(g.src.cols / 2, g.src.rows / 2);
    cv::Mat next;
    cv::pyrDown(g.src, next, size);
    g.src = next;
    if (!g.mask.empty())
    {
        cv::Mat nextMask;
        cv::resize(g.mask, nextMask, size, 0.0, 0.0, cv::INTER_NEAREST);
        g.mask = nextMask;
    }
    quantizedOrientations(g.src, g.magnitude, g.angle, g.angleOri, g.weakThreshold);
}

/****************************************************************************************\
*                                   特征点提取                                          *
\****************************************************************************************/

struct Candidate
{
    Feature f;
    float   score = 0.f;
    bool operator<(const Candidate& rhs) const { return score > rhs.score; } // 高分在前
};

// 在候选集中按最小间距挑选（与 OpenCV linemod 同策略：先松后紧、必要时收紧再筛）
void selectScatteredFeatures(const std::vector<Candidate>& candidates, std::vector<Feature>& features,
                             size_t numFeatures, float distance)
{
    features.clear();
    float distanceSq = distance * distance;
    int i = 0;
    bool firstSelect = true;

    while (true)
    {
        if (candidates.empty())
            return;

        const Candidate& c = candidates[i];

        bool keep = true;
        for (size_t j = 0; j < features.size() && keep; ++j)
        {
            const Feature& f = features[j];
            keep = (c.f.x - f.x) * (c.f.x - f.x) + (c.f.y - f.y) * (c.f.y - f.y) >= distanceSq;
        }
        if (keep)
            features.push_back(c.f);

        if (++i == static_cast<int>(candidates.size()))
        {
            const bool numOk = features.size() >= numFeatures;
            if (firstSelect)
            {
                if (numOk)
                {
                    // 第一次挑得过多，收紧间距重来
                    features.clear();
                    i = 0;
                    distance += 1.0f;
                    distanceSq = distance * distance;
                    continue;
                }
                firstSelect = false;
            }

            i = 0;
            distance -= 1.0f;
            distanceSq = distance * distance;
            if (numOk || distance < 3.0f)
                break;
        }
    }
}

// 从一层梯度图中提取模板特征点。mask 边界先腐蚀一圈，避免把模板轮廓外的
// 背景梯度当成特征。
bool extractTemplate(const GradientImage& g, size_t numFeatures, float strongThreshold, TemplateLevel& templ)
{
    templ.features.clear();
    templ.pyramidLevel = g.level;

    cv::Mat localMask;
    if (!g.mask.empty())
        cv::erode(g.mask, localMask, cv::Mat(), cv::Point(-1, -1), 1, cv::BORDER_REPLICATE);

    const bool noMask = localMask.empty();
    const float thresholdSq = strongThreshold * strongThreshold;
    const int half = kNmsKernel / 2;

    cv::Mat magnitudeValid(g.magnitude.size(), CV_8UC1, cv::Scalar(255));
    std::vector<Candidate> candidates;

    for (int r = half; r < g.magnitude.rows - half; ++r)
    {
        const unsigned char* maskRow = noMask ? nullptr : localMask.ptr<unsigned char>(r);
        for (int c = half; c < g.magnitude.cols - half; ++c)
        {
            if (!noMask && !maskRow[c])
                continue;

            float score = 0.f;
            if (magnitudeValid.at<unsigned char>(r, c) > 0)
            {
                score = g.magnitude.at<float>(r, c);

                // 5x5 非极大抑制：只保留窗口内的局部极大点
                bool isMax = true;
                for (int dr = -half; dr <= half && isMax; ++dr)
                {
                    for (int dc = -half; dc <= half; ++dc)
                    {
                        if (dr == 0 && dc == 0)
                            continue;
                        if (score < g.magnitude.at<float>(r + dr, c + dc))
                        {
                            score = 0.f;
                            isMax = false;
                            break;
                        }
                    }
                }

                if (isMax)
                {
                    for (int dr = -half; dr <= half; ++dr)
                        for (int dc = -half; dc <= half; ++dc)
                        {
                            if (dr == 0 && dc == 0)
                                continue;
                            magnitudeValid.at<unsigned char>(r + dr, c + dc) = 0;
                        }
                }
            }

            const int quantized = g.angle.at<unsigned char>(r, c);
            if (score > thresholdSq && quantized > 0)
            {
                Candidate cand;
                cand.f = Feature{ c, r, getLabel(quantized), g.angleOri.at<float>(r, c) };
                cand.score = score;
                candidates.push_back(cand);
            }
        }
    }

    if (candidates.empty())
        return false;
    if (candidates.size() <= 4)
        return false; // 特征太少，匹配没有意义

    std::stable_sort(candidates.begin(), candidates.end());

    const size_t want = std::max<size_t>(1, numFeatures);
    float distance = static_cast<float>(candidates.size() / want + 1);
    selectScatteredFeatures(candidates, templ.features, want, distance);

    return !templ.features.empty();
}

// 按所有层的特征包围盒重新裁剪模板：算出 width/height/tl_x/tl_y 并把特征平移到
// 以裁剪框左上角为原点的坐标系。
void cropTemplates(std::vector<TemplateLevel>& levels)
{
    int minX = std::numeric_limits<int>::max();
    int minY = std::numeric_limits<int>::max();
    int maxX = std::numeric_limits<int>::min();
    int maxY = std::numeric_limits<int>::min();

    for (const TemplateLevel& templ : levels)
    {
        for (const Feature& f : templ.features)
        {
            minX = std::min(minX, f.x << templ.pyramidLevel);
            minY = std::min(minY, f.y << templ.pyramidLevel);
            maxX = std::max(maxX, f.x << templ.pyramidLevel);
            maxY = std::max(maxY, f.y << templ.pyramidLevel);
        }
    }
    if (minX == std::numeric_limits<int>::max())
        return;

    // 对齐到偶数：与金字塔下采样的偶数尺寸保持一致
    if (minX % 2 == 1)
        --minX;
    if (minY % 2 == 1)
        --minY;

    for (TemplateLevel& templ : levels)
    {
        templ.width = std::max(1, (maxX - minX) >> templ.pyramidLevel);
        templ.height = std::max(1, (maxY - minY) >> templ.pyramidLevel);
        templ.tl_x = minX >> templ.pyramidLevel;
        templ.tl_y = minY >> templ.pyramidLevel;

        for (Feature& f : templ.features)
        {
            f.x -= templ.tl_x;
            f.y -= templ.tl_y;
        }
    }
}

/****************************************************************************************\
*                                     响应图                                            *
\****************************************************************************************/

// 把量化方向图按 T×T 邻域 OR 扩散：让特征点在 T 像素范围内都能"看到"目标方向，
// 从而允许以 T 为步长滑窗而不漏掉位置。
void spread(const cv::Mat& src, cv::Mat& dst, int T)
{
    dst = cv::Mat::zeros(src.size(), CV_8U);
    const int srcStep = static_cast<int>(src.step1());
    const int dstStep = static_cast<int>(dst.step1());

    for (int r = 0; r < T; ++r)
    {
        for (int c = 0; c < T; ++c)
        {
            const unsigned char* s = src.ptr<unsigned char>(r) + c;
            unsigned char* d = dst.ptr<unsigned char>();
            const int width = src.cols - c;
            const int height = src.rows - r;

            for (int y = 0; y < height; ++y)
            {
                for (int x = 0; x < width; ++x)
                    d[x] |= s[x];

                s += srcStep;
                d += dstStep;
            }
        }
    }
}

// 用相似度 LUT 把扩散后的方向位掩码转成 8 张方向响应图
void computeResponseMaps(const cv::Mat& src, std::vector<cv::Mat>& responseMaps)
{
    responseMaps.resize(kDirections);
    for (int i = 0; i < kDirections; ++i)
        responseMaps[i].create(src.size(), CV_8U);

    cv::Mat lsb4(src.size(), CV_8U), msb4(src.size(), CV_8U);
    const int total = src.rows * src.cols;
    for (int r = 0; r < src.rows; ++r)
    {
        const unsigned char* srcRow = src.ptr<unsigned char>(r);
        unsigned char* lsbRow = lsb4.ptr<unsigned char>(r);
        unsigned char* msbRow = msb4.ptr<unsigned char>(r);
        for (int c = 0; c < src.cols; ++c)
        {
            lsbRow[c] = static_cast<unsigned char>(srcRow[c] & 15);
            msbRow[c] = static_cast<unsigned char>((srcRow[c] & 240) >> 4);
        }
    }

    const unsigned char* lsbData = lsb4.ptr<unsigned char>();
    const unsigned char* msbData = msb4.ptr<unsigned char>();
    const unsigned char* lut = similarityLut();

    for (int ori = 0; ori < kDirections; ++ori)
    {
        unsigned char* mapData = responseMaps[ori].ptr<unsigned char>();
        const unsigned char* lutLow = lut + 32 * ori;
        for (int i = 0; i < total; ++i)
            mapData[i] = std::max(lutLow[lsbData[i]], lutLow[msbData[i] + 16]);
    }
}

// 按 T×T 网格把响应图重排成 T*T 条连续内存：同余类的像素在内存里相邻，
// 这样模板滑窗退化为一次连续累加。
void linearize(const cv::Mat& responseMap, cv::Mat& linearized, int T)
{
    const int memWidth = responseMap.cols / T;
    const int memHeight = responseMap.rows / T;
    linearized.create(T * T, memWidth * memHeight, CV_8U);

    int index = 0;
    for (int rStart = 0; rStart < T; ++rStart)
    {
        for (int cStart = 0; cStart < T; ++cStart)
        {
            unsigned char* memory = linearized.ptr(index);
            ++index;
            for (int r = rStart; r < responseMap.rows; r += T)
            {
                const unsigned char* responseData = responseMap.ptr(r);
                for (int c = cStart; c < responseMap.cols; c += T)
                    *memory++ = responseData[c];
            }
        }
    }
}

const unsigned char* accessLinearMemory(const std::vector<cv::Mat>& linearMemories,
                                        const Feature& f, int T, int W)
{
    const cv::Mat& memoryGrid = linearMemories[f.label];
    const int gridIndex = (f.y % T) * T + (f.x % T);
    const unsigned char* memory = memoryGrid.ptr(gridIndex);
    const int lmIndex = (f.y / T) * W + (f.x / T);
    return memory + lmIndex;
}

// 全图相似度（特征数 < 8192，16 位累加）
void similarity16(const std::vector<cv::Mat>& linearMemories, const TemplateLevel& templ,
                  cv::Mat& dst, cv::Size size, int T)
{
    const int W = size.width / T;
    const int H = size.height / T;
    const int wf = (templ.width - 1) / T + 1;
    const int hf = (templ.height - 1) / T + 1;
    const int positions = (H - hf) * W + (W - wf) + 1;

    dst = cv::Mat::zeros(H, W, CV_16U);
    if (positions <= 0)
        return;

    unsigned short* dp = dst.ptr<unsigned short>();
    for (const Feature& f : templ.features)
    {
        if (f.x < 0 || f.x >= size.width || f.y < 0 || f.y >= size.height)
            continue;
        const unsigned char* lm = accessLinearMemory(linearMemories, f, T, W);

        // 逐点累加：positions 通常 < 100K，标量实现已足够；保持零依赖便于移植
        int j = 0;
        for (; j < positions; ++j)
            dp[j] = static_cast<unsigned short>(dp[j] + lm[j]);
    }
}

// 全图相似度（特征数 < 64，8 位累加：单特征最大 4，63*4 < 255 不会溢出）
void similarity8(const std::vector<cv::Mat>& linearMemories, const TemplateLevel& templ,
                 cv::Mat& dst, cv::Size size, int T)
{
    const int W = size.width / T;
    const int H = size.height / T;
    const int wf = (templ.width - 1) / T + 1;
    const int hf = (templ.height - 1) / T + 1;
    const int positions = (H - hf) * W + (W - wf) + 1;

    dst = cv::Mat::zeros(H, W, CV_8U);
    if (positions <= 0)
        return;

    unsigned char* dp = dst.ptr<unsigned char>();
    for (const Feature& f : templ.features)
    {
        if (f.x < 0 || f.x >= size.width || f.y < 0 || f.y >= size.height)
            continue;
        const unsigned char* lm = accessLinearMemory(linearMemories, f, T, W);

        int j = 0;
        for (; j < positions; ++j)
            dp[j] = static_cast<unsigned char>(dp[j] + lm[j]);
    }
}

// 以 center 为中心的 16x16 局部相似度，用于金字塔逐级细化
void similarityLocal16(const std::vector<cv::Mat>& linearMemories, const TemplateLevel& templ,
                       cv::Mat& dst, cv::Size size, int T, cv::Point center)
{
    const int W = size.width / T;
    dst = cv::Mat::zeros(16, 16, CV_16U);
    unsigned short* dp = dst.ptr<unsigned short>();

    const int offsetX = (center.x / T - 8) * T;
    const int offsetY = (center.y / T - 8) * T;

    for (const Feature& src : templ.features)
    {
        Feature f = src;
        f.x += offsetX;
        f.y += offsetY;
        if (f.x < 0 || f.y < 0 || f.x >= size.width || f.y >= size.height)
            continue;

        const unsigned char* lm = accessLinearMemory(linearMemories, f, T, W);
        for (int row = 0; row < 16; ++row)
        {
            unsigned short* out = dp + row * 16;
            for (int col = 0; col < 16; ++col)
                out[col] = static_cast<unsigned short>(out[col] + lm[col]);
            lm += W;
        }
    }
}

void similarityLocal8(const std::vector<cv::Mat>& linearMemories, const TemplateLevel& templ,
                      cv::Mat& dst, cv::Size size, int T, cv::Point center)
{
    const int W = size.width / T;
    dst = cv::Mat::zeros(16, 16, CV_8U);
    unsigned char* dp = dst.ptr<unsigned char>();

    const int offsetX = (center.x / T - 8) * T;
    const int offsetY = (center.y / T - 8) * T;

    for (const Feature& src : templ.features)
    {
        Feature f = src;
        f.x += offsetX;
        f.y += offsetY;
        if (f.x < 0 || f.y < 0 || f.x >= size.width || f.y >= size.height)
            continue;

        const unsigned char* lm = accessLinearMemory(linearMemories, f, T, W);
        for (int row = 0; row < 16; ++row)
        {
            unsigned char* out = dp + row * 16;
            for (int col = 0; col < 16; ++col)
                out[col] = static_cast<unsigned char>(out[col] + lm[col]);
            lm += W;
        }
    }
}

int gcdInt(int a, int b)
{
    while (b != 0)
    {
        const int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

// 输入需 padding 到的对齐粒度：第 i 层尺寸是 S>>i，要求 (S>>i) % T[i] == 0
int alignmentOf(const std::vector<int>& T)
{
    int align = 1;
    for (size_t i = 0; i < T.size(); ++i)
    {
        const int need = T[i] << static_cast<int>(i);
        align = align / gcdInt(align, need) * need;
    }
    return std::max(1, align);
}

// 重叠抑制：同一目标在相邻位置/不同模板上会给出多个命中，只留分数最高者。
void suppressOverlaps(std::vector<Detection>& dets, float iouThreshold = 0.3f)
{
    std::sort(dets.begin(), dets.end(),
              [](const Detection& a, const Detection& b) { return a.similarity > b.similarity; });

    std::vector<Detection> kept;
    for (const Detection& d : dets)
    {
        bool keep = true;
        for (const Detection& k : kept)
        {
            const cv::Rect2f inter = d.box & k.box;
            const float interArea = inter.area();
            const float uni = d.box.area() + k.box.area() - interArea;
            if (uni > 0.f && interArea / uni > iouThreshold)
            {
                keep = false;
                break;
            }
        }
        if (keep)
            kept.push_back(d);
    }
    dets.swap(kept);
}

} // namespace

/****************************************************************************************\
*                                   ShapeMatcher                                        *
\****************************************************************************************/

std::vector<float> expandRange(float start, float end, float step)
{
    std::vector<float> out;
    if (end < start)
        std::swap(start, end);
    if (step <= 1e-6f)
        step = 1.f;

    const float span = end - start;
    const int count = static_cast<int>(std::floor(span / step + 1e-4f));
    for (int i = 0; i <= count; ++i)
        out.push_back(start + step * i);
    if (out.empty())
        out.push_back(start);
    return out;
}

ShapeMatcher::ShapeMatcher() = default;
ShapeMatcher::~ShapeMatcher() = default;

void ShapeMatcher::clear()
{
    m_templates.clear();
    m_error.clear();
}

int ShapeMatcher::featureCount() const
{
    if (m_templates.empty() || m_templates.front().pyramid.empty())
        return 0;
    return static_cast<int>(m_templates.front().pyramid.front().features.size());
}

std::vector<cv::Point2f> ShapeMatcher::previewFeatures() const
{
    std::vector<cv::Point2f> pts;
    if (m_templates.empty() || m_templates.front().pyramid.empty())
        return pts;

    const TemplateLevel& level0 = m_templates.front().pyramid.front();
    pts.reserve(level0.features.size());
    for (const Feature& f : level0.features)
        pts.emplace_back(static_cast<float>(f.x + level0.tl_x), static_cast<float>(f.y + level0.tl_y));
    return pts;
}

bool ShapeMatcher::addTemplate(const cv::Mat& src, const cv::Mat& mask, int numFeatures,
                               float angle, float scale)
{
    TemplateEntry entry;
    entry.angle = angle;
    entry.scale = scale;
    entry.pyramid.resize(m_T.size());

    GradientImage g = makeGradientImage(src, mask, m_params.weakThreshold);

    for (size_t l = 0; l < m_T.size(); ++l)
    {
        if (l > 0)
            pyrDownGradient(g);

        const size_t want = std::max<size_t>(8, static_cast<size_t>(numFeatures) >> l);
        if (!extractTemplate(g, want, m_params.strongThreshold, entry.pyramid[l]))
        {
            m_error = "特征点不足：请放大模板区域或降低梯度阈值";
            return false;
        }
    }

    cropTemplates(entry.pyramid);
    entry.baseSize = cv::Size2f(static_cast<float>(entry.pyramid.front().width),
                                static_cast<float>(entry.pyramid.front().height));
    m_templates.push_back(std::move(entry));
    return true;
}

bool ShapeMatcher::addTemplateRotated(int zeroIndex, float theta, cv::Point2f center)
{
    if (zeroIndex < 0 || zeroIndex >= static_cast<int>(m_templates.size()))
        return false;

    const TemplateEntry& base = m_templates[zeroIndex];
    const float thetaDeg = theta;
    const float thetaRad = -theta / 180.f * static_cast<float>(CV_PI);

    TemplateEntry entry;
    entry.angle = base.angle + thetaDeg;
    entry.scale = base.scale;
    entry.baseSize = base.baseSize; // 旋转不改变目标本身的尺寸
    entry.pyramid.resize(base.pyramid.size());

    cv::Point2f c = center;
    for (size_t l = 0; l < base.pyramid.size(); ++l)
    {
        if (l > 0)
            c /= 2.f;

        const TemplateLevel& src = base.pyramid[l];
        TemplateLevel dst;
        dst.pyramidLevel = static_cast<int>(l);
        dst.features.reserve(src.features.size());

        const float cosT = std::cos(thetaRad);
        const float sinT = std::sin(thetaRad);

        for (const Feature& f : src.features)
        {
            // 先还原到该层原图坐标再绕中心旋转
            const cv::Point2f p(static_cast<float>(f.x + src.tl_x), static_cast<float>(f.y + src.tl_y));
            const cv::Point2f rel = p - c;
            const cv::Point2f rot(cosT * rel.x - sinT * rel.y, sinT * rel.x + cosT * rel.y);
            const cv::Point2f out = rot + c;

            Feature nf;
            nf.x = static_cast<int>(out.x + 0.5f);
            nf.y = static_cast<int>(out.y + 0.5f);
            nf.theta = f.theta - thetaDeg;
            while (nf.theta > 360.f) nf.theta -= 360.f;
            while (nf.theta < 0.f)   nf.theta += 360.f;
            nf.label = static_cast<int>(nf.theta * 16.f / 360.f + 0.5f) & 7;
            dst.features.push_back(nf);
        }

        entry.pyramid[l] = std::move(dst);
    }

    cropTemplates(entry.pyramid);
    m_templates.push_back(std::move(entry));
    return true;
}

bool ShapeMatcher::train(const cv::Mat& templIn, const TrainParams& params, const cv::Mat& maskIn)
{
    clear();
    m_params = params;

    if (templIn.empty())
    {
        m_error = "模板为空";
        return false;
    }

    cv::Mat templ = templIn;
    if (templ.channels() == 4)
        cv::cvtColor(templ, templ, cv::COLOR_BGRA2BGR);
    if (templ.depth() != CV_8U)
    {
        cv::Mat converted;
        templ.convertTo(converted, CV_8U);
        templ = converted;
    }

    if (templ.cols < 8 || templ.rows < 8)
    {
        m_error = "模板尺寸过小（至少 8×8）";
        return false;
    }

    m_params.numFeatures = std::clamp(m_params.numFeatures, 4, 8191);
    m_params.weakThreshold = std::clamp(m_params.weakThreshold, 1.f, 255.f);
    m_params.strongThreshold = std::clamp(m_params.strongThreshold, m_params.weakThreshold, 1000.f);

    // 小模板降到单层金字塔：再下采样就没有梯度可用了
    m_T = (std::min(templ.cols, templ.rows) >= 32) ? std::vector<int>{ 4, 8 } : std::vector<int>{ 4 };

    cv::Mat mask = maskIn;
    if (mask.empty())
        mask = cv::Mat(templ.size(), CV_8U, cv::Scalar(255));
    else if (mask.size() != templ.size())
        cv::resize(mask, mask, templ.size(), 0, 0, cv::INTER_NEAREST);

    std::vector<float> angles = expandRange(m_params.angleStart, m_params.angleEnd, m_params.angleStep);
    // 覆盖整圈时端点与起点重合，去掉避免重复模板
    if (angles.size() > 1 && angles.back() - angles.front() >= 360.f - 1e-3f)
        angles.pop_back();
    const std::vector<float> scales = expandRange(m_params.scaleStart, m_params.scaleEnd, m_params.scaleStep);

    const size_t total = angles.size() * scales.size();
    if (total > 4096)
    {
        m_error = "模板组合过多（角度数×尺度数 > 4096），请加大步长或缩小范围";
        return false;
    }

    for (float scale : scales)
    {
        if (scale <= 0.01f)
            continue;

        cv::Mat scaledTempl, scaledMask;
        if (std::abs(scale - 1.f) < 1e-3f)
        {
            scaledTempl = templ;
            scaledMask = mask;
        }
        else
        {
            cv::resize(templ, scaledTempl, cv::Size(), scale, scale,
                       scale < 1.f ? cv::INTER_AREA : cv::INTER_LINEAR);
            cv::resize(mask, scaledMask, scaledTempl.size(), 0, 0, cv::INTER_NEAREST);
        }
        if (scaledTempl.cols < 8 || scaledTempl.rows < 8)
            continue;

        const int numFeatures = std::max(4, static_cast<int>(std::lround(m_params.numFeatures * scale)));
        const cv::Point2f center(scaledTempl.cols / 2.f, scaledTempl.rows / 2.f);

        int baseIndex = -1;
        float baseAngle = 0.f;
        for (float angle : angles)
        {
            bool ok = false;
            if (baseIndex < 0)
            {
                ok = addTemplate(scaledTempl, scaledMask, numFeatures, angle, scale);
                if (ok)
                {
                    baseIndex = static_cast<int>(m_templates.size()) - 1;
                    baseAngle = angle;
                }
            }
            else
            {
                ok = addTemplateRotated(baseIndex, angle - baseAngle, center);
            }

            // 单个角度失败不致命（例如该角度下特征全被裁掉），继续尝试其余角度
            if (!ok)
                m_error.clear();
        }

        if (baseIndex < 0)
        {
            m_error = "训练失败：模板梯度不足，请重新框选目标或降低梯度阈值";
            clear();
            return false;
        }
    }

    if (m_templates.empty())
    {
        m_error = "训练失败：未生成任何模板";
        return false;
    }

    m_error.clear();
    return true;
}

void ShapeMatcher::buildLinearMemories(const cv::Mat& src, LinearMemoryPyramid& lmPyramid,
                                       std::vector<cv::Size>& sizes) const
{
    lmPyramid.assign(m_T.size(), LinearMemories(kDirections));
    sizes.reserve(m_T.size());

    GradientImage g = makeGradientImage(src, cv::Mat(), m_params.weakThreshold);

    for (size_t l = 0; l < m_T.size(); ++l)
    {
        if (l > 0)
            pyrDownGradient(g);

        const int T = m_T[l];
        cv::Mat spreadQuantized;
        spread(g.angle, spreadQuantized, T); // 搜索图无掩码：整幅图都参与

        std::vector<cv::Mat> responseMaps;
        computeResponseMaps(spreadQuantized, responseMaps);
        for (int j = 0; j < kDirections; ++j)
            linearize(responseMaps[j], lmPyramid[l][j], T);

        sizes.push_back(g.angle.size());
    }
}

void ShapeMatcher::matchOneTemplate(const LinearMemoryPyramid& lmPyramid,
                                    const std::vector<cv::Size>& sizes,
                                    const TemplateEntry& entry, float threshold,
                                    std::vector<Detection>& out) const
{
    const int levels = static_cast<int>(m_T.size());
    if (static_cast<int>(entry.pyramid.size()) != levels)
        return;

    // 最粗层全图滑窗，得到候选位置
    const int lowest = levels - 1;
    const TemplateLevel& lowestTempl = entry.pyramid[lowest];
    const int lowestT = m_T[lowest];

    std::vector<cv::Point2f> candidates; // (x, y, score) 三元素用并行数组更省，这里候选不多
    std::vector<float> candidateScores;

    cv::Mat sim;
    if (lowestTempl.features.size() < 64)
        similarity8(lmPyramid[lowest], lowestTempl, sim, sizes[lowest], lowestT);
    else
        similarity16(lmPyramid[lowest], lowestTempl, sim, sizes[lowest], lowestT);

    const float denom = 4.f * static_cast<float>(lowestTempl.features.size());
    if (denom <= 0.f || sim.empty())
        return;
    if (sim.type() != CV_16U)
        sim.convertTo(sim, CV_16U); // 统一口径，避免逐像素判类型

    for (int r = 0; r < sim.rows; ++r)
    {
        const unsigned short* row = sim.ptr<unsigned short>(r);
        for (int c = 0; c < sim.cols; ++c)
        {
            const float score = row[c] * 100.f / denom;
            if (score <= threshold)
                continue;

            const int offset = lowestT / 2 + (lowestT % 2 - 1);
            candidates.emplace_back(static_cast<float>(c * lowestT + offset),
                                    static_cast<float>(r * lowestT + offset));
            candidateScores.push_back(score);
        }
    }

    if (candidates.empty())
        return;

    // 逐级向细层细化
    for (int l = levels - 2; l >= 0; --l)
    {
        const int T = m_T[l];
        const cv::Size size = sizes[l];
        const int border = 8 * T;
        const int offset = T / 2 + (T % 2 - 1);
        const int maxX = size.width - entry.pyramid[l].width - border;
        const int maxY = size.height - entry.pyramid[l].height - border;

        std::vector<cv::Point2f> nextCandidates;
        std::vector<float> nextScores;

        for (size_t m = 0; m < candidates.size(); ++m)
        {
            int x = static_cast<int>(candidates[m].x) * 2 + 1;
            int y = static_cast<int>(candidates[m].y) * 2 + 1;
            x = std::max(x, border);
            y = std::max(y, border);
            x = std::min(x, std::max(border, maxX));
            y = std::min(y, std::max(border, maxY));

            const TemplateLevel& templ = entry.pyramid[l];
            cv::Mat local;
            if (templ.features.size() < 64)
                similarityLocal8(lmPyramid[l], templ, local, size, T, cv::Point(x, y));
            else
                similarityLocal16(lmPyramid[l], templ, local, size, T, cv::Point(x, y));

            const float d = 4.f * static_cast<float>(templ.features.size());
            if (d <= 0.f)
                continue;
            if (local.type() != CV_16U)
                local.convertTo(local, CV_16U);

            float bestScore = 0.f;
            int bestR = -1, bestC = -1;
            for (int r = 0; r < local.rows; ++r)
            {
                const unsigned short* row = local.ptr<unsigned short>(r);
                for (int c = 0; c < local.cols; ++c)
                {
                    const float score = row[c] * 100.f / d;
                    if (score > bestScore)
                    {
                        bestScore = score;
                        bestR = r;
                        bestC = c;
                    }
                }
            }

            if (bestScore < threshold)
                continue;

            nextCandidates.emplace_back(
                static_cast<float>((x / T - 8 + bestC) * T + offset),
                static_cast<float>((y / T - 8 + bestR) * T + offset));
            nextScores.push_back(bestScore);
        }

        candidates.swap(nextCandidates);
        candidateScores.swap(nextScores);
        if (candidates.empty())
            return;
    }

    const TemplateLevel& level0 = entry.pyramid[0];
    const cv::Size2f baseSize = (entry.baseSize.width > 0.f && entry.baseSize.height > 0.f)
                                    ? entry.baseSize
                                    : cv::Size2f(static_cast<float>(level0.width),
                                                 static_cast<float>(level0.height));
    for (size_t i = 0; i < candidates.size(); ++i)
    {
        Detection det;
        det.box = cv::Rect2f(candidates[i].x, candidates[i].y,
                             static_cast<float>(level0.width), static_cast<float>(level0.height));
        det.center = cv::Point2f(det.box.x + det.box.width * 0.5f,
                                 det.box.y + det.box.height * 0.5f);
        det.baseSize = baseSize;
        det.similarity = candidateScores[i];
        det.angle = entry.angle;
        det.scale = entry.scale;
        out.push_back(det);
    }
}

std::vector<Detection> ShapeMatcher::match(const cv::Mat& srcIn, float threshold, int maxMatches) const
{
    std::vector<Detection> dets;
    if (m_templates.empty() || srcIn.empty())
        return dets;

    cv::Mat src = srcIn;
    if (src.channels() == 4)
        cv::cvtColor(src, src, cv::COLOR_BGRA2BGR);
    if (src.depth() != CV_8U)
    {
        cv::Mat converted;
        src.convertTo(converted, CV_8U);
        src = converted;
    }

    // 连续内存 + 补齐到各层步长整数倍（只在右下补，左上坐标不变，无需回偏移）
    cv::Mat work;
    src.copyTo(work);
    const int align = alignmentOf(m_T);
    const int padRight = (align - work.cols % align) % align;
    const int padBottom = (align - work.rows % align) % align;
    if (padRight > 0 || padBottom > 0)
        cv::copyMakeBorder(work, work, 0, padBottom, 0, padRight, cv::BORDER_REPLICATE);

    const int minSide = 8 << static_cast<int>(m_T.size() - 1);
    if (work.cols < minSide || work.rows < minSide)
        return dets;

    LinearMemoryPyramid lmPyramid;
    std::vector<cv::Size> sizes;
    buildLinearMemories(work, lmPyramid, sizes);

    const int n = static_cast<int>(m_templates.size());
    std::vector<std::vector<Detection>> perTemplate(n);

    if (n > 1)
    {
        cv::parallel_for_(cv::Range(0, n), [&](const cv::Range& range) {
            for (int i = range.start; i < range.end; ++i)
                matchOneTemplate(lmPyramid, sizes, m_templates[i], threshold, perTemplate[i]);
        });
    }
    else
    {
        matchOneTemplate(lmPyramid, sizes, m_templates[0], threshold, perTemplate[0]);
    }

    for (const std::vector<Detection>& part : perTemplate)
        dets.insert(dets.end(), part.begin(), part.end());

    suppressOverlaps(dets);
    if (maxMatches > 0 && static_cast<int>(dets.size()) > maxMatches)
        dets.resize(maxMatches);

    return dets;
}

} // namespace vfsm
