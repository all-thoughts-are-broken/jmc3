cmake_minimum_required(VERSION 3.27)

project(jmc3)

add_compile_definitions(NAPI_VERSION=8)

set(VCPKG_ROOT $ENV{VCPKG_ROOT})
message("VCPKG_ROOT: " ${VCPKG_ROOT})

if (MSVC)
    set(VCPKG_TARGET_TRIPLET x64-windows-static)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /utf-8")
elseif(UNIX AND NOT APPLE)
    # Linux 平台
    set(VCPKG_TARGET_TRIPLET x64-linux)
endif()

set(CMAKE_CXX_STANDARD 20)

set(CMAKE_TOOLCHAIN_FILE "${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "Vcpkg toolchain file")
include("${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")

message("获取 cmake-js 配置")
# 手动获取一下 cmake-js 才能拿到的一些东西
find_program(NPX_EXECUTABLE npx)
if(NOT NPX_EXECUTABLE)
    message(FATAL_ERROR "npx not found!")
endif()
if(WIN32)
    set(NPX_EXECUTABLE "${NPX_EXECUTABLE}.CMD")
endif()
if(NOT DEFINED CMAKE_JS_INC)
    execute_process(
            COMMAND ${NPX_EXECUTABLE} cmake-js print-cmakejs-include --silent -l error
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
            OUTPUT_VARIABLE CMAKE_JS_INC
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE CMAKE_JS_RESULT
    )

    # 检查执行结果，如果失败则终止配置
    if(NOT CMAKE_JS_RESULT EQUAL 0)
        message(FATAL_ERROR "Failed to execute cmake-js command. Please ensure cmake-js is installed (npm install -g cmake-js)")
    endif()

    if(CMAKE_JS_INC STREQUAL "")
        message(FATAL_ERROR "cmake-js returned empty output")
    endif()
    message("获取 CMAKE_JS_INC 配置: ${CMAKE_JS_INC}")
endif()
if(NOT DEFINED CMAKE_JS_SRC)
    execute_process(
            COMMAND ${NPX_EXECUTABLE} cmake-js print-cmakejs-src --silent -l error
            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
            OUTPUT_VARIABLE CMAKE_JS_SRC
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE CMAKE_JS_RESULT
    )

    # 检查执行结果，如果失败则终止配置
    if(NOT CMAKE_JS_RESULT EQUAL 0)
        message(FATAL_ERROR "Failed to execute cmake-js command. Please ensure cmake-js is installed (npm install -g cmake-js)")
    endif()

    if(CMAKE_JS_INC STREQUAL "")
        message(FATAL_ERROR "cmake-js returned empty output")
    endif()
    message("获取 CMAKE_JS_SRC 配置: ${CMAKE_JS_SRC}")
endif()
# 这里本来应该是 if(NOT DEFINED CMAKE_JS_LIB) 的，但是用 cmake-js 编译的时候它给的 CMAKE_JS_LIB 是错的。。。
if(DEFINED CMAKE_JS_LIB AND NOT EXISTS "${CMAKE_JS_LIB}")
    if(WIN32)
        execute_process(
                COMMAND node -p "const cmake = require('cmake-js'); new cmake.Dist().winLibs[0]"
                OUTPUT_VARIABLE CMAKE_JS_LIB
                OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE CMAKE_JS_RESULT
        )

        # 检查执行结果，如果失败则终止配置
        if(NOT CMAKE_JS_RESULT EQUAL 0)
            message(FATAL_ERROR "Failed to execute cmake-js command. Please ensure cmake-js is installed (npm install -g cmake-js)")
        endif()

        if(CMAKE_JS_LIB STREQUAL "")
            message(FATAL_ERROR "cmake-js returned empty output")
        endif()
        message("获取 CMAKE_JS_LIB 配置: ${CMAKE_JS_LIB}")
    endif()
endif()

find_package(cpr CONFIG REQUIRED)
find_package(podofo CONFIG REQUIRED)
find_package(OpenCV REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(botan CONFIG REQUIRED)
find_path(BSHOSHANY_THREAD_POOL_INCLUDE_DIRS "BS_thread_pool.hpp")

file(GLOB SOURCE_FILES "./src/*.cpp")
add_library(${PROJECT_NAME} SHARED ${SOURCE_FILES} ${CMAKE_JS_SRC})
set_target_properties(${PROJECT_NAME} PROPERTIES PREFIX "" SUFFIX ".node")
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_JS_INC})
target_link_libraries(${PROJECT_NAME} PRIVATE ${CMAKE_JS_LIB})

target_include_directories(${PROJECT_NAME} PRIVATE
        ${BSHOSHANY_THREAD_POOL_INCLUDE_DIRS}
)

# 解决 fmt 冲突：使用 C++20 std::format
target_compile_definitions(${PROJECT_NAME} PRIVATE
        SPDLOG_USE_STD_FORMAT
)
target_link_libraries(${PROJECT_NAME} PRIVATE
        cpr::cpr
        podofo::podofo
        spdlog::spdlog_header_only
        Botan::Botan-static
        ${OpenCV_LIBS}
)

# MSVC 编译警告屏蔽
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /wd4251 /wd4275)
endif()
