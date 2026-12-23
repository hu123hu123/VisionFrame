#pragma once

/**
 * @file LinkEditorFactory.h
 * @brief 链路参数编辑器的契约与注册表（**页面分离的唯一入口**）。
 *
 * 分层：
 *   - 通信库 `QTCommunication.dll`：只管链路对象，不认识任何界面；
 *   - 控件库 `QTCommunicationCtrl.dll`：本文件 + 各链路的具体参数页；
 *   - 宿主（上位机）：只经 `LinkEditorFactory` 取页面，不认识任何具体页类。
 *
 * 与通信库的分工方式完全一致：**一个契约 + 一个注册表 + 一行注册宏**。
 * 新增一种链路的参数页 = 写一个类继承 `ILinkEditor`（同时继承 QWidget），
 * 在 .cpp 末尾写一行 `QTC_REGISTER_LINK_EDITOR(...)`，本文件与工厂都不用改。
 *
 * 实现约定（必须遵守）：
 *   1. 实现类必须同时继承 QWidget，且 **QWidget 必须是第一个基类**，`widget()` 返回 `this`；
 *   2. 页面的读写只经 `setParams()` / `params()`，内部自行决定控件布局；
 *   3. 生命周期归 Qt 容器：宿主只 `addWidget(editor->widget())`，
 *      **不要 delete 取到的 `ILinkEditor*`**（它不是多态基类指针，删除请走 widget()）。
 *
 * @code
 * // 宿主侧：枚举可用链路 → 选出类型 → 拿到对应页面
 * for (const LinkEditorInfo& info : LinkEditorFactory::availableTypes()) {
 *     combo->addItem(info.displayName, info.typeId);
 * }
 * ILinkEditor* editor = LinkEditorFactory::create(QStringLiteral("tcp-client"), parent);
 * if (editor) {
 *     editor->setParams(link->params());   // 回填现有配置
 *     layout->addWidget(editor->widget());
 * }
 * link->open(editor->params(), error);     // 页面 → 参数 → open
 * @endcode
 */

#include <QString>
#include <QWidget>

#include <string>
#include <vector>

#include "QTCommunication/CommLink.h"

#ifndef QTCOMMUNICATIONCTRL_API
#  if defined(QTCOMMUNICATIONCTRL_LIBRARY)
#    define QTCOMMUNICATIONCTRL_API Q_DECL_EXPORT
#  else
#    define QTCOMMUNICATIONCTRL_API Q_DECL_IMPORT
#  endif
#endif

/**
 * @brief 一个链路的参数编辑页。宿主与具体页类之间唯一的抽象边界。
 *
 * 页面与链路对象**不互相引用**：页面只认 `comm::LinkParams` 这一个键值载体，
 * 因此页面可以被任意链路复用，链路也不需要知道自己的界面长什么样。
 */
class QTCOMMUNICATIONCTRL_API ILinkEditor {
public:
    virtual ~ILinkEditor() = default;

    /**
     * @brief 页面控件本体。
     *
     * 实现类即控件，返回 `this`。宿主把它 `addWidget` 进自己的布局即可。
     *
     * @return 控件指针，**生命周期归 Qt 父对象**；不要 delete 本接口指针。
     */
    virtual QWidget* widget() = 0;

    /**
     * @brief 参数 → 页面。
     *
     * 缺失的键保持页面当前值，未知键忽略——因此可以安全地用它做"局部回填"。
     *
     * @param params 键值参数（通常来自 `link->params()` 或工程文件），调用方拥有，函数只读。
     * @note 不触发 `edited()` 信号。
     */
    virtual void setParams(const comm::LinkParams& params) = 0;

    /**
     * @brief 页面 → 参数。
     *
     * 输出覆盖页面上的全部字段（含内嵌的公共选项区），可直接作为 `ILink::open()` 的入参。
     *
     * @return 键值参数副本，调用方拥有。
     * @note 返回值**未校验**；提交前请先调 isConfigValid()。
     */
    virtual comm::LinkParams params() const = 0;

    /**
     * @brief 即时校验页面取值。
     *
     * 内部调用 `comm::validateConfig()`，校验规则只有库一份，页面不复写。
     * 界面是否需要红框由宿主决定，本方法只提供结论。
     *
     * @param reason 调用方拥有，可为 nullptr；仅在校验失败时写入首个不合法项的原因（UTF-8 → QString），
     *               成功时不修改内容。
     * @retval true  页面取值合法，可以直接 open。
     * @retval false 至少一项非法，见 reason。
     */
    virtual bool isConfigValid(QString* reason = nullptr) const = 0;

    /**
     * @brief 切换只读模式。
     *
     * 用于"连接期间锁定参数"：控件置灰但值仍可读取，`params()` 照常返回。
     *
     * @param editable true = 可编辑；false = 只读。
     */
    virtual void setEditable(bool editable) = 0;
};

