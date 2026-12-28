#pragma once

#if defined(_WIN32)
  #ifdef FRAME2DGRAPHIC_EXPORTS
    #define FRAME2DGRAPHIC_API __declspec(dllexport)
  #else
    #define FRAME2DGRAPHIC_API __declspec(dllimport)
  #endif
#else
  #define FRAME2DGRAPHIC_API __attribute__((visibility("default")))
#endif
