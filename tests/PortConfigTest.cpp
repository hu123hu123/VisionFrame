// 终端可见性 / PortConfig（shownIds，批次 F 方案 A）单元测试。
// 覆盖：默认显示终端看 hiddenIds、默认隐藏终端看 shownIds、Show/Hide 经 TerminalOps 落地、
//       JSON 写盘必带 shownIds、旧工程（无 shownIds 键 / v1 added）一次性迁移。
#include "Graph/NodeTerminals.h"
#include "Graph/PortConfig.h"
#include "Graph/TaskGraph.h"
#include "TerminalOps.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{
int g_failed = 0;
int g_passed = 0;

void check(bool ok, const char* what, const std::string& detail = std::string())
{
    if (ok)
        ++g_passed;
    else
        ++g_failed;
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", what,
                detail.empty() ? "" : " -> ", detail.c_str());
}

// 假工具：A/B 默认显示，C/D 默认隐藏（模拟 3D PatMax 的 Result{i}.* 这类按参数追加的终端）
class FakeTool : public FrameToolBase
{
public:
    std::string ToolName() override { return "FakeTool"; }
    ToolResult execute() override { return ToolOk; }
    void LoadParam(std::string) override {}
    void SaveParam(std::string) override {}

    void GetTerminals(std::vector<FTerminal>& ports) const override
    {
        const struct { const char* name; bool isInput; bool visibleByDefault; } defs[] = {
            { "A", true, true }, { "B", false, true }, { "C", false, false }, { "D", false, false },
        };
        for (const auto& d : defs)
        {
            FTerminal t;
            t.id = t.name = d.name;
            t.type = PinType::Double;
            t.isInput = d.isInput;
            t.optional = true;
            t.visibleByDefault = d.visibleByDefault;
            ports.push_back(t);
        }
    }
};

GraphNodeData makeNode()
{
    GraphNodeData n;
    n.id = "n1";
    n.toolTypeId = "FakeTool";
    n.title = "Fake";
    n.tool.reset(new FakeTool());
    return n;
}

bool shown(const GraphNodeData& n, const char* name)
{
    for (const FTerminal& t : allNodeTerminals(n))
        if (t.name == name)
            return isTerminalShown(t, n.portConfig);
    return false;
}

bool hasId(const QStringList& list, const char* id) { return list.contains(QString::fromLatin1(id)); }

void showHide(GraphNodeData& n, TerminalOpKind kind, const char* id, bool expectOk)
{
    TaskGraph g;
    GraphNodeData copy = makeNode();
    copy.portConfig = n.portConfig;
    g.nodes.append(copy);
    TerminalOp op;
    op.kind = kind;
    op.id = id;
    std::string why;
    NodeTerminalStore s(g, "n1");
    const bool ok = s.apply(op, &why);
    if (ok)
        n.portConfig = g.nodes[0].portConfig;
    if (ok != expectOk)
        std::printf("    操作结果不符（%s）：%s\n", ok ? "成功" : "失败", why.c_str());
}

} // namespace

