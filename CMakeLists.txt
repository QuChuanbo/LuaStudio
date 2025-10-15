cmake_minimum_required(VERSION 3.5)

project(AtomStudio VERSION 0.1 LANGUAGES CXX)

#set(TS_FILES AtomStudio_zh_CN.ts)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# MinGW/GCC 编译器
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(STATUS "Configuring for GNU/MinGW compiler")

    # 设置源文件编码为UTF-8
    add_compile_options(-finput-charset=UTF-8)

    # 设置执行字符集为UTF-8
    add_compile_options(-fexec-charset=UTF-8)

    # 在Windows上启用控制台UTF-8输出
    if(WIN32)
        # 链接时添加 -municode 标志（如果需要）
#         add_link_options(-municode)
    endif()
endif()

find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets LinguistTools Network REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Widgets LinguistTools Network REQUIRED)

set(LUA_DIR ${CMAKE_SOURCE_DIR}/lua_adapter_lib/lua535)
set(LUA_INCLUDE_DIR ${LUA_DIR}/include)
set(LUA_LIBRARY     ${LUA_DIR}/lib)
add_library(lua535 SHARED IMPORTED)
set_target_properties(lua535 PROPERTIES
    IMPORTED_IMPLIB "${LUA_LIBRARY}/lua535.lib"
    IMPORTED_LOCATION "${LUA_LIBRARY}/lua535.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${LUA_INCLUDE_DIR}"
    )

# 在顶层的 CMakeLists.txt 中，在 add_subdirectory 之前设置
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/c_lib)    # 对于静态库(.lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/c_lib)    # 对于动态库(.dll, .so) 在Linux/Mac
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)    # 对于可执行文件(.exe) 和 DLL（在Windows上）

# 确保目录存在
file(MAKE_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})

# 添加子目录
add_subdirectory(lua_adapter_lib)
add_subdirectory(src/AtomStudioClient)
add_subdirectory(src/AtomStudioController)
