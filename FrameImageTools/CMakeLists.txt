# FrameImageTools 工具程序集（OpenCV 图像工具：算法 + 参数，无任何 Qt Widgets 依赖）
# 输出：App/Bin/plugins/FrameImageTools.dll
# 契约：PluginExport.cpp 由 VF_PLUGIN_EXPORT_MAIN() 生成导出符号，
#       各工具在自己的 .cpp 末尾用 VF_REGISTER_TOOL 自注册（新增工具无需改 PluginExport.cpp）。
# 参数界面在独立程序集 FrameImageToolsUI 中，故本 DLL 可在无界面场景单独部署。

add_library(FrameImageTools SHARED
    PluginExport.cpp
    ImageSourceTool.cpp  ImageSourceTool.h
    ImageBlurTool.cpp  ImageBlurTool.h
    ImageGrayscaleTool.cpp  ImageGrayscaleTool.h
    MorphologyTool.cpp  MorphologyTool.h
    ImageThresholdTool.cpp  ImageThresholdTool.h
    ImageEnhanceTool.cpp  ImageEnhanceTool.h
    EdgeDetectTool.cpp  EdgeDetectTool.h
    ImageArithmeticTool.cpp  ImageArithmeticTool.h
    ColorConvertTool.cpp  ColorConvertTool.h
    HistogramTool.cpp  HistogramTool.h
    MirrorTool.cpp  MirrorTool.h
    ResizeTool.cpp  ResizeTool.h
    ShapeMatcher.cpp  ShapeMatcher.h
    TemplateMatchTool.cpp  TemplateMatchTool.h
    BlobTool.cpp  BlobTool.h
    CaliperCore.cpp   CaliperCore.h
    EdgeFindTool.cpp  EdgeFindTool.h
    LineFindTool.cpp  LineFindTool.h
    CircleFindTool.cpp  CircleFindTool.h
    FeatureMatchTool.cpp  FeatureMatchTool.h
    PixelStatTool.cpp  PixelStatTool.h
    DistanceMeasureTool.cpp  DistanceMeasureTool.h
    AngleMeasureTool.cpp  AngleMeasureTool.h
    ConditionTool.cpp  ConditionTool.h
    BranchTool.cpp  BranchTool.h
    DelayTool.cpp  DelayTool.h
    FormatTool.cpp  FormatTool.h
    ScriptTool.cpp  ScriptTool.h
    AffineTransformTool.cpp  AffineTransformTool.h
    ImageSaveTool.cpp  ImageSaveTool.h
    ImageShotTool.cpp  ImageShotTool.h
)

target_include_directories(FrameImageTools PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${VF_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${OpenCV_INCLUDE_DIRS}
)

# 零 Qt 依赖：参数序列化用 FrameToolBase 自带的 FJson，算法只用 OpenCV
target_link_libraries(FrameImageTools PUBLIC
    FarmeToolBase
    Frame2DGraphic
    FrameToolRegistry
    FrameLog
    ${OpenCV_LIBS}
)

set_target_properties(FrameImageTools PROPERTIES OUTPUT_NAME "FrameImageTools")

# 插件输出到 App/Bin/plugins（覆盖全局 App/Bin 默认值，含多配置生成器 per-config 属性）
# Windows 下 .dll 属 RUNTIME 产物；Linux 下 .so 属 LIBRARY 产物，两者都指向 plugins
set_target_properties(FrameImageTools PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrameImageTools PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()

# 构建后把公共头复制到 Include/include（对外 SDK：第三方工具插件开发者引用）
# 只同步 Qt 无关的工具头；控件头属于界面程序集，不对外
set(FIT_PUBLIC_HEADERS
    ImageSourceTool.h
    ImageBlurTool.h
    ImageGrayscaleTool.h
    MorphologyTool.h
    ImageThresholdTool.h
    ImageEnhanceTool.h
    EdgeDetectTool.h
    ImageArithmeticTool.h
    ColorConvertTool.h
    HistogramTool.h
    MirrorTool.h
    ResizeTool.h
    ShapeMatcher.h
    TemplateMatchTool.h
    BlobTool.h
    EdgeFindTool.h
    LineFindTool.h
    CircleFindTool.h
    CaliperCore.h
    FeatureMatchTool.h
    PixelStatTool.h
    DistanceMeasureTool.h
    AngleMeasureTool.h
    ConditionTool.h
    BranchTool.h
    DelayTool.h
    FormatTool.h
    ScriptTool.h
    AffineTransformTool.h
    ImageSaveTool.h
    ImageShotTool.h
)
foreach(hdr ${FIT_PUBLIC_HEADERS})
    add_custom_command(TARGET FrameImageTools POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${hdr}"
            "${VF_INCLUDE_DIR}/${hdr}"
        COMMENT "Copy ${hdr} -> Include/include"
    )
endforeach()
