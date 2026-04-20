# Core 库 CMakeLists.txt

# 定义 Core 库的源文件
set(CORE_SOURCES
    coremanager.cpp
    calibrationengine.cpp
    imagemanager.cpp
)

set(CORE_HEADERS
    coremanager.h
    calibrationengine.h
    imagemanager.h
)

# 创建静态库
add_library(CalibraCore STATIC ${CORE_SOURCES} ${CORE_HEADERS})

# 链接 Qt 库和 OpenCV
target_link_libraries(CalibraCore
    PUBLIC
        ${QT_LIB_PREFIX}::Core
        ${QT_LIB_PREFIX}::Gui
        ${OpenCV_LIBS}
)

# 设置头文件包含目录
target_include_directories(CalibraCore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${OpenCV_INCLUDE_DIRS}
)
