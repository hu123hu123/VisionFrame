#pragma once

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QChildEvent>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QObject>
#include <QPointer>
#include <QPushButton>
#include <QWidget>

// =============================================================================
// VisionPro 风格工具页面外观（纯 QSS + 说明条联动，改逻辑不改参数页）
//
// 只作用于工具参数面板根控件（ToolPanel / PointCloudToolWidget）及其子控件，
// 不影响主窗口、蓝图编辑器与显示区：
//   - 经典浅灰底（#F0F0F0）、Segoe UI / 微软雅黑 12px、紧凑行高
//   - 顶部经典页签（白底蓝字选中态、顶部蓝线）、工具条灰条
//   - 两列属性表单：白底内凹细边输入框、经典渐变按钮、灰色表头
//   - 底部说明条：鼠标移入/聚焦任意参数控件时，显示该参数对应说明
//     （优先控件 toolTip，其次取 QFormLayout 左侧标签文字 + 控件类型提示）
//
// 两个界面程序集（FrameImageToolsUI / FramePointToolsUI）各自编译一份，故为 header-only。
// =============================================================================
namespace vfskin
{

inline QString styleSheet()
{
    return QStringLiteral(R"QSS(
ToolPanel, PointCloudToolWidget {
    background-color: #F0F0F0;
    color: #1E1E1E;
    font-family: "Segoe UI", "Microsoft YaHei UI", "Microsoft YaHei";
    font-size: 12px;
}
QWidget#m_toolbar {
    background-color: #E4E4E4;
    border-bottom: 1px solid #B8B8B8;
}
QLabel { background: transparent; color: #1E1E1E; }
QLabel#m_status { color: #2B4A6F; }
QLabel#m_help {
    background-color: #E9E9E9;
    border-top: 1px solid #B8B8B8;
    color: #333333;
    padding: 4px 6px;
}
QLabel#m_summary { color: #333333; }

/* ----- 顶部经典页签 ----- */
QTabBar#m_tabBar { background: transparent; }
QTabBar#m_tabBar::tab {
    background: #DEDEDE;
    border: 1px solid #9A9A9A;
    border-bottom: none;
    padding: 4px 16px;
    margin-right: 2px;
    min-width: 58px;
    color: #333333;
}
QTabBar#m_tabBar::tab:selected {
    background: #FAFAFA;
    color: #0B4F9C;
    font-weight: 600;
    border-top: 2px solid #2A6FBF;
}
QTabBar#m_tabBar::tab:hover:!selected { background: #EDF3FA; }
QStackedWidget#m_pages {
    background: #FAFAFA;
    border: 1px solid #9A9A9A;
    border-top: none;
}
QStackedWidget#m_stack {
    background: #FAFAFA;
    border: 1px solid #9A9A9A;
}
QStackedWidget#m_displayStack {
    background: #101418;
    border: 1px solid #9A9A9A;
}
QWidget#m_paramPanel { background: #F0F0F0; }
/* 显示区顶部「记录」选择条（工具面板 / 3D 面板共用） */
QWidget#m_recordBar {
    background-color: #E4E4E4;
    border-bottom: 1px solid #B8B8B8;
}
QLabel#m_recordLabel { color: #333333; }

