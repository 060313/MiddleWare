# SPDX-License-Identifier: MIT
# ============================================================================
# 语法测试 —— Makefile 命令入口（薄壳）
# ============================================================================
#
# 测试代码本体在 run.sh（与本 Makefile 分离）：文件收集、环境探测、跳过
# 登记、逐文件检查与汇总全部在脚本内实现；本文件只做 make 命令转发与
# 环境变量透传，不含任何测试逻辑。
#
# 用法：
#   make -C test/syntax_test            # syntax + headers（无 SDK 环境也可跑）
#   make -C test/syntax_test syntax     # 仅语法检查
#   make -C test/syntax_test headers    # 仅头文件自足性
#   make -C test/syntax_test objects    # 编译为目标文件
#   make -C test/syntax_test clean
#
# 变量透传（经 export 交给 run.sh）：
#   CXX               编译器（默认 g++）
#   ONNXRUNTIME_ROOT  ONNX Runtime SDK 根目录（默认 /opt/onnxruntime）
#   OBJDIR            objects 输出目录；Windows 本机必须为 ASCII 路径：
#                       make -C test/syntax_test objects OBJDIR=C:/Temp/wchk/syntax_obj
#
# 环境依赖跳过规则（ONNXruntime.cpp / UDSService.cpp）见 run.sh 内 NEEDS_* 登记。
# 本目录不含 *_test.cpp，顶层 `make test` 不受影响。
# ============================================================================

SYNTAX_ROOT := $(abspath $(dir $(firstword $(MAKEFILE_LIST))))

CXX              ?= g++
ONNXRUNTIME_ROOT ?= /opt/onnxruntime
OBJDIR           ?= $(SYNTAX_ROOT)/build/obj
BUILD            ?= $(SYNTAX_ROOT)/build

export CXX ONNXRUNTIME_ROOT OBJDIR

.PHONY: all syntax headers objects clean

all: syntax headers

syntax:
	@bash "$(SYNTAX_ROOT)/run.sh" syntax

headers:
	@bash "$(SYNTAX_ROOT)/run.sh" headers

objects:
	@bash "$(SYNTAX_ROOT)/run.sh" objects

clean:
	@rm -rf "$(BUILD)"
