#pragma once
#include "FrameToolBase.h"

#include <cstddef>
#include <string>

// 格式化（对齐 VisionMaster「逻辑工具-格式化」）：把三个数值按模板拼成字符串。
// 模板里用 {0} {1} {2} 占位，例如 "score={0} angle={1}"。
// 输出：Text(String)、OutputImage（把文本画在输入图上，便于在面板里核对）。
class FormatTool : public FrameToolBase
{
public:
    FormatTool();
    ~FormatTool() override;

    std::string ToolName() override;
    ToolResult execute() override;
    ToolResult execute(const std::map<std::string, NodeData>& in, std::map<std::string, NodeData>& out) override;
    void LoadParam(std::string strFilePath) override;
    void SaveParam(std::string strFilePath) override;
    void GetTerminals(std::vector<FTerminal>& ports) const override;

    std::string SaveParamsToJson() const override;
    void LoadParamsFromJson(const std::string& json) override;

    std::string formatText() const { return m_format; }
    void setFormatText(const std::string& v) { m_format = v; }

    int  decimals() const { return m_decimals; }
    void setDecimals(int v) { m_decimals = v; }

    // 输入终端数量由格式模板里的占位符自动推导：{0}..{n} → n+1 个输入终端。
    // 不需要用户手工配数量，避免和模板对不上（模板写 {4} 却只有 3 个输入这种情况）。
    static constexpr int kMaxInputs = 8;

    // 必须内联：界面程序集只 include 工具头、不链接工具 DLL（见 plugin-contract 7.1）
    int requiredInputCount() const
    {
        int maxIndex = -1;
        for (std::size_t i = 0; i + 1 < m_format.size(); ++i)
        {
            if (m_format[i] != '{')
                continue;

            std::size_t j = i + 1;
            int value = 0;
            bool hasDigit = false;
            while (j < m_format.size() && m_format[j] >= '0' && m_format[j] <= '9')
            {
                value = value * 10 + (m_format[j] - '0');
                hasDigit = true;
                ++j;
            }
            if (hasDigit && j < m_format.size() && m_format[j] == '}' && value > maxIndex)
                maxIndex = value;
        }

        const int need = maxIndex + 1;
        return need < 1 ? 1 : (need > kMaxInputs ? kMaxInputs : need);
    }

    std::string lastText() const { return m_lastText; }

private:
    std::string m_format{ "score={0}  angle={1}" };
    int         m_decimals{ 3 };
    std::string m_lastText;
};