/* ----- 按钮 ----- */
QPushButton {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #FCFCFC, stop:0.5 #F2F2F2, stop:1 #E6E6E6);
    border: 1px solid #8C8C8C;
    border-radius: 1px;
    padding: 3px 10px;
    min-height: 18px;
    color: #1E1E1E;
}
QPushButton:hover { background: #EEF6FD; border-color: #3C7FB1; }
QPushButton:pressed { background: #D8E8F7; border-color: #2A6FBF; padding-top: 4px; padding-bottom: 2px; }
QPushButton:disabled { background: #F1F1F1; color: #9A9A9A; border-color: #C2C2C2; }
QPushButton#m_runBtn { font-weight: 600; color: #0B4F9C; padding: 3px 12px; }
QPushButton#m_runBtn:disabled { color: #9A9A9A; }

/* ----- 输入控件（内凹细边白底） ----- */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {
    background-color: #FFFFFF;
    border: 1px solid #7F7F7F;
    border-radius: 0px;
    padding: 1px 4px;
    min-height: 19px;
    color: #1E1E1E;
    selection-background-color: #B7D9F5;
    selection-color: #000000;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus,
QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid #2A6FBF; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled {
    background: #ECECEC; color: #8C8C8C; border-color: #BDBDBD;
}
QComboBox QAbstractItemView {
    background: #FFFFFF;
    border: 1px solid #7F7F7F;
    selection-background-color: #CDE4F8;
    selection-color: #000000;
    outline: 0;
}
QCheckBox { background: transparent; spacing: 5px; }
QCheckBox:disabled { color: #9A9A9A; }

/* ----- 分组框 ----- */
QGroupBox {
    border: 1px solid #B5B5B5;
    border-radius: 0px;
    margin-top: 14px;
    padding-top: 6px;
    background: transparent;
    font-weight: 600;
    color: #1E4F87;
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 6px;
    padding: 0 3px;
}

/* ----- 表格 / 树（终端页） ----- */
QTableWidget, QTableView, QTreeWidget, QTreeView, QListWidget {
    background: #FFFFFF;
    alternate-background-color: #F4F8FC;
    border: 1px solid #8C8C8C;
    gridline-color: #D6D6D6;
    selection-background-color: #CDE4F8;
    selection-color: #000000;
}
QHeaderView::section {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #F5F5F5, stop:1 #E4E4E4);
    border: none;
    border-right: 1px solid #C3C3C3;
    border-bottom: 1px solid #A8A8A8;
    padding: 3px 5px;
    color: #222222;
    font-weight: 500;
}
QTableCornerButton::section {
    background: #E4E4E4;
    border: none;
    border-right: 1px solid #C3C3C3;
    border-bottom: 1px solid #A8A8A8;
}

/* ----- 经典窄滚动条 ----- */
QScrollBar:vertical { background: #E9E9E9; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: #C2C2C2; min-height: 20px; border: 1px solid #A8A8A8; }
QScrollBar::handle:vertical:hover { background: #A9C7E8; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar:horizontal { background: #E9E9E9; height: 12px; margin: 0; }
QScrollBar::handle:horizontal { background: #C2C2C2; min-width: 20px; border: 1px solid #A8A8A8; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
)QSS");
}

inline QString describe(QWidget* w, QWidget* root)
{
    if (!w || !root || w == root)
        return QString();

    if (!w->toolTip().isEmpty())
        return w->toolTip();

    if (auto* cb = qobject_cast<QCheckBox*>(w))
        return cb->text().isEmpty()
                   ? QString()
                   : QString::fromUtf8("【%1】勾选启用 / 取消禁用；修改后立即生效").arg(cb->text());

    // 取 QFormLayout 左侧标签文字作为参数名
    QString label;
    const auto forms = root->findChildren<QFormLayout*>();
    for (QFormLayout* fl : forms)
    {
        if (!fl)
            continue;
        const int rows = fl->rowCount();
        for (int r = 0; r < rows && label.isEmpty(); ++r)
        {
            QLayoutItem* fi = fl->itemAt(r, QFormLayout::FieldRole);
            if (!fi)
                continue;
            bool match = false;
            if (QWidget* fw = fi->widget())
            {
                match = (fw == w || fw->isAncestorOf(w));
            }
            else if (QLayout* lay = fi->layout())
            {
                if (lay->indexOf(w) >= 0)
                    match = true;
                else
                {
                    const auto kids = lay->findChildren<QWidget*>();
                    for (QWidget* cw : kids)
                    {
                        if (cw == w || cw->isAncestorOf(w))
                        {
                            match = true;
                            break;
                        }
                    }
                }
            }
            if (!match)
                continue;
            if (QLayoutItem* li = fl->itemAt(r, QFormLayout::LabelRole))
            {
                if (auto* lab = qobject_cast<QLabel*>(li->widget()))
                {
                    label = lab->text();
                    if (!label.isEmpty())
                        return QString::fromUtf8("【%1】%2").arg(label, [w]() {
                            if (qobject_cast<QAbstractSpinBox*>(w))
                                return QString::fromUtf8("输入数值或点击微调按钮调整；修改后立即生效。");
                            if (qobject_cast<QComboBox*>(w))
                                return QString::fromUtf8("从下拉列表选择；修改后立即生效。");
                            if (qobject_cast<QLineEdit*>(w))
                                return QString::fromUtf8("输入文本 / 路径；修改后立即生效。");
                            return QString::fromUtf8("修改后立即生效。");
                        }());
                }
            }
        }
    }
    return QString();
}

// 说明条联动：拦截根控件下所有子控件的 Enter / FocusIn / 点击事件，
// 同时用 ChildAdded 钩住运行时动态加入的参数页（ToolPanel::setParamPage）。
class HelpTracker : public QObject
{
public:
    HelpTracker(QWidget* root, QLabel* help, const QString& defaultText)
        : QObject(root)
        , m_root(root)
        , m_help(help)
        , m_default(defaultText)
    {
    }

    void hook(QObject* o)
    {
        if (!o || o == m_help)
            return;
        if (o->property("vfskinHooked").toBool())
            return;
        o->setProperty("vfskinHooked", true);
        o->installEventFilter(this);
        if (auto* w = qobject_cast<QWidget*>(o))
        {
            const auto kids = w->findChildren<QWidget*>();
            for (QWidget* c : kids)
                hook(c);
        }
    }

    bool eventFilter(QObject* obj, QEvent* ev) override
    {
        if (!m_root || !m_help)
            return false;
        const QEvent::Type t = ev->type();
        if (t == QEvent::ChildAdded)
        {
            auto* ce = static_cast<QChildEvent*>(ev);
            if (ce)
                hook(ce->child());
            return false;
        }
        if (t == QEvent::Enter || t == QEvent::FocusIn || t == QEvent::MouseButtonPress)
        {
            auto* w = qobject_cast<QWidget*>(obj);
            if (w && w != m_root && w != m_help)
            {
                const QString text = describe(w, m_root);
                if (!text.isEmpty() && m_help->text() != text)
                    m_help->setText(text);
            }
        }
        return false;
    }

private:
    QPointer<QWidget> m_root;
    QPointer<QLabel>  m_help;
    QString           m_default;
};

// 给面板根控件套上 VisionPro 外观，并把底部说明条绑定到参数控件。
inline void install(QWidget* root, QLabel* help, const QString& defaultText)
{
    if (!root)
        return;
    root->setStyleSheet(styleSheet());
    if (help)
    {
        help->setWordWrap(true);
        // 说明条贴底通栏：当前参数 tooltip 可能较长，至少留两行高度不被压扁裁字
        help->setMinimumHeight(34);
        if (!defaultText.isEmpty())
            help->setText(defaultText);
    }
    auto* tracker = new HelpTracker(root, help, defaultText);
    tracker->setObjectName(QStringLiteral("vfskinHelpTracker"));
    tracker->hook(root);
}

} // namespace vfskin
