#include "lua_global_var_lib.h"
#include <cstdlib>
#include <cstring>
#include <iostream>

GlobalVarManager::GlobalVarManager() : table_count_(0), initialized_(false) {}

GlobalVarManager::~GlobalVarManager() {
    cleanup();
}

void GlobalVarManager::init() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);

    if (!initialized_) {
        variables_.reserve(200);
        initialized_ = true;
        std::cout << "全局变量管理器初始化成功" << std::endl;
    }
}

void GlobalVarManager::cleanup() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);

    if (initialized_) {
        variables_.clear();
        table_count_ = 0;
        initialized_ = false;
    }
}

GlobalVarEntry* GlobalVarManager::get(const char* name) {
    if (!name || !initialized_) {
        return nullptr;
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);

    for (auto& var : variables_) {
        if (var.name() == name) {
            return &var;
        }
    }

    return nullptr;
}

bool GlobalVarManager::exists(const char* name) {
    if (!name || !initialized_) {
        return false;
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);

    for (const auto& var : variables_) {
        if (var.name() == name) {
            return true;
        }
    }

    return false;
}

GlobalVarType GlobalVarManager::getType(const char* name) {
    if (!name || !initialized_) {
        return GlobalVarType::NIL;
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);

    for (const auto& var : variables_) {
        if (var.name() == name) {
            return var.type();
        }
    }

    return GlobalVarType::NIL;
}

int GlobalVarManager::getTableCount() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return table_count_;
}

bool GlobalVarManager::copyLuaValue(lua_State* L, int index, GlobalVarValue& value) {
    switch (lua_type(L, index)) {
        case LUA_TNIL:
            value.setNil();
            return true;

        case LUA_TNUMBER:
            value.setNumber(lua_tonumber(L, index));
            return true;

        case LUA_TBOOLEAN:
            value.setBoolean(lua_toboolean(L, index) != 0);
            return true;

        case LUA_TSTRING: {
            const char* str = lua_tostring(L, index);
            value.setString(str);
            return true;
        }

        case LUA_TTABLE: {
            // 检查是否为二级table
            lua_pushvalue(L, index);
            lua_pushnil(L);
            bool has_nested_table = false;
            while (lua_next(L, -2) != 0) {
                if (lua_istable(L, -1)) {
                    has_nested_table = true;
                    lua_pop(L, 1); // 弹出值，保留键用于下一次迭代
                    break;
                }
                lua_pop(L, 1); // 弹出值，保留键用于下一次迭代
            }
            lua_pop(L, 1); // 弹出table

            if (has_nested_table) {
                return false; // 二级table不允许
            } else {
                value.setTable();
                return true;
            }
        }

        case LUA_TUSERDATA:
            value.setPointer(lua_touserdata(L, index));
            return true;

        default:
            return false;
    }
}

bool GlobalVarManager::set(lua_State* L, const char* name, int value_index) {
    if (!name || !initialized_) {
        return false;
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);

    // 查找现有变量
    GlobalVarEntry* existing_var = nullptr;
    size_t existing_index = variables_.size();
    bool found = false;

    for (size_t i = 0; i < variables_.size(); i++) {
        if (variables_[i].name() == name) {
            existing_var = &variables_[i];
            existing_index = i;
            found = true;
            break;
        }
    }

    int lua_type_val = lua_type(L, value_index);

    // 处理nil赋值 - 如果是nil，则删除变量
    if (lua_type_val == LUA_TNIL) {
        if (found) {
            // 如果是table类型减少计数
            if (existing_var->type() == GlobalVarType::TABLE) {
                table_count_--;
            }

            // 删除变量
            variables_.erase(variables_.begin() + existing_index);
        }
        return true; // nil赋值总是成功
    }

    // 检查table数量限制
    if (lua_type_val == LUA_TTABLE && !found) {
        if (table_count_ >= 20) {
            return false; // table数量超过限制
        }
    }

    if (found) {
        // 类型检查：table类型不能修改为其他类型
        if (existing_var->type() == GlobalVarType::TABLE && lua_type_val != LUA_TTABLE) {
            return false;
        }

        // 如果是table类型减少计数 若后续修改为可以修改为其他类型该行才成立
//        if (existing_var->type() == GlobalVarType::TABLE && lua_type_val != LUA_TTABLE) {
//            table_count_--;
//        }
    } else {
        // 创建新变量
        variables_.emplace_back();
        existing_var = &variables_.back();
        existing_var->setName(name);
    }

    // 如果是table类型增加计数
    if (lua_type_val == LUA_TTABLE && !found) {
        table_count_++;
    }

    GlobalVarValue new_value;
    if (!copyLuaValue(L, value_index, new_value)) {
        if (!found) {
            // 如果创建新变量失败，删除它
            variables_.pop_back();
        }
        return false;
    }

    existing_var->setValue(new_value);
    return true;
}

void GlobalVarManager::pushToLua(lua_State* L, const GlobalVarEntry* var) const {
    if (!var) {
        lua_pushnil(L);
        return;
    }

    switch (var->type()) {
        case GlobalVarType::NIL:
            lua_pushnil(L);
            break;
        case GlobalVarType::NUMBER:
            lua_pushnumber(L, var->value().number());
            break;
        case GlobalVarType::BOOLEAN:
            lua_pushboolean(L, var->value().boolean());
            break;
        case GlobalVarType::STRING:
            if (var->value().string()) {
                lua_pushstring(L, var->value().string());
            } else {
                lua_pushnil(L);
            }
            break;
        case GlobalVarType::TABLE:
            lua_newtable(L);
            break;
        case GlobalVarType::POINTER:
            if (var->value().pointer()) {
                lua_pushlightuserdata(L, var->value().pointer());
            } else {
                lua_pushnil(L);
            }
            break;
        default:
            lua_pushnil(L);
            break;
    }
}

// global索引操作
static int global_index(lua_State* L) {
    const char* key = luaL_checkstring(L, 2);

    // 确保全局变量管理器已初始化
    if (!GlobalVarManager::instance().isInitialized()) {
        lua_pushnil(L);
        return 1;
    }

    GlobalVarEntry* var = GlobalVarManager::instance().get(key);
    GlobalVarManager::instance().pushToLua(L, var);

    return 1;
}

// global赋值操作
static int global_newindex(lua_State* L) {
    const char* key = luaL_checkstring(L, 2);

    // 确保全局变量管理器已初始化
    if (!GlobalVarManager::instance().isInitialized()) {
        luaL_error(L, "全局变量管理器未初始化");
        return 0;
    }

    if (!GlobalVarManager::instance().set(L, key, 3)) {
        luaL_error(L, "设置全局变量失败: %s (可能原因: 二级table/类型冲突/数量超限)", key);
    }

    return 0;
}

// 注册global库
int luaopen_global_lib(lua_State* L) {
    // 初始化全局变量管理器（每个lua脚本都初始化一次）
    GlobalVarManager::instance().init();

    // 创建元表
    luaL_newmetatable(L, "global_metatable");

    // 设置元方法
    lua_pushstring(L, "__index");
    lua_pushcfunction(L, global_index);
    lua_settable(L, -3);

    lua_pushstring(L, "__newindex");
    lua_pushcfunction(L, global_newindex);
    lua_settable(L, -3);

    // 创建global表
    lua_newtable(L);

    // 设置元表
    luaL_getmetatable(L, "global_metatable");
    lua_setmetatable(L, -2);

    return 1;
}
