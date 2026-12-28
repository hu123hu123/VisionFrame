#pragma once

#include "Frame2DGraphicExport.h"
#include "GraphicProperty.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

// =============================================================================
// Frame2DGraphic —— 2D 图形数据类（零 Qt 依赖，工具程序集与界面程序集共用）
//
// 类层次（具体实现类按名称取：Frame2DGraphicFactory::create("RotatedRect")）：
//   Frame2DGraphicBase
//     ├─ Rect / RotatedRect / Circle / Ellipse / Line / Polyline / Point / Arc
//     ├─ Label         图像上的字符标签（归入图形类）
//     ├─ LineCaliper   直线卡尺（组合图形：搜索矩形 + 卡齿 + 边点 + 拟合线）
//     └─ CircleCaliper 圆弧卡尺（组合图形：扇环 + 径向卡齿 + 边点 + 拟合圆）
//
// 坐标约定：图像像素坐标，原点在图像左上角，x 向右、y 向下（与 cv::Mat 一致）。
// 图形本身不含任何渲染/交互代码；渲染与手柄交互在 FrameImageView（Frame2DGraphicItem /
// ShapeViewWidget / GraphicPropertyPage）中通过 outline()/handles()/moveHandle() 完成。
// =============================================================================

class FRAME2DGRAPHIC_API Frame2DGraphicBase
{
public:
    virtual ~Frame2DGraphicBase();

    // ---- 身份 ----
    virtual std::string typeName() const = 0;    // 工厂名："RotatedRect" / "LineCaliper" ...
    virtual std::string displayName() const = 0; // 中文名："旋转矩形" / "直线卡尺"

    // ---- 属性表（属性页自动生成控件的依据）----
    virtual std::vector<FrameGraphicProperty> properties() const { return m_props; }

    virtual double getNumber(const std::string& id) const;
    virtual void   setNumber(const std::string& id, double v);
    virtual bool   getBool(const std::string& id) const;
    virtual void   setBool(const std::string& id, bool v);
    virtual std::string getString(const std::string& id) const;
    virtual void   setString(const std::string& id, const std::string& v);
    virtual std::vector<double> getDoubles(const std::string& id) const;
    virtual void   setDoubles(const std::string& id, const std::vector<double>& v);

    // ---- 属性页按钮 ----
    virtual void fitToImage(int imgW, int imgH);    // 适应图像
    virtual void centerToImage(int imgW, int imgH); // 中心原点

    // ---- 持久化 / 拷贝 ----
    virtual std::string toJson() const;
    virtual bool fromJson(const std::string& json);
    virtual void copyFrom(const Frame2DGraphicBase& other);
    virtual std::unique_ptr<Frame2DGraphicBase> clone() const;

    // ---- 交互几何（界面侧渲染/命中/手柄用）----
    virtual std::vector<double> outline() const { return {}; }  // x0 y0 x1 y1 ... 折线
    virtual bool closed() const { return false; }
    virtual std::vector<double> handles() const { return {}; }  // x0 y0 x1 y1 ... 可拖手柄
    virtual void moveHandle(int index, double x, double y) { (void)index; (void)x; (void)y; }
    virtual void translate(double dx, double dy) { (void)dx; (void)dy; }

    // ---- 样式与界面态 ----
    bool   selected{ false };   // 界面态，不持久化
    bool   readOnly{ false };   // 结果图形：只读叠加
    bool   visible{ true };
    int    color{ 0 };          // ARGB，0=默认色
    double lineWidth{ 1.0 };
    bool   filled{ false };

protected:
    void addProp(const std::string& id, const std::string& label,
                 FrameGraphicPropType type = FrameGraphicPropType::Double,
                 double min = -1e9, double max = 1e9, double step = 1.0,
                 const std::string& unit = std::string(), bool readOnly = false);
    void addEnumProp(const std::string& id, const std::string& label,
                     const std::vector<std::string>& names);

    mutable std::map<std::string, double> m_num;
    std::string m_text;
    std::map<std::string, std::vector<double>> m_arr;
    std::vector<FrameGraphicProperty> m_props;
};

