#pragma once

// FrameComm 导出宏。与其它业务库（FrameToolRegistry / FrameLog）同构：
// 宿主、工具程序集、界面程序集都链接同一份 FrameComm.dll，因此共享同一个通道表。
#if defined(_WIN32)
#  ifdef FRAMECOMM_EXPORTS
#    define FRAMECOMM_API __declspec(dllexport)
#  else
#    define FRAMECOMM_API __declspec(dllimport)
#  endif
#else
#  define FRAMECOMM_API __attribute__((visibility("default")))
#endif
