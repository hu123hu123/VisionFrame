#pragma once

#if defined(_WIN32)
  #ifdef FRAME3DGRAPHIC_EXPORTS
    #define FRAME3DGRAPHIC_API __declspec(dllexport)
  #else
    #define FRAME3DGRAPHIC_API __declspec(dllimport)
  #endif
#else
  #define FRAME3DGRAPHIC_API __attribute__((visibility("default")))
#endif
