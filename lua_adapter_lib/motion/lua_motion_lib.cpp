#include "lua_motion_lib.h"
#include <stdio.h>

int MovL(lua_State *L) {
    const char* command = luaL_checkstring(L, 1);
    printf("MovL received: %s\n", command);
    lua_pushboolean(L, 1);
    return 1;
}

// 函数注册表
static const luaL_Reg lua_motion[] = {
    {"MovL", MovL},
    {NULL, NULL}
};

int luaopen_motion_lib(lua_State *L) {
#if LUA_VERSION_NUM >= 502
    luaL_newlib(L, lua_motion);
#else
    luaL_register(L, "lua_motion", lua_motion);
#endif

    // 将MovL注册到全局环境
    lua_getfield(L, -1, "MovL");  // 获取lua_motion.MovL
    lua_setglobal(L, "MovL");     // 设置为全局MovL

    return 1;
}
