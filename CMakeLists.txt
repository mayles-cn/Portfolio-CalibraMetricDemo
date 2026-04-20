# 设置cmake最低版本
cmake_minimum_required(VERSION 3.16)

# 设置项目名称
project(CalibraMetricDemo VERSION 1.0.0 LANGUAGES CXX)

# 设置C++标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 兼容 MSVC 下 Qt 对 __cplusplus 的要求
if(MSVC)
    add_compile_options(/Zc:__cplusplus)
endif()

# 设置默认构建类型
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# 查找 Qt（兼容 Qt5 / Qt6）
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets)
set(QT_LIB_PREFIX "Qt${QT_VERSION_MAJOR}")

# 查找 OpenCV
find_package(OpenCV REQUIRED)
if(OpenCV_FOUND)
    message(STATUS "OpenCV version: ${OpenCV_VERSION}")
    message(STATUS "OpenCV libraries: ${OpenCV_LIBS}")
else()
    message(FATAL_ERROR "OpenCV not found!")
endif()

# 检查编译器与第三方库构建工具链是否匹配
set(_qt_dir_var "Qt${QT_VERSION_MAJOR}_DIR")
set(_qt_cmake_dir "${${_qt_dir_var}}")
string(TOLOWER "${_qt_cmake_dir}" _qt_cmake_dir_lower)
string(TOLOWER "${OpenCV_DIR}" _opencv_dir_lower)

if(MSVC)
    if(_qt_cmake_dir_lower MATCHES "mingw")
        message(FATAL_ERROR "Detected MSVC compiler with MinGW Qt (${_qt_cmake_dir}). Use a MinGW kit/generator, or install an MSVC-built Qt package.")
    endif()
    if(_opencv_dir_lower MATCHES "mingw")
        message(FATAL_ERROR "Detected MSVC compiler with MinGW OpenCV (${OpenCV_DIR}). Use a MinGW compiler, or install an MSVC-built OpenCV package.")
    endif()
endif()

# 自动处理 Qt 的 MOC、UIC、RCC
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# 设置输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# 添加子目录
add_subdirectory(src/core)
add_subdirectory(GUI)
add_subdirectory(application)
