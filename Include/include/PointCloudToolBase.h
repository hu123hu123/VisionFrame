#pragma once

#include <string>

#include "FrameToolBase.h"

// 3D 点云工具公共基类：只加一条 lastError 通道（PCL/IO 的失败原因比 2D 工具多），
// 工具结果仍走 FrameToolBase 的标准 execute/GetTerminals 契约。
class PointCloudToolBase : public FrameToolBase
{
public:
    const std::string& lastError() const { return m_lastError; }
    std::string LastError() const override { return m_lastError; }

protected:
    std::string m_lastError;
};
