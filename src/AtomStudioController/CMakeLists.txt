set(PROJECT_SOURCES
        main.cpp
        LowerMachine.cpp
        LowerMachine.h
#        LuaThread.cpp
#        LuaThread.h
#        LuaDebugClient.cpp
#        LuaDebugClient.h
        ../lib/lua_runner/lua_runner.cpp
        ../lib/lua_runner/lua_runner.h

        ../lib/protocol/protocol.h
        ${TS_FILES}
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(AtomStudioController
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
# Define target properties for Android with Qt 6 as:
#    set_property(TARGET lua_runner APPEND PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
#                 ${CMAKE_CURRENT_SOURCE_DIR}/android)
# For more information, see https://doc.qt.io/qt-6/qt-add-executable.html#target-creation

    qt_create_translation(QM_FILES ${CMAKE_SOURCE_DIR} ${TS_FILES})
else()
    if(ANDROID)
        add_library(AtomStudioController SHARED
            ${PROJECT_SOURCES}
        )
# Define properties for Android with Qt 5 after find_package() calls as:
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    else()
        add_executable(AtomStudioController
            ${PROJECT_SOURCES}
        )
    endif()

    qt5_create_translation(QM_FILES ${CMAKE_SOURCE_DIR} ${TS_FILES})
endif()

set_target_properties(lua_motion PROPERTIES
    IMPORTED_IMPLIB "${CMAKE_BINARY_DIR}/lua_adapter_lib/liblua_motion.dll.a"
    IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/bin/c_lib/liblua_motion.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/lua_adapter_lib/motion"
)

target_link_libraries(AtomStudioController PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    lua535
    lua_motion
    lua_global_var
    )

target_include_directories(AtomStudioController PRIVATE
    ${LUA_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/lua_adapter_lib/motion
    ${CMAKE_SOURCE_DIR}/lua_adapter_lib/global_variable
)
message(CMAKE_SOURCE_DIR "  Library: ${CMAKE_SOURCE_DIR}")
set_target_properties(AtomStudioController PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER my.example.com
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(AtomStudioController)
endif()
