#pragma once

#include "Frame3DGraphicExport.h"
#include "GraphicProperty.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

// =============================================================================
// Frame3DGraphic —— 3D 图形数据类（零 Qt 依赖；坐标=点云世界坐标，单位米，Z 朝上）
//
// 类层次（具体实现类按名称取：Frame3DGraphicFactory::create("Box")）：
//   Frame3DGraphicBase
//     ├─ Marker（点标记） / Segment（线段） / Polyline（折线） / Label（3D 标签）
//     ├─ Box（OBB：中心 + 三边长 + 欧拉角；8 个角点手柄可拖，用于 3D 模板框选）
//     └─ Plane / Sphere / Cylinder（拟合结果图形）
//
// 渲染、拾取、手柄交互在 FrameImageView 的 PointCloudCanvas（QPainter 屏幕叠加层）中实现。
// =============================================================================

class FRAME3DGRAPHIC_API Frame3DGraphicBase
{
public:
    virtual ~Frame3DGraphicBase();

    virtual std::string typeName() const = 0;
    virtual std::string displayName() const = 0;
    virtual std::vector<FrameGraphicProperty> properties() const { return m_props; }

    virtual double getNumber(const std::string& id) const;
    virtual void   setNumber(const std::string& id, double v);
    virtual bool   getBool(const std::string& id) const;
    virtual void   setBool(const std::string& id, bool v);
    virtual std::string getString(const std::string& id) const;
    virtual void   setString(const std::string& id, const std::string& v);
    virtual std::vector<double> getDoubles(const std::string& id) const;
    virtual void   setDoubles(const std::string& id, const std::vector<double>& v);

    virtual std::string toJson() const;
    virtual bool fromJson(const std::string& json);
    virtual void copyFrom(const Frame3DGraphicBase& other);
    virtual std::unique_ptr<Frame3DGraphicBase> clone() const;

    // 交互几何：手柄（x y z 三元组）与拖拽（世界坐标）
    virtual std::vector<double> handles() const { return {}; }
    virtual void moveHandle(int index, double x, double y, double z) { (void)index; (void)x; (void)y; (void)z; }
    virtual void translate(double dx, double dy, double dz) { (void)dx; (void)dy; (void)dz; }
    virtual bool containsPoint(double x, double y, double z) const { (void)x; (void)y; (void)z; return false; }

    // 旋转轴手柄（选中时在视图中心显示三条轴，可拖拽绕轴旋转）
    //   center：旋转中心世界坐标；axes：3x3 行主序，每行一条世界空间单位轴（X/Y/Z）
    virtual bool rotationFrame(double center[3], double axes[9]) const
    {
        (void)center; (void)axes; return false;
    }
    // 绕 rotationFrame 的第 axis 条轴旋转 angleDeg 度；返回是否生效
    virtual bool rotateAboutAxis(int axis, double angleDeg) { (void)axis; (void)angleDeg; return false; }

    // 样式与界面态
    bool   selected{ false };
    bool   readOnly{ false };
    bool   visible{ true };
    int    color{ 0 };       // ARGB，0=默认色
    double lineWidth{ 1.0 };
    bool   filled{ false };

protected:
    void addProp(const std::string& id, const std::string& label,
                 FrameGraphicPropType type = FrameGraphicPropType::Double,
                 double min = -1e9, double max = 1e9, double step = 0.001,
                 const std::string& unit = std::string(), bool readOnly = false);
    void addEnumProp(const std::string& id, const std::string& label,
                     const std::vector<std::string>& names);

    mutable std::map<std::string, double> m_num;
    std::string m_text;
    std::map<std::string, std::vector<double>> m_arr;
    std::vector<FrameGraphicProperty> m_props;
};

