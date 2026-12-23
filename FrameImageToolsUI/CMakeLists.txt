# FrameImageToolsUI 界面程序集（工具参数界面，Qt Widgets + OpenCV）
# 输出：App/Bin/plugins/FrameImageToolsUI.dll
# 契约：导出 vfPluginApiVersion / vfRegisterEditors，按 typeId 注册参数编辑器。
# 与工具程序集 FrameImageTools 分离：工具可在无界面场景（--headless/边缘部署）单独发布，
# 本程序集不链接工具 DLL（只 include 其头文件），依赖关系为 头文件级 而非 链接级。

add_library(FrameImageToolsUI SHARED
    EditorExport.cpp
    ToolPanel.ui
    ImageGrayscaleToolWidget.ui
    AffineTransformToolWidget.ui
    AngleMeasureToolWidget.ui
    BlobToolWidget.ui
    BranchToolWidget.ui
    CircleFindToolWidget.ui
    ColorConvertToolWidget.ui
    ConditionToolWidget.ui
    DelayToolWidget.ui
    DistanceMeasureToolWidget.ui
    EdgeDetectToolWidget.ui
    EdgeFindToolWidget.ui
    FeatureMatchToolWidget.ui
    FormatToolWidget.ui
    HistogramToolWidget.ui
    ImageArithmeticToolWidget.ui
    ImageBlurToolWidget.ui
    ImageEnhanceToolWidget.ui
    ImageSaveToolWidget.ui
    ImageShotToolWidget.ui
    ImageSourceToolWidget.ui
    ImageThresholdToolWidget.ui
    LineFindToolWidget.ui
    MirrorToolWidget.ui
    MorphologyToolWidget.ui
    PixelStatToolWidget.ui
    ResizeToolWidget.ui
    ScriptToolWidget.ui
    TemplateMatchToolWidget.ui
    ToolPanel.cpp  ToolPanel.h
    TerminalPicker.ui
    TerminalPicker.cpp  TerminalPicker.h
    ImageSourceToolWidget.cpp  ImageSourceToolWidget.h
    ImageBlurToolWidget.cpp  ImageBlurToolWidget.h
    ImageGrayscaleToolWidget.cpp  ImageGrayscaleToolWidget.h
    MorphologyToolWidget.cpp  MorphologyToolWidget.h
    ImageThresholdToolWidget.cpp  ImageThresholdToolWidget.h
    ImageEnhanceToolWidget.cpp  ImageEnhanceToolWidget.h
    EdgeDetectToolWidget.cpp  EdgeDetectToolWidget.h
    ImageArithmeticToolWidget.cpp  ImageArithmeticToolWidget.h
    ColorConvertToolWidget.cpp  ColorConvertToolWidget.h
    HistogramToolWidget.cpp  HistogramToolWidget.h
    MirrorToolWidget.cpp  MirrorToolWidget.h
    ResizeToolWidget.cpp  ResizeToolWidget.h
    TemplateMatchToolWidget.cpp  TemplateMatchToolWidget.h
    BlobToolWidget.cpp  BlobToolWidget.h
    EdgeFindToolWidget.cpp  EdgeFindToolWidget.h
    LineFindToolWidget.cpp  LineFindToolWidget.h
    CircleFindToolWidget.cpp  CircleFindToolWidget.h
    FeatureMatchToolWidget.cpp  FeatureMatchToolWidget.h
    PixelStatToolWidget.cpp  PixelStatToolWidget.h
    DistanceMeasureToolWidget.cpp  DistanceMeasureToolWidget.h
    AngleMeasureToolWidget.cpp  AngleMeasureToolWidget.h
    ConditionToolWidget.cpp  ConditionToolWidget.h
    BranchToolWidget.cpp  BranchToolWidget.h
    DelayToolWidget.cpp  DelayToolWidget.h
    FormatToolWidget.cpp  FormatToolWidget.h
    ScriptToolWidget.cpp  ScriptToolWidget.h
    ScriptEditorDialog.ui
    ScriptEditorDialog.cpp  ScriptEditorDialog.h
    AffineTransformToolWidget.cpp  AffineTransformToolWidget.h
    ImageSaveToolWidget.cpp  ImageSaveToolWidget.h
    ImageShotToolWidget.cpp  ImageShotToolWidget.h
    # 算法实现在界面侧再编一份：训练预览要在对话框里实时算特征点，
    # 而界面程序集刻意不链接工具 DLL（见 doc/plugin-contract.md 7.1）。
    # 与工具侧同一份源码，保证预览结果与实际匹配完全一致。
    ${CMAKE_SOURCE_DIR}/FrameImageTools/ShapeMatcher.cpp
)

target_include_directories(FrameImageToolsUI PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/FrameImageTools      # 具体工具头（仅头文件，不链接工具 DLL）
    ${CMAKE_SOURCE_DIR}/FarmeToolBase
    ${CMAKE_SOURCE_DIR}/FrameImageView       # RoiImageViewWidget.h（模板训练预览）
    ${VF_INCLUDE_DIR}
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(FrameImageToolsUI PUBLIC
    FarmeToolBase
    FrameToolRegistry
    FrameImageView
    FrameLog
    Qt5::Core Qt5::Gui Qt5::Widgets
    ${OpenCV_LIBS}
)

set_target_properties(FrameImageToolsUI PROPERTIES OUTPUT_NAME "FrameImageToolsUI")

# 插件输出到 App/Bin/plugins（与工具程序集同目录）
set_target_properties(FrameImageToolsUI PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
    LIBRARY_OUTPUT_DIRECTORY "${VF_BIN_DIR}/plugins"
)
foreach(_cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrameImageToolsUI PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
        LIBRARY_OUTPUT_DIRECTORY_${_cfg} "${VF_BIN_DIR}/plugins"
    )
endforeach()
