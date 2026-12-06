# ===========================================================
#  MiddleWare · system 子系统单元测试
#
#  用法（在 test/system_tests 下执行）：
#    make                 编译并运行全部套件
#    make deviceFile_test 只跑一个套件
#    make CPU_test        只跑 CPU 套件
#    make list            列出套件与被测源码
#    make clean           删掉本目录的 build/
#
#  与上层的唯一耦合是 MW：指向上层代码根（含 common/ 与 system/）。
#  本目录自成一体，产物落在 ./build，跑测试时 cwd 就是本目录。
# ===========================================================

MW       ?= ../..
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O1 -g
CPPFLAGS := -I$(MW) -I$(MW)/test
BUILD    ?= build

# MinGW / MSYS / Cygwin 下产物必须带 .exe，否则 make 认为目标不存在、每次重编
UNAME := $(shell uname -s)
ifneq (,$(findstring MINGW,$(UNAME)))
SUFFIX := .exe
endif
ifneq (,$(findstring MSYS,$(UNAME)))
SUFFIX := .exe
endif
ifneq (,$(findstring CYGWIN,$(UNAME)))
SUFFIX := .exe
endif

# 一个子目录 = 一个套件 = 一个可执行文件，目录内所有 .cpp 一起链接，
# 目录内所有 .h 作为依赖（改头文件会触发重编）
#
# CPU_test 依赖设备 I/O 三层（CPUFile / deviceFile / CPU 实现），这三层目前只在
# SGYB 分支完整；jun 分支的 CPU 还是骨架（不继承、无 FreqUtil、getCPUInfo 签名不同）。
# 故按依赖文件是否存在自动启用 —— 同一份 Makefile 在各分支都可用：
#   SGYB / 合并后：suites = deviceFile_test CPU_test
#   jun（当前）  ：suites 为空，make 只打印提示，本目录作代码存放
SUITES :=
ifneq (,$(wildcard $(MW)/system/include/deviceFile.h))
SUITES += deviceFile_test
endif
ifneq (,$(wildcard $(MW)/system/src/CPUFile.cpp))
SUITES += CPU_test
endif

# 被测源码按套件给：deviceFile 是 header-only，只需 FileService；
# CPU 套件还要 CPUFile.cpp（中间层构造/解析）与 CPU.cpp（设备层控制流）。
SRC_deviceFile_test := $(MW)/common/src/FileService.cpp
SRC_CPU_test        := $(MW)/common/src/FileService.cpp \
                       $(MW)/system/src/CPUFile.cpp \
                       $(MW)/system/src/CPU.cpp

.PHONY: all list clean $(SUITES) $(addprefix run-,$(SUITES))

ifeq ($(SUITES),)
all:
	@echo "[跳过] 当前分支缺少设备 I/O 三层（system/include/deviceFile.h、system/src/CPUFile.cpp），"
	@echo "       测试套件需在 SGYB 分支或合并后运行；本目录此时仅作代码存放。"
	@echo "       依赖到位后 make 会自动启用，无需改本文件。"
else
all: $(addprefix run-,$(SUITES))
endif

list:
	@echo suites: $(SUITES)
	@echo sources: deviceFile_test = $(SRC_deviceFile_test)
	@echo sources: CPU_test = $(SRC_CPU_test)
	@echo cases: deviceFile_test/deviceFile_cases/initCase + freqTableCases/case0..9 + xpuCases/case0..4
	@echo cases: CPU_test 由用例就地生成伪 sysfs（build/test_fake_cpu/），无外部数据文件

clean:
	rm -rf $(BUILD)

define SUITE_RULES
$(BUILD)/$(1)$(SUFFIX): $$(wildcard $(1)/*.cpp) $$(wildcard $(1)/*.h) $$(SRC_$(1))
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -o $$@ $$(filter %.cpp,$$^)

run-$(1): $(BUILD)/$(1)$(SUFFIX)
	@./$(BUILD)/$(1)$(SUFFIX)

$(1): run-$(1)
endef

$(foreach s,$(SUITES),$(eval $(call SUITE_RULES,$(s))))
