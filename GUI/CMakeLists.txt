# GUI 库 CMakeLists.txt

# 定义 GUI 库的源文件
set(GUI_SOURCES
    mainwidget.cpp
    previewwidget.cpp
    calibrationresultwidget.cpp
)

set(GUI_HEADERS
    mainwidget.h
    previewwidget.h
    calibrationresultwidget.h
)

# 创建 GUI 库
add_library(CalibraGUI STATIC ${GUI_SOURCES} ${GUI_HEADERS})

# 链接 Qt 库和 Core 库
target_link_libraries(CalibraGUI
    PUBLIC
        ${QT_LIB_PREFIX}::Core
        ${QT_LIB_PREFIX}::Gui
        ${QT_LIB_PREFIX}::Widgets
        CalibraCore
)

# 设置头文件包含目录
target_include_directories(CalibraGUI
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/src/core
)

# 添加自定义 widgets 子目录（如果存在文件）
file(GLOB CUSTOM_WIDGETS_SOURCES CustormWidgets/*.cpp)
file(GLOB CUSTOM_WIDGETS_HEADERS CustormWidgets/*.h)

if(CUSTOM_WIDGETS_SOURCES)
    target_sources(CalibraGUI PRIVATE ${CUSTOM_WIDGETS_SOURCES} ${CUSTOM_WIDGETS_HEADERS})
endif()
