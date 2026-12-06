# FileService 模型基单元测试（驱动 + 桩 + 13 条用例）
#
# 用法（Linux / WSL）：
#   make test      —— 构建并以 LD_PRELOAD 挂桩运行（13 条用例全部可用）
#   make run       —— 不挂桩运行（TC-FS-08 转 SKIP，其余照常）
#   make clean
#
# 被测对象 ../common/src/FileService.cpp 直接编入驱动；模型与夹具为测试本地单元。

CXX      ?= g++
ROOT     := ../../..
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -I$(ROOT)
SOFLAGS  := -std=c++17 -Wall -Wextra -Werror -fPIC -shared   # _GNU_SOURCE 由 stub_fs.cpp 自行定义

DRIVER := driver_fs
STUB   := stub_fs.so

.PHONY: all test run clean

all: $(DRIVER) $(STUB)

$(DRIVER): driver_fs.o cases_fs.o fixture_fs.o FileService.o
	$(CXX) $(CXXFLAGS) -o $@ $^

driver_fs.o: driver_fs.cpp cases_fs.h harness_fs.h model_fs.h fixture_fs.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

cases_fs.o: cases_fs.cpp cases_fs.h harness_fs.h model_fs.h fixture_fs.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

fixture_fs.o: fixture_fs.cpp fixture_fs.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

FileService.o: $(ROOT)/common/src/FileService.cpp $(ROOT)/common/include/FileService.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(STUB): stub_fs.cpp
	$(CXX) $(SOFLAGS) -o $@ $<

test: all
	LD_PRELOAD=./$(STUB) ./$(DRIVER)

run: $(DRIVER)
	./$(DRIVER)

clean:
	rm -f $(DRIVER) $(STUB) *.o
