local socket = require("socket")

function start_debug_server(host, port)
    local server = assert(socket.bind(host, port))
    print(string.format("调试服务端启动在 %s:%d", host, port))
    print("等待客户端连接...")
    
    local client = server:accept()
    print("客户端已连接")
    
    client:send("DEBUGGER_CONNECTED\n")
    
    -- 存储调用栈信息用于步出功能
    local call_stack = {}
    
    while true do
        local data, err = client:receive()
        if not data then
            print("连接断开:", err)
            break
        end
        
        if data == "PROGRAM_END" then
            print("程序执行完毕")
            break
        elseif data:find("LINE:") then
            local line_num = data:match("LINE:(%d+)")
            local vars = data:match("|(.+)$") or "无变量信息"
            
            -- 更新调用栈信息
            if not data:find("|RUNNING|") then
                -- 假设每次暂停时调用栈深度增加
                table.insert(call_stack, line_num)
            end
            
            if data:find("|RUNNING|") then
                -- 运行模式下的输出（只显示，不等待指令）
                print(string.format("↳ 执行: 第%s行 | 变量: %s", line_num, vars))
            else
                -- 单步模式下的输出（等待指令）
                print(string.format("⏸ 暂停: 第%s行 | 调用栈深度: %d | 变量: %s", 
                                   line_num, #call_stack, vars))
                
                -- 进入命令循环
                while true do
                    io.write("调试命令 (s:步进, n:步过, f:步出, r 行号:运行到指定行, c:继续到结束, b 行号:设断点, delb 行号:删除断点, q:退出): ")
                    local command = io.read()
                    
                    if command == "s" then
                        client:send("STEP\n")
                        break
                    elseif command == "n" then
                        client:send("STEP_OVER\n")
                        break
                    elseif command == "f" then
                        -- 发送当前调用栈深度用于步出
                        client:send("STEP_OUT:" .. tostring(#call_stack) .. "\n")
                        table.remove(call_stack) -- 弹出当前栈帧
                        break
                    elseif command:sub(1,1) == "r" and command:sub(2,2) ~= "b" then
                        -- 检查格式: r 后面必须有一个空格，然后是数字
                        if command:match("^r (%d+)$") then
                            local target_line = command:match("^r (%d+)$")
                            client:send("RUN_TO_LINE:" .. target_line .. "\n")
                            break
                        else
                            print("错误: 格式应为 'r 行号' (例如: r 9)")
                        end
                    elseif command == "c" then
                        client:send("RUN_TO_END\n")
                        call_stack = {} -- 清空调用栈
                        break
                    elseif command:sub(1,1) == "b" and command:sub(2,2) ~= " " then
                        print("错误: 格式应为 'b 行号' (例如: b 9)")
                    elseif command:sub(1,1) == "b" and command:sub(2,2) == " " then
                        -- 检查格式: b 后面必须有一个空格，然后是数字
                        if command:match("^b (%d+)$") then
                            local breakpoint = command:match("^b (%d+)$")
                            client:send("SET_BREAK:" .. breakpoint .. "\n")
                            -- 设置断点后不跳出循环，继续等待其他命令
                            print("已发送断点设置请求，等待客户端确认...")
                        else
                            print("错误: 格式应为 'b 行号' (例如: b 9)")
                        end
                    elseif command:sub(1,4) == "delb" and command:sub(5,5) ~= " " then
                        print("错误: 格式应为 'delb 行号' (例如: delb 9)")
                    elseif command:sub(1,4) == "delb" and command:sub(5,5) == " " then
                        -- 检查格式: delb 后面必须有一个空格，然后是数字
                        if command:match("^delb (%d+)$") then
                            local breakpoint = command:match("^delb (%d+)$")
                            client:send("REMOVE_BREAK:" .. breakpoint .. "\n")
                            -- 删除断点后不跳出循环，继续等待其他命令
                            print("已发送断点删除请求，等待客户端确认...")
                        else
                            print("错误: 格式应为 'delb 行号' (例如: delb 9)")
                        end
                    elseif command == "q" then
                        client:send("QUIT\n")
                        break
                    else
                        print("错误: 未知命令 '" .. command .. "'，请重新输入")
                    end
                end
            end
        end
    end
    
    client:close()
    server:close()
end

start_debug_server("192.168.137.110", 8172)