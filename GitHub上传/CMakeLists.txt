cmake_minimum_required(VERSION 3.16)
project(SmartLoginSystem VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Multimedia Sql)
qt_standard_project_setup()

qt_add_executable(SmartLoginSystem WIN32
    src/main.cpp
    src/mainwindow.cpp src/mainwindow.h
    src/loginwidget.cpp src/loginwidget.h
    src/registerdialog.cpp src/registerdialog.h
    src/facewidget.cpp src/facewidget.h
    src/faceworker.cpp src/faceworker.h
    src/logdashboard.cpp src/logdashboard.h
    src/slidercaptchadialog.cpp src/slidercaptchadialog.h
    src/slidercaptchawidget.cpp src/slidercaptchawidget.h
    src/userdb.cpp src/userdb.h
    src/facerecognizer.cpp src/facerecognizer.h
)

target_include_directories(SmartLoginSystem PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime
)

target_link_libraries(SmartLoginSystem PRIVATE
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::Sql
)

# 把模型目录复制到构建输出目录（人脸识别运行时需要）
add_custom_command(TARGET SmartLoginSystem POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/models
            $<TARGET_FILE_DIR:SmartLoginSystem>/models
    COMMENT "复制人脸模型到运行目录"
)

# 把 onnxruntime.dll 复制到构建输出目录（由 scripts/setup_dependencies.ps1 下载）
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/libs/onnxruntime/onnxruntime.dll)
    add_custom_command(TARGET SmartLoginSystem POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${CMAKE_CURRENT_SOURCE_DIR}/libs/onnxruntime/onnxruntime.dll
                $<TARGET_FILE_DIR:SmartLoginSystem>/onnxruntime.dll
        COMMENT "复制 onnxruntime.dll 到运行目录"
    )
endif()
