#pragma once
#include "FrameToolBase.h"

#include <memory>
#include <string>
#include <vector>

// 脚本宿主子进程（平台原生实现，定义在 ScriptTool.cpp；不依赖 Qt）
struct ScriptHostProcess;

// C# 脚本工具：脚本在独立 .NET 进程里执行，通过 stdin/stdout 行式 JSON 通信。
//
// 为什么用独立进程（而不是把 CLR 嵌进宿主）：
//   - 脚本写错/死循环只会挂宿主进程，主程序能杀掉重启并报错，不会整机崩
//   - C++ 侧不需要任何 .NET 依赖
// 代价是每次调用有约 1~5ms 的 IPC 开销，对视觉流程可接受。
//
// 终端约定：
//   - 输入终端由参数 `inputs` 决定（逗号分隔，全部 Double）
//   - 输出终端由参数 `outputs` 决定（逗号分隔，全部 Double）
//   - 脚本里通过全局变量 Inputs 读到输入；最后表达式的返回值即输出
//     （支持 double / Dictionary<string,double> / 匿名对象）
class ScriptTool : public FrameToolBase
{
public:
    ScriptTool();
    ~ScriptTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& terminals) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    // 脚本内容直接存在工具里，随工程一起保存（不再依赖外部 .csx 文件）。
    // sourcePath 只记录最近一次导入/另存为的位置，用于显示和"另存为"的默认文件名。
    std::string scriptCode() const { return m_code; }
    void setScriptCode(const std::string& v) { m_code = v; }
    std::string sourcePath() const { return m_sourcePath; }
    void setSourcePath(const std::string& v) { m_sourcePath = v; }
    std::string inputsSpec() const { return m_inputs; }
    void setInputsSpec(const std::string& v) { m_inputs = v; }
    std::string outputsSpec() const { return m_outputs; }
    void setOutputsSpec(const std::string& v) { m_outputs = v; }
    int timeoutMs() const { return m_timeoutMs; }
    void setTimeoutMs(int v) { m_timeoutMs = v; }

    // 上一次执行的诊断信息（脚本报错、宿主崩溃等），供面板显示
    std::string lastError() const { return m_lastError; }

private:
    std::vector<std::string> splitSpec(const std::string& spec) const;
    bool ensureHost();
    void stopHost();

    std::string m_code;        // 脚本内容（随工程保存）
    std::string m_sourcePath;  // 导入/另存为的来源文件，仅作参考
    std::string m_inputs{ "value" };
    std::string m_outputs{ "result" };
    int         m_timeoutMs{ 5000 };
    std::string m_lastError;

    std::unique_ptr<ScriptHostProcess> m_host;
};
