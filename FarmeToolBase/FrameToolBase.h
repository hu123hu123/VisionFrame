#pragma once
#include <string>
#include <vector>
#include <map>
#include <any>
#include <atomic>

#if defined(_WIN32)
  #ifdef FARMETOOLBASE_EXPORTS
  #define FARMETOOLBASE_API __declspec(dllexport)
  #else
  #define FARMETOOLBASE_API __declspec(dllimport)
  #endif
#else
  // Linux/macOS：默认隐藏符号时显式导出公共接口
  #define FARMETOOLBASE_API __attribute__((visibility("default")))
#endif

// 工具执行结果。
enum ToolResult
{
	ToolOk = 0,           // 正常完成
	ToolInterrupted = 1, // 被 stop 唤醒（队列停止等），任务应退出
	ToolError = 2         // 执行异常
};

// 终端数据类型。Image 终端内部承载 cv::Mat（由图像工具与显示层解释）。
// 新类型只能追加在末尾：工程文件按整数值保存终端类型，已有取值不可改。
// PointCloud 终端内承载 FPointCloudPtr（见 PointCloud.h），算法单位为米。
// Plane 终端内承载 FPlane3DPtr（见 Plane3D.h），对应 VisionPro 的 Cog3DPlane。
// RangeImage 终端内承载 FRangeImagePtr（见 RangeImage.h），对应 VisionPro 的 CogImage16Range。
enum class PinType { Image, Bool, Int, Double, String, Any, PointCloud, Plane, RangeImage };

// 终端描述：工具通过 GetTerminals() 声明它对外暴露哪些终端。
// 终端就是蓝图节点上的具名出入口，输入终端接收上游数据，输出终端产出结果。
//
// 字段约定（v9, 终端模型 v2）：
//   - id   稳定键：工具声明的终端 id == name（name 不可改）；ToolBlock 用户自定义终端为 GUID。
//          连线、PortConfig、记录 path 仍按 name 引用，因此「改显示名只改 label」不会断链。
//   - name 标识名（连线/执行的 key），创建后不可改。
//   - label 显示名（可改），为空时界面回落到 name。
//   - owner "tool"=工具声明 / 容器自动推导（只读）；"block"=用户在 ToolBlock 上自定义的终端（可增删改类型）。
struct FTerminal
{
	std::string id;               // 稳定键（见上）
	std::string name;             // 终端名（连线与执行都用它做 key）
	std::string label;            // 显示名（空 = 用 name）
	std::string description;      // 终端说明（终端页「描述」列）
	PinType     type = PinType::Any;
	bool        isInput = true;   // true=输入终端, false=输出终端
	bool        optional = false; // 输入终端是否可缺省
	// 默认是否显示在蓝图节点上（对应 VisionPro 的 Terminal Visibility = Always / Never）。
	// 工具可以把自己认为不常看的终端（调试图、中间量）设为 false，用户再按需从终端树加回来。
	bool        visibleByDefault = true;
	std::string owner = "tool";   // "tool" | "block"（见上）
};

// 终端的稳定键：id 为空的历史工具按 name 兜底（普通工具终端 id == name）。
inline std::string terminalKeyOf(const FTerminal& t)
{
	return t.id.empty() ? t.name : t.id;
}

// 终端数据：声明为 Image 的终端其 std::any 内为 cv::Mat。
using NodeData = std::any;

// 图形类前向声明（定义在零 Qt 的 Frame2DGraphic / Frame3DGraphic 程序集）。
// 工具通过下面 getXxxGraphicBase / setXxxGraphicBase 把图形交给界面渲染与编辑，
// 工具程序集只链接这两个数据 DLL，不牵连 Qt。
class Frame2DGraphicBase;
class Frame3DGraphicBase;

// ROI 矩形（图像像素坐标）。基础库不依赖 Qt，用 POD 结构承载。
// 旧契约，保留兼容：新工具改用图形契约（get2DGraphicBase / get2DGraphicBase 等）。
struct FRect
{
	double x = 0, y = 0, w = 0, h = 0;
	bool valid() const { return w > 0 && h > 0; }
};

class FARMETOOLBASE_API FrameToolBase
{
public:
	FrameToolBase();
	virtual ~FrameToolBase();

	// 诊断：当前存活工具实例数（构造 +1 / 析构 -1），用于内存泄漏排查。
	static int liveToolCount();

