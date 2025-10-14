------------------全局变量使用示例--------------------
--[[
机器人自动启动进入用户AR程序前会创建全局变量global，global中没有变量元素
用户读写全局变量的方式为global.XXX
注意：用户不能在程序中对全局变量global赋值，例如 global=... 这样会全局变量将会无效. 

可以实现多线程的共享通信，支持全部变量类型
使用时需要注意以下几点:
1.全局变量不能有二级table ，例如 global.v = {p1} global.v = {{11},22} 会出错
2.全局变量不能实现相加操作  例如 global.v = p1  MOVP(global.v + X(10)) 会出错
  运动指令可以直接调用      例如 global.v = p1  MOVP(global.v) 正确 
                                 global.v = {x=300,y=10,z=-10}  MOVP(global.v) 正确
3.全局变量最大支持200个，global.v1 ... global.v200 且 当 全局变量元素v 为table时，最多允许20个table变量
4.当全局变量赋值为table类型后不允许在修改为其它类型 例如 global.v = p1 global.v = 10 会出错,
                                                   其它类型可以任意使用 如 global.v = 10 为numble类型 在赋值为 串类型 global.v = "test" 是允许的
5.全局变量在上电期间是保持的，只在开机时初始化一次
6.全局变量不等运动状态是否结束

--]]

--开始初始化全局变量
global.a = nil
global.b = 0
global.c = "string"
global.d = false
--global.v = {{11},22} 

-- 先检查 p0 是否存在，如果不存在则创建一个模拟的点数据
if p0 == nil then
    -- 创建一个模拟的点数据table
    p0 = {
        x = 0, y = 0, z = 0,
        c = 0, h = 0  -- 添加c和h字段
    }
end

global.e = p0 --点类型数据

--[[
由于多线程有优先级的问题,在使用全局变量时要在一个线程中初始化完成标志，
其它线程等到初始化完成在使用全局变量
--]]
global.init = true	--初始化完成


function main()
	print("run\n");
	print(global.init)
	--当前CPU打印全局变量
	print("global.a:", global.a)
	os.execute("ping 127.0.0.1 -n 2 > nul")
	print("global.b:", global.b)
	os.execute("ping 127.0.0.1 -n 2 > nul")
	print("global.c:", global.c)
	os.execute("ping 127.0.0.1 -n 2 > nul")
	print("global.d:", global.d)
	os.execute("ping 127.0.0.1 -n 2 > nul")
	
	-- 安全地访问 global.e 的属性
	if global.e ~= nil then
	    print("global.e.x:", global.e.x)
	    print("global.e.y:", global.e.y) 
	    print("global.e.z:", global.e.z)
	    print("global.e.c:", global.e.c)
	    print("global.e.h:", global.e.h)
	else
	    print("global.e is nil")
	end
	os.execute("ping 127.0.0.1 -n 2 > nul")

	-- 修改为有限循环，避免无限循环		
	for i = 1, 5000 do
		global.b = global.b + 1	--修改全局变量b
		print("global.b updated to:", global.b)
		os.execute("ping 127.0.0.1 -n 2 > nul")
	end
	
	print("脚本执行完成")
end