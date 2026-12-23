#pragma once

// 形状匹配结果的可视化绘制（纯 OpenCV，无 Qt 依赖）。
// 工具程序集用它生成 OutputImage，界面程序集用它做参数面板里的结果叠加——
// 两处共用同一份代码，保证「面板里看到的」就是「输出图里的」。
//
// 不对外发布（不属于工具 SDK 的一部分），只被 TemplateMatchTool / TemplateMatchToolWidget include。

#include "ShapeMatcher.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <string>

namespace vfsm {

// 画一个检测结果：贴合目标的旋转矩形 + 中心十字 + 分数/角度/尺度标注。
// best=true 用粗线并带文字标注，其余只画细框，避免多目标时画面被文字糊满。
inline void drawDetection(cv::Mat& canvas, const Detection& det, const cv::Scalar& color,
                          bool best, int bestThickness = 2, int thinThickness = 1)
{
    if (canvas.empty())
        return;
    if (canvas.channels() == 1)
        cv::cvtColor(canvas, canvas, cv::COLOR_GRAY2BGR);

    const int thickness = best ? bestThickness : thinThickness;

    // 旋转框：用 0° 模板尺寸 + 命中角度，框才贴合目标本身（轴对齐包围盒会偏大）
    cv::RotatedRect rr(det.center, det.baseSize.width > 0.f ? det.baseSize : det.box.size(), det.angle);
    cv::Point2f pts[4];
    rr.points(pts);
    for (int i = 0; i < 4; ++i)
        cv::line(canvas, pts[i], pts[(i + 1) % 4], color, thickness, cv::LINE_AA);

    // 中心十字：机器视觉里判断对位偏差就看这个
    const int arm = best ? 7 : 4;
    const cv::Point c(cvRound(det.center.x), cvRound(det.center.y));
    cv::line(canvas, cv::Point(c.x - arm, c.y), cv::Point(c.x + arm, c.y), color, 1, cv::LINE_AA);
    cv::line(canvas, cv::Point(c.x, c.y - arm), cv::Point(c.x, c.y + arm), color, 1, cv::LINE_AA);

    if (!best)
        return;

    const std::string label = cv::format("%.1f%%  %.1fdeg  x%.2f",
                                        det.similarity, det.angle, det.scale);

    // 标注放在包围盒上方，越界时压到框内
    int baseY = cvRound(det.box.y) - 4;
    if (baseY < 12)
        baseY = cvRound(det.box.y) + 14;
    const int baseX = std::max(0, cvRound(det.box.x));

    cv::putText(canvas, label, cv::Point(baseX, baseY), cv::FONT_HERSHEY_SIMPLEX, 0.45,
                color, 1, cv::LINE_AA);
}

// 批量绘制：按相似度降序，第一个（最高分）加粗标注。
inline void drawDetections(cv::Mat& canvas, const std::vector<Detection>& dets,
                           const cv::Scalar& bestColor = cv::Scalar(0, 0, 255),
                           const cv::Scalar& otherColor = cv::Scalar(0, 200, 255))
{
    for (size_t i = 0; i < dets.size(); ++i)
        drawDetection(canvas, dets[i], (i == 0) ? bestColor : otherColor, i == 0);
}

} // namespace vfsm
