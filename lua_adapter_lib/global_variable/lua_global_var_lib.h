#ifndef GLOBAL_VAR_H
#define GLOBAL_VAR_H

#ifdef __cplusplus
extern "C" {
#endif

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#ifdef __cplusplus
}
#endif

#include <string>
#include <vector>
#include <memory>
#include <mutex>

// 定义全局变量的类型
enum class GlobalVarType {
    NIL,
    NUMBER,
    BOOLEAN,
    STRING,
    TABLE,
    POINTER
};

// 全局变量的值（使用variant-like结构存储不同类型）
class GlobalVarValue {
public:
    GlobalVarValue() : type_(GlobalVarType::NIL) {}
    ~GlobalVarValue() { cleanup(); }

    GlobalVarValue(const GlobalVarValue& other) { copyFrom(other); }
    GlobalVarValue& operator=(const GlobalVarValue& other) {
        if (this != &other) {
            cleanup();
            copyFrom(other);
        }
        return *this;
    }

    GlobalVarValue(GlobalVarValue&& other) noexcept { moveFrom(std::move(other)); }
    GlobalVarValue& operator=(GlobalVarValue&& other) noexcept {
        if (this != &other) {
            cleanup();
            moveFrom(std::move(other));
        }
        return *this;
    }

    void setNumber(double value) {
        cleanup();
        type_ = GlobalVarType::NUMBER;
        number_ = value;
    }

    void setBoolean(bool value) {
        cleanup();
        type_ = GlobalVarType::BOOLEAN;
        boolean_ = value;
    }

    void setString(const char* value) {
        cleanup();
        type_ = GlobalVarType::STRING;
        if (value) {
            string_ = new std::string(value);
        } else {
            string_ = nullptr;
        }
    }

    void setPointer(void* value) {
        cleanup();
        type_ = GlobalVarType::POINTER;
        pointer_ = value;
    }

    void setTable() {
        cleanup();
        type_ = GlobalVarType::TABLE;
    }

    void setNil() {
        cleanup();
        type_ = GlobalVarType::NIL;
    }

    GlobalVarType type() const { return type_; }
    double number() const { return number_; }
    bool boolean() const { return boolean_; }
    const char* string() const { return string_ ? string_->c_str() : nullptr; }
    void* pointer() const { return pointer_; }

private:
    void cleanup() {
        if (type_ == GlobalVarType::STRING && string_) {
            delete string_;
            string_ = nullptr;
        }
        type_ = GlobalVarType::NIL;
    }

    void copyFrom(const GlobalVarValue& other) {
        type_ = other.type_;
        switch (type_) {
            case GlobalVarType::NUMBER:
                number_ = other.number_;
                break;
            case GlobalVarType::BOOLEAN:
                boolean_ = other.boolean_;
                break;
            case GlobalVarType::STRING:
                if (other.string_) {
                    string_ = new std::string(*other.string_);
                } else {
                    string_ = nullptr;
                }
                break;
            case GlobalVarType::POINTER:
                pointer_ = other.pointer_;
                break;
            case GlobalVarType::TABLE:
            case GlobalVarType::NIL:
                break;
        }
    }

    void moveFrom(GlobalVarValue&& other) {
        type_ = other.type_;
        switch (type_) {
            case GlobalVarType::NUMBER:
                number_ = other.number_;
                break;
            case GlobalVarType::BOOLEAN:
                boolean_ = other.boolean_;
                break;
            case GlobalVarType::STRING:
                string_ = other.string_;
                other.string_ = nullptr;
                other.type_ = GlobalVarType::NIL;
                break;
            case GlobalVarType::POINTER:
                pointer_ = other.pointer_;
                break;
            case GlobalVarType::TABLE:
            case GlobalVarType::NIL:
                break;
        }
    }

    GlobalVarType type_;
    union {
        double number_;
        bool boolean_;
        std::string* string_;
        void* pointer_;
    };
};

// 全局变量条目
class GlobalVarEntry {
public:
    GlobalVarEntry() : name_(), value_() {}
    GlobalVarEntry(const std::string& name, const GlobalVarValue& value)
        : name_(name), value_(value) {}

    const std::string& name() const { return name_; }
    void setName(const std::string& name) { name_ = name; }

    GlobalVarValue& value() { return value_; }
    const GlobalVarValue& value() const { return value_; }
    void setValue(const GlobalVarValue& value) { value_ = value; }

    GlobalVarType type() const { return value_.type(); }

private:
    std::string name_;
    GlobalVarValue value_;
};

// 全局变量管理器
class GlobalVarManager {
public:
    static GlobalVarManager& instance() {
        static GlobalVarManager instance;
        return instance;
    }

    void init();
    void cleanup();

    GlobalVarEntry* get(const char* name);
    bool exists(const char* name);
    GlobalVarType getType(const char* name);
    int getTableCount() const;
    bool set(lua_State* L, const char* name, int value_index);

    void pushToLua(lua_State* L, const GlobalVarEntry* var) const;

    bool isInitialized() const {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        return initialized_;
    }

private:
    GlobalVarManager();
    ~GlobalVarManager();
    GlobalVarManager(const GlobalVarManager&) = delete;
    GlobalVarManager& operator=(const GlobalVarManager&) = delete;

    bool copyLuaValue(lua_State* L, int index, GlobalVarValue& value);

    std::vector<GlobalVarEntry> variables_;
    size_t table_count_ = 0;
    bool initialized_ = false;
    mutable std::recursive_mutex mutex_;
};

// Lua库函数
int luaopen_global_lib(lua_State* L);

#endif // GLOBAL_VAR_H
