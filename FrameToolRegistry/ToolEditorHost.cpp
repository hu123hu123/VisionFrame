#include "ToolEditorHost.h"

// 纯虚接口的析构定义放在库内，保证跨 DLL 释放 vtable 时落在同一模块。
IToolEditorHost::~IToolEditorHost() = default;
