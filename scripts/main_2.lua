function main()
	print("run\n");
	repeat	
		os.execute("ping 127.0.0.1 -n 2 > nul")
	until global.init == true	--等待初始化完成
	-- global.init = nil
	print("全局变量初始化完成")
	while true do
		print(global.a)
		os.execute("ping 127.0.0.1 -n 2 > nul")
		print("------------------------------")
		print(global.b)
		print("------------------------------")
		print("++++++++++++++++++++++++++++++")
		print(global.b)
		print("++++++++++++++++++++++++++++++")
		os.execute("ping 127.0.0.1 -n 2 > nul")
		if global.b > 10 then  
			global.b = 0
			print("global.b大于10清0") 
		end
		print(global.c)
		os.execute("ping 127.0.0.1 -n 2 > nul")
		print(global.d)
		os.execute("ping 127.0.0.1 -n 2 > nul")
		print(global.e.x,global.e.y,global.e.z,global.e.c,global.e.h)
		os.execute("ping 127.0.0.1 -n 2 > nul")
	end
end
