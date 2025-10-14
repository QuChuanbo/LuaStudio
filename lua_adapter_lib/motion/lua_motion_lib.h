#ifndef LUA_MOTION_LIB_H
#define LUA_MOTION_LIB_H

#ifdef __cplusplus
extern "C" {
#endif

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#ifdef __cplusplus
}
#endif
// 正确的平台检测和导出宏定义
//#define LUA_LIB_API __declspec(dllexport)

// 函数声明
int luaopen_motion_lib(lua_State *L);

// MovL函数实现
int MovL(lua_State *L);

#endif // LUA_MOTION_LIB_H
