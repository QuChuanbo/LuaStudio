local socket = require("socket")

function create_debug_hook(debug_socket, target_script)
    local breakpoints = {}
    local run_mode = "STEP"
    local step_out_level = 0
    local step_over_lines = {}
    local run_to_line = nil
    
    return function(event, line)
        if event == "line" then
            -- 获取当前执行的源代码信息
            local info = debug.getinfo(2, "S")
            local source = info.source or ""
            
            -- 只监控目标脚本的执行（忽略调试器自身的代码）
            if not source:find(target_script) and source ~= "=" .. target_script then
                return  -- 跳过调试器自身的行号
            end
            
            -- 检查是否有断点
            local has_breakpoint = breakpoints[tostring(line)]
            
            -- 获取调用栈信息用于步出功能
            local stack_level = 0
            while debug.getinfo(stack_level + 3, "S") do
                stack_level = stack_level + 1
            end
            
            -- 检查步出条件
            local should_step_out = (step_out_level > 0 and stack_level < step_out_level)
            
            -- 检查步过条件
            local should_step_over = false
            if #step_over_lines > 0 then
                for _, l in ipairs(step_over_lines) do
                    if l == line then
                        should_step_over = true
                        break
                    end
                end
            end
            
            -- 检查运行到指定行条件
            local should_run_to_line = (run_to_line and line == run_to_line)
            
            -- 获取变量快照（只获取目标脚本的局部变量）
            local local_vars = {}
            local i = 1
            while true do
                local name, value = debug.getlocal(2, i)
                if not name then break end
                if name:sub(1,1) ~= "(" then
                    local_vars[name] = tostring(value)
                end
                i = i + 1
            end
            
            local vars_str = ""
            for k, v in pairs(local_vars) do
                vars_str = vars_str .. k .. "=" .. v .. ", "
            end
            
            -- 检查是否需要暂停（断点、步出、步过、运行到指定行）
            local should_pause = has_breakpoint or should_step_out or should_step_over or should_run_to_line
            
            -- 修改点1: 在运行模式下也要检查是否到达目标行
            if run_mode == "RUN" and not should_pause then
                -- 运行模式：发送行号但不等待指令
                local message = string.format("LINE:%d|RUNNING|%s", line, vars_str)
                debug_socket:send(message .. "\n")
                return
            else
                -- 单步模式或遇到需要暂停的条件
                local message = string.format("LINE:%d|%s", line, vars_str)
                debug_socket:send(message .. "\n")
                
                -- 重置特殊条件
                if should_step_out then
                    step_out_level = 0
                end
                
                if should_step_over then
                    step_over_lines = {}
                end
                
                if should_run_to_line then
                    run_to_line = nil
                    run_mode = "STEP" -- 运行到指定行后恢复单步模式
                end
                
                -- 等待调试指令
                while true do
                    local command, err = debug_socket:receive()
                    if not command then
                        error("调试连接断开: " .. (err or "unknown"))
                    end
                    
                    if command == "STEP" then
                        run_mode = "STEP"
                        break
                    elseif command == "STEP_OVER" then
                        run_mode = "STEP"
                        -- 记录当前行用于步过
                        step_over_lines = {line}
                        break
                    elseif command:find("STEP_OUT:") then
                        run_mode = "STEP"
                        step_out_level = tonumber(command:match("STEP_OUT:(%d+)"))
                        break
                    elseif command:find("RUN_TO_LINE:") then
                        run_mode = "RUN" -- 设置为运行模式
                        run_to_line = tonumber(command:match("RUN_TO_LINE:(%d+)"))
                        break
                    elseif command == "RUN_TO_END" then
                        run_mode = "RUN"
                        step_out_level = 0
                        step_over_lines = {}
                        run_to_line = nil
                        break
                    elseif command:find("SET_BREAK:") then
                        local bp_line = command:match("SET_BREAK:(%d+)")
                        breakpoints[bp_line] = true
                        print("设置断点于第" .. bp_line .. "行")
                    elseif command:find("REMOVE_BREAK:") then
                        local bp_line = command:match("REMOVE_BREAK:(%d+)")
                        if breakpoints[bp_line] then
                            breakpoints[bp_line] = nil
                            print("已删除第" .. bp_line .. "行的断点")
                        else
                            print("第" .. bp_line .. "行没有设置断点")
                        end
                    elseif command == "QUIT" then
                        os.exit(0)
                    end
                end
            end
        end
    end
end

function debug_execute(script_path, host, port)
    local debug_socket = assert(socket.connect(host, port))
    local welcome = debug_socket:receive()
    print("连接到调试服务端:", welcome)
    
    -- 传递目标脚本名给调试钩子
    local debug_hook = create_debug_hook(debug_socket, script_path)
    debug.sethook(debug_hook, "l")
    
    local chunk, err = loadfile(script_path)
    if not chunk then
        error("加载脚本失败: " .. err)
    end
    
    print("开始调试: " .. script_path)
    local success, result = pcall(chunk)
    
    debug_socket:send("PROGRAM_END\n")
    debug.sethook()
    debug_socket:close()
    
    if not success then
        error("执行错误: " .. result)
    end
    
    return result
end

-- 使用示例
debug_execute("test.lua", "192.168.137.110", 8172)