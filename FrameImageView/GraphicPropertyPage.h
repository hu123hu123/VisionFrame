#pragma once

#include "FrameImageViewExport.h"
#include "Frame2DGraphic.h"
#include "Frame3DGraphic.h"

#include <QStringList>
#include <QWidget>
#include <vector>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;
class QPushButton;
class QRadioButton;

// 图形属性页（对标 VisionPro 图形页，无空间树）：
//   图形类型下拉（按工厂 typeNames）、当前图形下拉 + 新建/删除、
//   所选空间（固定「使用输入图像空间」）、选择模式（原点/中心/3 点）、
//   由 properties() 描述符自动生成的数值区（原点/边长/旋转/倾斜/卡齿/极性…）、
//   适应图像 / 中心原点 按钮。
// 可嵌入工具参数页（setCompactMode 隐藏类型/图形选择/新建删除/空间行，只留属性 + 选择模式 + 按钮），
// 也可独立使用（ToolPanel 不再单独开「图形」页，改为各工具参数页内嵌本控件）。
class FRAMEIMAGEVIEW_API GraphicPropertyPage : public QWidget
{
    Q_OBJECT
public:
    explicit GraphicPropertyPage(QWidget* parent = nullptr);

    // 2D / 3D 二选一绑定（非拥有指针）
    void setGraphics2D(const std::vector<Frame2DGraphicBase*>& graphics, int currentIndex, int imgW, int imgH);
    void setGraphics3D(const std::vector<Frame3DGraphicBase*>& graphics, int currentIndex);
    void setImageSize(int imgW, int imgH);
    void setSelectedIndex(int index);
    int  selectedIndex() const { return m_current; }
    void refreshValues();        // 仅刷新控件值（不触发 graphicEdited）
    void setCreateTypeVisible(bool on);
    void setTypeEnabled(bool on);
    void setSupportedTypes(const std::vector<std::string>& names); // 空=全部工厂类型
    void setCompactMode(bool on);            // 内嵌用：隐藏类型/图形/空间行与新建删除按钮
    void setPropertyFilter(const QStringList& ids); // 只显示并指定顺序的属性（空=全部）
    void setCreateMode(int mode);            // 0=原点 1=中心 2=3 点
    int  createMode() const;
    QString currentTypeName() const;         // 类型下拉当前选中的工厂名
    bool is3D() const { return m_is3D; }

signals:
    void graphicEdited();                       // 属性页修改了当前图形
    void typeChangeRequested(const QString& typeName);
    void createRequested();
    void deleteRequested();
    void selectionChanged(int index);
    void createModeChanged(int mode);

private:
    void rebuildForCurrent();
    void buildRows();
    void clearRows();
    void applyEdit();

    QWidget*     m_rowHeader{ nullptr };
    QWidget*     m_rowSpace{ nullptr };
    QWidget*     m_rowMode{ nullptr };
    QComboBox*   m_typeCombo{ nullptr };
    QComboBox*   m_graphicCombo{ nullptr };
    QPushButton* m_newBtn{ nullptr };
    QPushButton* m_delBtn{ nullptr };
    QPushButton* m_fitBtn{ nullptr };
    QPushButton* m_centerBtn{ nullptr };
    QRadioButton* m_modeOrigin{ nullptr };
    QRadioButton* m_modeCenter{ nullptr };
    QRadioButton* m_mode3Points{ nullptr };
    QLabel*      m_spaceLabel{ nullptr };
    QFormLayout* m_form{ nullptr };
    QWidget*     m_rowsHost{ nullptr };

    std::vector<Frame2DGraphicBase*> m_g2;
    std::vector<Frame3DGraphicBase*> m_g3;
    bool  m_is3D{ false };
    bool  m_compact{ false };
    int   m_current{ -1 };
    int   m_imgW{ 0 }, m_imgH{ 0 };
    bool  m_updating{ false };
    bool  m_rowsBuilt{ false };
    Frame2DGraphicBase* m_rowG2{ nullptr };
    Frame3DGraphicBase* m_rowG3{ nullptr };
    std::vector<std::string> m_supportedTypes;
    QStringList m_propFilter;

    struct Row
    {
        FrameGraphicProperty prop;
        QWidget* widget{ nullptr };
    };
    std::vector<Row> m_rows;
};
