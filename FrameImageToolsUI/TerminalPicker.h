#pragma once

#include <QDialog>
#include <QPair>
#include <QString>
#include <QVector>

#include <vector>

#include "ToolEditorHost.h" // PortInfo

namespace Ui {
class TerminalPicker;
}

// 终端选择结果（终端模型 v2）：选了已有终端，或在 ToolBlock 上新建了一个自定义终端。
struct TerminalPickResult
{
    enum class Kind
    {
        None,     // 取消 / 没选
        Existing, // 选了一个已有终端（把它显示到节点上）
        New       // 新建用户自定义终端（仅 ToolBlock）
    };

    Kind    kind{ Kind::None };
    QString name;                  // Existing=终端 name；New=新终端的标识名
    int     type{ 0 };             // New：PinType
    bool    isInput{ true };       // New：方向
    QString description;           // New：说明
    QString bindingKey;            // New：绑定候选 key（空=不绑定）
};

// 终端树：列出工具/容器**注册的全部终端**，已经显示的置灰不可选。
//
// 层级（按数据类型分组，对标 VisionPro 的 Terminal 树）：
//   FormatTool                     ← 根节点 = 工具类名
//     Image (2)                    ← 类型分组
//       V0       Image  输入  已显示（灰）
//     Double (2)
//       V2       Double 输入  可添加
//
// 面板「添加终端」按钮、3D 面板、节点右键菜单共用同一个对话框实现。
// ToolBlock 容器额外允许「新建输入/输出终端」并绑定到子图里的某个终端。
class TerminalPicker : public QDialog
{
    Q_OBJECT
public:
    // 可选能力（默认 = 老行为：只从已有终端里挑一个未显示的）
    struct Options
    {
        bool allowCreate{ false };      // 允许新建用户自定义终端（仅 ToolBlock）
        bool defaultIsInput{ true };    // 新建时的默认方向
        bool lockDirection{ false };    // 新建时方向不可改（右键「添加输入终端」）
        // 绑定候选：(key, 显示名)。key 原样回传，由调用方解释（nodeId + pin）。
        QVector<QPair<QString, QString>> bindings;
        QString hint;                   // 树上方的一行说明（可空）
    };

    explicit TerminalPicker(QWidget* parent, const QString& toolClassName,
                            const std::vector<PortInfo>& all,
                            const Options& options = Options());
    ~TerminalPicker() override;

    // 选中的终端名；取消或没选中返回空（老语义）
    QString pickedName() const { return m_result.kind == TerminalPickResult::Kind::Existing
                                         ? m_result.name
                                         : QString(); }

    // 完整结果（含新建）
    const TerminalPickResult& result() const { return m_result; }

    // 老接口：返回选中的终端名（空=取消）
    static QString pick(QWidget* parent, const QString& toolClassName,
                        const std::vector<PortInfo>& all);

    // 新接口：选已有终端或新建自定义终端
    static TerminalPickResult pickEx(QWidget* parent, const QString& toolClassName,
                                     const std::vector<PortInfo>& all,
                                     const Options& options = Options());

private:
    void acceptCurrent();
    void buildCreateSection();
    void acceptCreate();
    void refreshCreateState();

    Ui::TerminalPicker* ui{ nullptr };
    QString             m_toolClassName;
    Options             m_options;
    TerminalPickResult  m_result;

    class QLineEdit*   m_newName{ nullptr };
    class QComboBox*   m_newDir{ nullptr };
    class QComboBox*   m_newType{ nullptr };
    class QComboBox*   m_newBind{ nullptr };
    class QPushButton* m_createBtn{ nullptr };
    class QLabel*      m_createHint{ nullptr };
};
