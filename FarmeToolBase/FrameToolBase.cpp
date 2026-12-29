#include "pch.h"
#include "FrameToolBase.h"

#include <filesystem>

// 存活实例计数：构造 +1 / 析构 -1。内存泄漏排查诊断用（配合宿主 diag 日志采样）。
std::atomic<int> FrameToolBase::s_liveCount{ 0 };

namespace
{
// 统一按 UTF-8 进出 std::filesystem，避免中文目录在窄字符 API 下乱码。
std::filesystem::path pathFromUtf8(const std::string& s)
{
#if defined(__cpp_char8_t)
	return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
	return std::filesystem::u8path(s);
#endif
}
}

FrameToolBase::FrameToolBase()
{
	++s_liveCount;
}

FrameToolBase::~FrameToolBase()
{
	--s_liveCount;
}

int FrameToolBase::liveToolCount()
{
	return s_liveCount.load();
}

void FrameToolBase::ensureParentDir(const std::string& filePath)
{
	if (filePath.empty())
		return;
	std::error_code ec;
	const std::filesystem::path parent = pathFromUtf8(filePath).parent_path();
	if (!parent.empty())
		std::filesystem::create_directories(parent, ec);
}