// ---------------------------------------------------------------------------
// 矩形 / 旋转矩形（origin=左上角，绕 origin 旋转；倾斜 skew 为剪切角，度）
// ---------------------------------------------------------------------------
class FRAME2DGRAPHIC_API Frame2DGraphicRect : public Frame2DGraphicBase
{
public:
    Frame2DGraphicRect();
    std::string typeName() const override { return "Rect"; }
    std::string displayName() const override { return "矩形"; }
    std::vector<double> outline() const override;
    bool closed() const override { return true; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
    void fitToImage(int imgW, int imgH) override;
    void centerToImage(int imgW, int imgH) override;
};

class FRAME2DGRAPHIC_API Frame2DGraphicRotatedRect : public Frame2DGraphicRect
{
public:
    Frame2DGraphicRotatedRect();
    std::string typeName() const override { return "RotatedRect"; }
    std::string displayName() const override { return "旋转矩形"; }
};

class FRAME2DGRAPHIC_API Frame2DGraphicCircle : public Frame2DGraphicBase
{
public:
    Frame2DGraphicCircle();
    std::string typeName() const override { return "Circle"; }
    std::string displayName() const override { return "圆"; }
    std::vector<double> outline() const override;
    bool closed() const override { return true; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
    void fitToImage(int imgW, int imgH) override;
    void centerToImage(int imgW, int imgH) override;
};

class FRAME2DGRAPHIC_API Frame2DGraphicEllipse : public Frame2DGraphicBase
{
public:
    Frame2DGraphicEllipse();
    std::string typeName() const override { return "Ellipse"; }
    std::string displayName() const override { return "椭圆"; }
    std::vector<double> outline() const override;
    bool closed() const override { return true; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
    void fitToImage(int imgW, int imgH) override;
    void centerToImage(int imgW, int imgH) override;
};

class FRAME2DGRAPHIC_API Frame2DGraphicLine : public Frame2DGraphicBase
{
public:
    Frame2DGraphicLine();
    std::string typeName() const override { return "Line"; }
    std::string displayName() const override { return "线段"; }
    std::vector<double> outline() const override;
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
};

class FRAME2DGRAPHIC_API Frame2DGraphicPolyline : public Frame2DGraphicBase
{
public:
    Frame2DGraphicPolyline();
    std::string typeName() const override { return "Polyline"; }
    std::string displayName() const override { return "折线"; }
    std::vector<double> outline() const override;
    bool closed() const override { return m_num.count("closed") && m_num.at("closed") != 0.0; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
};

class FRAME2DGRAPHIC_API Frame2DGraphicPoint : public Frame2DGraphicBase
{
public:
    Frame2DGraphicPoint();
    std::string typeName() const override { return "Point"; }
    std::string displayName() const override { return "点"; }
    std::vector<double> outline() const override;
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
};

class FRAME2DGRAPHIC_API Frame2DGraphicArc : public Frame2DGraphicBase
{
public:
    Frame2DGraphicArc();
    std::string typeName() const override { return "Arc"; }
    std::string displayName() const override { return "圆弧"; }
    std::vector<double> outline() const override;
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
};

// 字符标签：锚点（origin）+ 文本 + 字号；界面用 Qt 字体渲染（支持中文）
class FRAME2DGRAPHIC_API Frame2DGraphicLabel : public Frame2DGraphicBase
{
public:
    Frame2DGraphicLabel();
    std::string typeName() const override { return "Label"; }
    std::string displayName() const override { return "标签"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
    void centerToImage(int imgW, int imgH) override;
};

// ---------------------------------------------------------------------------
// 直线卡尺：搜索矩形（中心 + 长/深 + 方向角）+ 卡齿 + 结果（边点 / 拟合线）
//   几何：u=(cosθ,sinθ) 沿长度 sizeX，v=(-sinθ,cosθ) 沿搜索深度 sizeY
// ---------------------------------------------------------------------------
class FRAME2DGRAPHIC_API Frame2DGraphicLineCaliper : public Frame2DGraphicBase
{
public:
    Frame2DGraphicLineCaliper();
    std::string typeName() const override { return "LineCaliper"; }
    std::string displayName() const override { return "直线卡尺"; }
    std::vector<double> outline() const override;
    bool closed() const override { return true; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
    void fitToImage(int imgW, int imgH) override;
    void centerToImage(int imgW, int imgH) override;

    // 每个卡齿的采样线段：x1 y1 x2 y2（每齿 4 个 double）
    std::vector<double> teethSegments() const;
};

// 圆弧卡尺：扇环（中心 + 内/外半径 + 起止角）+ 径向卡齿 + 结果（边点 / 拟合圆）
class FRAME2DGRAPHIC_API Frame2DGraphicCircleCaliper : public Frame2DGraphicBase
{
public:
    Frame2DGraphicCircleCaliper();
    std::string typeName() const override { return "CircleCaliper"; }
    std::string displayName() const override { return "圆弧卡尺"; }
    std::vector<double> outline() const override;
    bool closed() const override { return true; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y) override;
    void translate(double dx, double dy) override;
    void fitToImage(int imgW, int imgH) override;
    void centerToImage(int imgW, int imgH) override;

    // 每个卡齿的采样线段：x1 y1 x2 y2（每齿 4 个 double）
    std::vector<double> teethSegments() const;
};

// ---------------------------------------------------------------------------
// 工厂：按名称创建（属性页「图形类型」下拉用 typeNames()）
// ---------------------------------------------------------------------------
class FRAME2DGRAPHIC_API Frame2DGraphicFactory
{
public:
    static std::unique_ptr<Frame2DGraphicBase> create(const std::string& typeName);
    static std::vector<std::string> typeNames();
    static std::string displayNameOf(const std::string& typeName);
};