	// ---- 路径约定 ----
	// 工具本体只接收完整（绝对）路径，自身不做相对路径解析：
	// 工程里的相对路径由 UI/宿主层按「软件所在目录」拼接成绝对路径后再写入工具参数
	// （见 FrameToolRegistry/AppPath.h 的 vfpath::toAbsolute / toRelative）。
	// 写文件工具用 ensureParentDir 自动创建缺失的父目录（纯文件操作，与相对路径无关）。
	static void ensureParentDir(const std::string& filePath);

	virtual std::string ToolName() = 0;
	virtual ToolResult execute() = 0;
	virtual void LoadParam(std::string strFilePath) = 0;
	virtual void SaveParam(std::string strFilePath) = 0;

	// 由 TaskItem 在 addTool 时回调，把"所属任务的队列名"注入工具。
	// FrameDeQueueTool 据此默认从所属任务队列出队（线程启用条件）；
	// 其它工具默认空实现。
	virtual void setOwnerQueueName(const std::string& name) { (void)name; }

	// 声明节点终端（蓝图式终端）。默认返回空（既有队列工具无终端）。
	virtual void GetTerminals(std::vector<FTerminal>& ports) const { (void)ports; }

	// 参数序列化：返回 JSON 文本（空串表示无参数），供项目保存/加载。
	// 基础库不依赖 Qt，故用 std::string 承载；具体工具库用 QJsonDocument 实现。
	virtual std::string SaveParamsToJson() const { return std::string(); }
	virtual void LoadParamsFromJson(const std::string& json) { (void)json; }

	// 数据流执行：按终端名接收输入、写出输出。默认回退到无参 execute()，
	// 以兼容不声明终端的历史工具。
	virtual ToolResult execute(const std::map<std::string, NodeData>& in,
		std::map<std::string, NodeData>& out)
	{
		(void)in; (void)out;
		return execute();
	}

	// 可选：最近一次 execute() 失败的原因（utf-8，默认空串）。
	// 宿主在任务失败日志与参数面板里展示，便于定位问题；新工具可按需覆写。
	virtual std::string LastError() const { return std::string(); }

	// 记录契约（v9）：该输出终端是否「直接引用」某个输入（透传/统计类工具返回 true）。
	// 返回 true 时，若输出的底层对象与某个输入是同一个（同一 cv::Mat 缓冲 /
	// 同一 FPointCloudPtr / 同一 FPlane3DPtr），RecordStore 直接复用该输入的记录
	// （输出记录与输入记录是同一个 FRecordPtr），避免为透传多存一份。
	// 默认 false = 输出总是新建记录；不覆写不破坏任何现有工具。
	virtual bool outputByReference(const std::string& pin) const { (void)pin; return false; }

	// 外部 ROI 编辑契约：支持 ROI 编辑的工具返回 true 并经 out 带出当前值；
	// 宿主（图像显示视图）拖拽 ROI 后经 setRoiRect 写回。默认不支持。
	virtual bool getRoiRect(FRect* out) const { (void)out; return false; }
	virtual void setRoiRect(const FRect& r) { (void)r; }

	// ---- 图形契约（v7）：工具内图形（ROI / 卡尺 / 标签 / 3D 框等），归工具所有 ----
	// get 返回非拥有指针（工具持有对象，界面直接改写其属性）；index 越界返回 nullptr。
	// get2DGraphicCount()==0 表示工具不支持图形编辑。
	virtual int get2DGraphicCount() const { return 0; }
	virtual Frame2DGraphicBase* get2DGraphicBase(int index) const { (void)index; return nullptr; }
	// 接管所有权：index>=0 替换该位置（旧对象由工具释放），index<0 追加，g==nullptr 删除。
	virtual void set2DGraphicBase(int index, Frame2DGraphicBase* g) { (void)index; (void)g; }
	// 只读结果图形（边点 / 拟合线 / 标签等），执行后由工具生成，界面叠加显示、不参与编辑。
	virtual int get2DResultGraphicCount() const { return 0; }
	virtual Frame2DGraphicBase* get2DResultGraphicBase(int index) const { (void)index; return nullptr; }

	virtual int get3DGraphicCount() const { return 0; }
	virtual Frame3DGraphicBase* get3DGraphicBase(int index) const { (void)index; return nullptr; }
	virtual void set3DGraphicBase(int index, Frame3DGraphicBase* g) { (void)index; (void)g; }
	virtual int get3DResultGraphicCount() const { return 0; }
	virtual Frame3DGraphicBase* get3DResultGraphicBase(int index) const { (void)index; return nullptr; }

private:
	static std::atomic<int> s_liveCount; // 存活实例计数（定义于 FrameToolBase.cpp）
};
