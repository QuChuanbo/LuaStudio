#lua_motion
add_library(lua_motion SHARED motion/lua_motion_lib.cpp)

target_link_libraries(lua_motion PRIVATE
    lua535
)

target_include_directories(lua_motion PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/motion
    ${LUA_INCLUDE_DIR}
)

set_target_properties(lua_motion PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/c_lib
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/c_lib
)

#lua_global_var
add_library(lua_global_var SHARED global_variable/lua_global_var_lib.cpp)

target_link_libraries(lua_global_var PRIVATE
    lua535
)

target_include_directories(lua_global_var PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/global_variable
    ${LUA_INCLUDE_DIR}
)

set_target_properties(lua_global_var PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/c_lib
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/c_lib
)