int main()
{
    std::printf("== PortConfig 终端可见性测试（shownIds）==\n");

    // ---- 1) 默认可见性：默认显示看 hiddenIds，默认隐藏看 shownIds ----
    std::printf("[1] 空配置下的默认可见性\n");
    {
        GraphNodeData n = makeNode();
        check(shown(n, "A") && shown(n, "B"), "默认显示终端可见");
        check(!shown(n, "C") && !shown(n, "D"), "默认隐藏终端不可见");
        check(buildNodeTerminals(n).size() == 2, "节点上只有 2 个生效终端");
    }

    // ---- 2) Show/Hide（经 TerminalOps → NodeTerminalStore）----
    std::printf("[2] Show/Hide 落地到 shownIds / hiddenIds\n");
    {
        GraphNodeData n = makeNode();

        showHide(n, TerminalOpKind::Show, "C", true);
        check(shown(n, "C"), "默认隐藏终端 Show 后可见");
        check(hasId(n.portConfig.shownIds, "C"), "Show 写进 shownIds");
        check(!hasId(n.portConfig.hiddenIds, "C"), "Show 不写 hiddenIds");

        showHide(n, TerminalOpKind::Hide, "C", true);
        check(!shown(n, "C"), "再 Hide 后不可见");
        check(!hasId(n.portConfig.shownIds, "C"), "Hide 从 shownIds 移除");

        showHide(n, TerminalOpKind::Hide, "A", true);
        check(!shown(n, "A"), "默认显示终端 Hide 后不可见");
        check(hasId(n.portConfig.hiddenIds, "A"), "Hide 写进 hiddenIds");
        check(!hasId(n.portConfig.shownIds, "A"), "默认显示终端不进 shownIds");

        showHide(n, TerminalOpKind::Show, "A", true);
        check(shown(n, "A") && !hasId(n.portConfig.hiddenIds, "A"), "Show 从 hiddenIds 移除");
    }

    // ---- 3) JSON 写盘必带 shownIds，往返一致 ----
    std::printf("[3] JSON 往返\n");
    {
        GraphNodeData n = makeNode();
        const QJsonObject j1 = portConfigToJson(n.portConfig);
        check(j1.value("v").toInt() == 2, "写 v=2");
        check(j1.contains("shownIds"), "空配置也写出 shownIds 键");
        check(j1.value("shownIds").toArray().isEmpty(), "shownIds 为空数组");
        check(!j1.contains("hiddenIds"), "空 hiddenIds 不写");

        showHide(n, TerminalOpKind::Show, "D", true);
        showHide(n, TerminalOpKind::Hide, "B", true);
        const QJsonObject j2 = portConfigToJson(n.portConfig);

        PortConfig back;
        portConfigFromJson(j2, back);
        check(back.shownIds == n.portConfig.shownIds, "shownIds 往返一致");
        check(back.hiddenIds == n.portConfig.hiddenIds, "hiddenIds 往返一致");
        check(portConfigToJson(back) == j2, "二次写盘与原 JSON 完全一致");
    }

    // ---- 4) 旧工程迁移：v2 无 shownIds 键 ----
    std::printf("[4] 旧 v2 文件（无 shownIds 键）一次性迁移\n");
    {
        GraphNodeData n = makeNode();
        QJsonObject legacy;
        legacy["v"] = 2;
        legacy["hiddenIds"] = QJsonArray{ "A", "C" };   // C 是默认隐藏终端被 Hide 过的历史写法
        portConfigFromJson(legacy, n.portConfig);
        normalizePortConfig(n);

        check(hasId(n.portConfig.shownIds, "D"), "默认隐藏且未被 Hide 的补进 shownIds");
        check(!hasId(n.portConfig.shownIds, "C"), "旧格式里被 Hide 过的不迁移（仍隐藏）");
        check(!shown(n, "C"), "旧 Hide 过的默认隐藏终端仍不可见");
        check(shown(n, "D"), "旧默认隐藏终端迁移后可见");
        check(!shown(n, "A") && shown(n, "B"), "默认显示终端的 hiddenIds 语义不变");
        check(hasId(n.portConfig.hiddenIds, "C"), "遗留 hiddenIds 项保留（无害）");
        check(portConfigToJson(n.portConfig).contains("shownIds"), "迁移后写盘带 shownIds 键");

        const QStringList shownAfter = n.portConfig.shownIds;
        const QStringList hiddenAfter = n.portConfig.hiddenIds;
        normalizePortConfig(n);
        check(n.portConfig.shownIds == shownAfter && n.portConfig.hiddenIds == hiddenAfter,
              "迁移后再 normalize 幂等");
    }

    // ---- 5) 新格式（带 shownIds 空数组）不会被再迁移 ----
    std::printf("[5] 新格式不再触发迁移\n");
    {
        GraphNodeData n = makeNode();
        QJsonObject cur;
        cur["v"] = 2;
        cur["shownIds"] = QJsonArray();
        portConfigFromJson(cur, n.portConfig);
        normalizePortConfig(n);
        check(!shown(n, "C") && !shown(n, "D"), "带 shownIds 键的配置不补默认隐藏终端");
        check(n.portConfig.shownIds.isEmpty(), "shownIds 保持为空");

        // 遗留 hiddenIds 里的默认隐藏终端 id 无害：只要 shownIds 命中就显示
        QJsonObject both;
        both["v"] = 2;
        both["hiddenIds"] = QJsonArray{ "C" };
        both["shownIds"] = QJsonArray{ "C" };
        GraphNodeData n2 = makeNode();
        portConfigFromJson(both, n2.portConfig);
        normalizePortConfig(n2);
        check(shown(n2, "C"), "shownIds 命中即显示（hiddenIds 遗留项不影响）");
    }

    // ---- 6) v1 迁移：removed / added ----
    std::printf("[6] v1 文件迁移（removed/added）\n");
    {
        GraphNodeData n = makeNode();
        QJsonObject v1;
        v1["v"] = 1;
        v1["removed"] = QJsonArray{ "B" };
        v1["added"] = QJsonArray{ "C" };
        portConfigFromJson(v1, n.portConfig);
        normalizePortConfig(n);
        check(!shown(n, "B") && hasId(n.portConfig.hiddenIds, "B"), "v1 removed → hiddenIds");
        check(shown(n, "C") && hasId(n.portConfig.shownIds, "C"), "v1 added（默认隐藏终端）→ shownIds");
        check(!shown(n, "D"), "未 added 的默认隐藏终端仍隐藏");

        const QStringList shownAfter = n.portConfig.shownIds;
        const QStringList hiddenAfter = n.portConfig.hiddenIds;
        normalizePortConfig(n);
        check(n.portConfig.shownIds == shownAfter && n.portConfig.hiddenIds == hiddenAfter,
              "v1 迁移后再 normalize 幂等");
    }

    std::printf("== 结果：%d 项通过，%d 项失败 ==\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