/// 一种可用的参数页。
struct LinkEditorInfo {
    QString typeId;      ///< 与 ILink::typeId() 对应，如 "tcp-client"
    QString displayName; ///< 界面显示名（中文）
};

/**
 * @brief 参数页工厂：按 typeId 建页面、枚举全部已注册的页面。
 *
 * 只有静态方法，注册表在 .cpp 内部，因此导出类没有 STL 成员（不触发 C4251）。
 */
class QTCOMMUNICATIONCTRL_API LinkEditorFactory {
public:
    /**
     * @brief 该 typeId 是否有可用页面。
     *
     * @param typeId 链路类型标识，与 `ILink::typeId()` 对应（如 "tcp-client"）。
     * @retval true  有页面，create 会成功。
     * @retval false 没注册页面（例如新增了链路但还没写参数页）。
     */
    static bool has(const QString& typeId);

    /**
     * @brief 按 typeId 新建一个参数页。
     *
     * @param typeId 链路类型标识，与 `ILink::typeId()` 对应。
     * @param parent 交给 Qt 的父对象，可为 nullptr；**页面生命周期由父对象管理**。
     * @return 新建的页面（用 `widget()` 取控件加入布局）；未注册该 typeId 时返回 nullptr。
     * @warning 返回的不是多态基类指针，**不要 delete 它**；要销毁请 `widget()->deleteLater()`
     *          或交给 Qt 容器。每次调用都返回新对象，互不共享状态。
     */
    static ILinkEditor* create(const QString& typeId, QWidget* parent = nullptr);

    /**
     * @brief 枚举全部已注册的页面。
     *
     * 按注册顺序返回，与 `comm::LinkFactory::availableTypes()` 的 typeId 一一对应，
     * 可直接用来填界面下拉框。
     *
     * @return 页面列表（typeId + 中文显示名）；只会包含"链路与页面都注册了"的类型。
     */
    static std::vector<LinkEditorInfo> availableTypes();
};

namespace linkeditor {

/**
 * @brief 底层登记入口：把一种参数页注册进工厂。
 *
 * **一般不用直接调用**，写 `QTC_REGISTER_LINK_EDITOR` 即可（它负责生成构造器）。
 *
 * @param typeId      链路类型标识，不能为空，且不能与已注册的重复（重复时先到者生效）。
 * @param displayName 界面显示名（UTF-8 中文），可为 nullptr（按空串处理）。
 * @param factory     构造器函数指针，不能为 nullptr；每次调用应返回新页面。
 * @retval true  登记成功。
 * @retval false 参数为空 / factory 为空 / 该 typeId 已注册。
 * @note 必须在 QTCommunicationCtrl 程序集内调用（注册表是本模块的静态变量）。
 */
QTCOMMUNICATIONCTRL_API bool registerLinkEditorFactory(const char* typeId,
                                                       const char* displayName,
                                                       ILinkEditor* (*factory)(QWidget*));

/**
 * @brief 类型反射式登记：只写页面类名，登记器自己生成构造器。
 *
 * 由 `QTC_REGISTER_LINK_EDITOR` 宏调用，一般不需要手写。
 *
 * @tparam EditorT 页面类；**调用点必须能看到它的完整定义**（即写在页面类所在的 .cpp 里），
 *                 且必须能由 `new EditorT(QWidget*)` 构造。
 * @param typeId      链路类型标识（须与链路侧注册的一致）。
 * @param displayName 界面显示名（UTF-8 中文）。
 * @retval true  登记成功。
 * @retval false 参数为空或该 typeId 已注册。
 */
template <class EditorT>
inline bool registerLinkEditor(const char* typeId, const char* displayName) {
    return registerLinkEditorFactory(typeId, displayName, [](QWidget* parent) -> ILinkEditor* {
        return new EditorT(parent);
    });
}

} // namespace linkeditor

/// 自注册一个参数页。写在页面类所在的 .cpp 末尾（必须编进 QTCommunicationCtrl 程序集）。
/// @param EditorClass 页面类（QWidget 在前、ILinkEditor 在后）
/// @param typeId      必须与对应链路实现类注册的 typeId 一致
/// @param displayName 界面显示名（UTF-8 中文）
#define QTC_REG_EDITOR_CAT2(a, b) a##b
#define QTC_REG_EDITOR_CAT(a, b) QTC_REG_EDITOR_CAT2(a, b)
#define QTC_REGISTER_LINK_EDITOR(EditorClass, typeId, displayName)                    \
    namespace {                                                                       \
    [[maybe_unused]] const bool QTC_REG_EDITOR_CAT(qtc_reg_editor_, __LINE__) =       \
        ::linkeditor::registerLinkEditor<EditorClass>(typeId, displayName);            \
    }
