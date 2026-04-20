# Application 可执行文件 CMakeLists.txt

# 定义可执行文件
add_executable(${PROJECT_NAME}
    main.cpp
    ${CMAKE_SOURCE_DIR}/resources/resources.qrc
)

# 设置目标属性
# WIN32_EXECUTABLE 设置为 FALSE 以保留控制台输出（方便调试）
set_target_properties(${PROJECT_NAME} PROPERTIES
    WIN32_EXECUTABLE FALSE
    MACOSX_BUNDLE TRUE
)

# 链接库
target_link_libraries(${PROJECT_NAME}
    PRIVATE
        ${QT_LIB_PREFIX}::Core
        ${QT_LIB_PREFIX}::Gui
        ${QT_LIB_PREFIX}::Widgets
        CalibraCore
        CalibraGUI
)

# 包含目录
target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src/core
        ${CMAKE_SOURCE_DIR}/GUI
)

# Windows 下自动部署运行时依赖（Qt + OpenCV）
if(WIN32)
    set(_qt_deploy_tool "")
    set(_qt_deploy_hints "")

    if(DEFINED WINDEPLOYQT_EXECUTABLE AND EXISTS "${WINDEPLOYQT_EXECUTABLE}")
        set(_qt_deploy_tool "${WINDEPLOYQT_EXECUTABLE}")
    endif()

    if(NOT _qt_deploy_tool AND TARGET ${QT_LIB_PREFIX}::qmake)
        get_target_property(_qt_qmake_exe ${QT_LIB_PREFIX}::qmake IMPORTED_LOCATION)
        if(_qt_qmake_exe)
            get_filename_component(_qt_bin_dir "${_qt_qmake_exe}" DIRECTORY)
            list(APPEND _qt_deploy_hints "${_qt_bin_dir}")
        endif()
    endif()

    set(_qt_dir_var "Qt${QT_VERSION_MAJOR}_DIR")
    if(NOT _qt_deploy_tool AND DEFINED ${_qt_dir_var})
        set(_qt_cmake_dir "${${_qt_dir_var}}")
        get_filename_component(_qt_prefix_dir "${_qt_cmake_dir}" DIRECTORY)
        get_filename_component(_qt_prefix_dir "${_qt_prefix_dir}" DIRECTORY)
        get_filename_component(_qt_prefix_dir "${_qt_prefix_dir}" DIRECTORY)
        list(APPEND _qt_deploy_hints "${_qt_prefix_dir}/bin")
    endif()

    if(NOT _qt_deploy_tool AND _qt_deploy_hints)
        list(REMOVE_DUPLICATES _qt_deploy_hints)
    endif()
    if(NOT _qt_deploy_tool)
        find_program(_qt_deploy_tool NAMES windeployqt windeployqt.exe HINTS ${_qt_deploy_hints})
    endif()

    if(_qt_deploy_tool)
        add_custom_command(TARGET ${PROJECT_NAME}
            POST_BUILD
            COMMAND "${_qt_deploy_tool}"
                    --verbose 0
                    --no-translations
                    --compiler-runtime
                    --dir "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
                    "$<TARGET_FILE:${PROJECT_NAME}>"
            COMMENT "Deploying Qt runtime dependencies"
            VERBATIM
        )
    else()
        message(WARNING "windeployqt not found, Qt runtime DLLs will not be auto-deployed.")
    endif()

    if(DEFINED OpenCV_DIR)
        get_filename_component(_opencv_lib_dir "${OpenCV_DIR}" ABSOLUTE)
        get_filename_component(_opencv_root_dir "${_opencv_lib_dir}" DIRECTORY)
        set(_opencv_bin_dir "${_opencv_root_dir}/bin")
        if(EXISTS "${_opencv_bin_dir}")
            file(GLOB _opencv_runtime_dlls "${_opencv_bin_dir}/*.dll")
            if(_opencv_runtime_dlls)
                add_custom_command(TARGET ${PROJECT_NAME}
                    POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                            ${_opencv_runtime_dlls}
                            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
                    COMMAND_EXPAND_LISTS
                    COMMENT "Copying OpenCV runtime DLLs"
                    VERBATIM
                )
            endif()
        else()
            message(WARNING "OpenCV runtime directory not found: ${_opencv_bin_dir}")
        endif()
    endif()
endif()

# 安装规则
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .
)