class FRAME3DGRAPHIC_API Frame3DGraphicMarker : public Frame3DGraphicBase
{
public:
    Frame3DGraphicMarker();
    std::string typeName() const override { return "Marker"; }
    std::string displayName() const override { return "3D 点"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

class FRAME3DGRAPHIC_API Frame3DGraphicSegment : public Frame3DGraphicBase
{
public:
    Frame3DGraphicSegment();
    std::string typeName() const override { return "Segment"; }
    std::string displayName() const override { return "3D 线段"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

class FRAME3DGRAPHIC_API Frame3DGraphicPolyline : public Frame3DGraphicBase
{
public:
    Frame3DGraphicPolyline();
    std::string typeName() const override { return "Polyline"; }
    std::string displayName() const override { return "3D 折线"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

class FRAME3DGRAPHIC_API Frame3DGraphicLabel : public Frame3DGraphicBase
{
public:
    Frame3DGraphicLabel();
    std::string typeName() const override { return "Label"; }
    std::string displayName() const override { return "3D 标签"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

// OBB：中心 + 三边长（sizeX/Y/Z，沿盒子局部轴）+ 欧拉角 rx/ry/rz（度，R = Rz·Ry·Rx，与点云变换工具一致）
class FRAME3DGRAPHIC_API Frame3DGraphicBox : public Frame3DGraphicBase
{
public:
    Frame3DGraphicBox();
    std::string typeName() const override { return "Box"; }
    std::string displayName() const override { return "3D 包围盒"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
    bool containsPoint(double x, double y, double z) const override;
    bool rotationFrame(double center[3], double axes[9]) const override;
    bool rotateAboutAxis(int axis, double angleDeg) override;

    // 8 个角点世界坐标（每点 x y z；索引位：bit0=X, bit1=Y, bit2=Z），顺序与 handles() 一致
    std::vector<double> corners() const;
    // 取盒子姿态矩阵（3x3 行主序：R = Rz*Ry*Rx）
    void rotationMatrix(double R[9]) const;
};

// 2D 矩形区域（对应 VisionPro 的 CogRectangleAffine 映射到 XY 平面）：
//   中心 (centerX, centerY, centerZ) + 局部 X/Y 边长 (sideXLength, sideYLength)
//   + 绕 Z 轴旋转角 rotation（度）。四个角点手柄可拖拽缩放，旋转轴绕 Z 旋转。
class FRAME3DGRAPHIC_API Frame3DGraphicRect : public Frame3DGraphicBase
{
public:
    Frame3DGraphicRect();
    std::string typeName() const override { return "Rect"; }
    std::string displayName() const override { return "2D 区域矩形"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
    bool containsPoint(double x, double y, double z) const override;
    bool rotationFrame(double center[3], double axes[9]) const override;
    bool rotateAboutAxis(int axis, double angleDeg) override;

    // 4 个角点世界坐标（x y z 各 4 点，顺序：(-,-) (+,-) (+,+) (-,+)）
    std::vector<double> corners() const;
};

class FRAME3DGRAPHIC_API Frame3DGraphicPlane : public Frame3DGraphicBase
{
public:
    Frame3DGraphicPlane();
    std::string typeName() const override { return "Plane"; }
    std::string displayName() const override { return "平面"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

class FRAME3DGRAPHIC_API Frame3DGraphicSphere : public Frame3DGraphicBase
{
public:
    Frame3DGraphicSphere();
    std::string typeName() const override { return "Sphere"; }
    std::string displayName() const override { return "球"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

class FRAME3DGRAPHIC_API Frame3DGraphicCylinder : public Frame3DGraphicBase
{
public:
    Frame3DGraphicCylinder();
    std::string typeName() const override { return "Cylinder"; }
    std::string displayName() const override { return "圆柱"; }
    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
};

// 3D 直线卡尺（组合图形）：搜索矩形框（中心 + 搜索方向 dir + 平面法向 normal + 长/深 + 厚度容差 band）
//   + 卡齿采样线 + 结果（边点 edgePoints / 拟合 3D 直线 fitLine）。
// 几何：U = normalize(dir) 沿搜索方向；V = normalize(cross(normal, U)) 沿搜索深度。
class FRAME3DGRAPHIC_API Frame3DGraphicLineCaliper : public Frame3DGraphicBase
{
public:
    Frame3DGraphicLineCaliper();
    std::string typeName() const override { return "LineCaliper3D"; }
    std::string displayName() const override { return "3D 直线卡尺"; }

    // 局部坐标系：U 搜索方向、V 深度方向、N 平面法向（单位向量）
    void frame(double U[3], double V[3], double N[3]) const;
    // 搜索框 4 个角点世界坐标（x y z 各 4 点，顺序：(-u,-v) (+u,-v) (+u,+v) (-u,+v)）
    std::vector<double> corners() const;
    // 每个卡齿的采样线段（每齿 x1 y1 z1 x2 y2 z2）
    std::vector<double> teethSegments() const;

    std::vector<double> handles() const override;
    void moveHandle(int index, double x, double y, double z) override;
    void translate(double dx, double dy, double dz) override;
    bool rotationFrame(double center[3], double axes[9]) const override;
    bool rotateAboutAxis(int axis, double angleDeg) override;
};

class FRAME3DGRAPHIC_API Frame3DGraphicFactory
{
public:
    static std::unique_ptr<Frame3DGraphicBase> create(const std::string& typeName);
    static std::vector<std::string> typeNames();
    static std::string displayNameOf(const std::string& typeName);
};
