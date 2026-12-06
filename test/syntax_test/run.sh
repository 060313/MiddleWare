#!/usr/bin/env bash
# ============================================================================
# 语法测试驱动（测试代码本体，与 Makefile 分离）
# ============================================================================
#
# 范围：**只做语法与编译层检查**，不测试功能行为、不测试 DQN 算法有效性。
#   - syntax ：全部源文件 -fsyntax-only 严格语法检查（-Wall -Wextra -Werror）
#   - headers：全部模块头文件「自足性」检查——每个头单独作为翻译单元编译
#   - objects：真实编译（-c 产出 .o），覆盖语法检查不含的汇编与目标文件层
#
# 用法：
#   bash run.sh              # syntax + headers
#   bash run.sh syntax       # 仅语法检查
#   bash run.sh headers      # 仅头文件自足性
#   bash run.sh objects      # 仅编译目标文件
#
# 可用环境变量：
#   CXX               编译器（默认 g++）
#   ONNXRUNTIME_ROOT  ONNX Runtime SDK 根目录（默认 /opt/onnxruntime）
#   OBJDIR            objects 目标输出目录（默认 ./build/obj；
#                     Windows 本机必须为 ASCII 路径，中文路径汇编器报 can't create）
#
# 环境依赖的源文件统一在 NEEDS_* 登记：缺对应环境时 SKIP，不计为失败。
# 也可经 make 入口调用（变量透传）：make -C test/syntax_test objects OBJDIR=...
# ============================================================================

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

CXX="${CXX:-g++}"
ONNXRUNTIME_ROOT="${ONNXRUNTIME_ROOT:-/opt/onnxruntime}"
OBJDIR="${OBJDIR:-$SCRIPT_DIR/build/obj}"

# 与顶层构建同一套诊断开关（不带 -O2 -g：语法层检查不需要优化信息）
FLAGS="-std=c++17 -Wall -Wextra -Werror -I$ROOT -I$ONNXRUNTIME_ROOT/include"

# ---------------------------------------------------------------------------
# 环境依赖文件登记（按文件基名）
#   - ONNXruntime.cpp：依赖 ONNX Runtime SDK 头（<onnxruntime_cxx_api.h>）
#   - UDSService.cpp：依赖 POSIX 头（poll / epoll / eventfd / unix domain socket）
# ---------------------------------------------------------------------------
NEEDS_SDK_FILE="ONNXruntime.cpp"
NEEDS_POSIX_FILE="UDSService.cpp"

HAS_ONNX_SDK=0
[ -f "$ONNXRUNTIME_ROOT/include/onnxruntime_cxx_api.h" ] && HAS_ONNX_SDK=1
POSIX_OS=1
uname -s | grep -qE 'MINGW|MSYS|CYGWIN' && POSIX_OS=0

# ---------------------------------------------------------------------------
# 文件收集（与顶层 module.mk 的 wildcard 同口径：六个模块的 src/include）
# ---------------------------------------------------------------------------
collect_srcs() {
    find "$ROOT"/common/src "$ROOT"/data/src "$ROOT"/agent/src \
         "$ROOT"/system/src "$ROOT"/service/src "$ROOT"/app/src \
         -name '*.cpp' | sort
}

collect_headers() {
    find "$ROOT"/common/include "$ROOT"/data/include "$ROOT"/agent/include \
         "$ROOT"/system/include "$ROOT"/service/include "$ROOT"/app/include \
         -maxdepth 1 -name '*.h' | sort
}

# 返回 0 = 应跳过（并打印 SKIP 行）；返回 1 = 正常检查
should_skip() {
    case "$(basename "$1")" in
    "$NEEDS_SDK_FILE")
        if [ "$HAS_ONNX_SDK" != "1" ]; then
            echo "SKIP(无 ONNX SDK): ${1#"$ROOT"/}"
            return 0
        fi ;;
    "$NEEDS_POSIX_FILE")
        if [ "$POSIX_OS" != "1" ]; then
            echo "SKIP(非 POSIX): ${1#"$ROOT"/}"
            return 0
        fi ;;
    esac
    return 1
}

# ---------------------------------------------------------------------------
# 逐文件执行：run_files <syntax|objects> （文件清单从 stdin 读入）
# ---------------------------------------------------------------------------
run_files() {
    local mode="$1"
    local fail=0 pass=0 skip=0 s
    while read -r s; do
        if should_skip "$s"; then
            skip=$((skip+1))
            continue
        fi
        if [ "$mode" = "syntax" ]; then
            if "$CXX" $FLAGS -fsyntax-only "$s"; then
                pass=$((pass+1)); echo "PASS: ${s#"$ROOT"/}"
            else
                fail=1; echo "FAIL: ${s#"$ROOT"/}"
            fi
        else
            local rel="${s#"$ROOT"/}" obj="$OBJDIR/${s#"$ROOT"/}"
            obj="${obj%.cpp}.o"
            mkdir -p "$(dirname "$obj")"
            if "$CXX" $FLAGS -c "$s" -o "$obj"; then
                pass=$((pass+1)); echo "PASS: $rel"
            else
                fail=1; echo "FAIL: $rel"
            fi
        fi
    done
    echo "== $mode：通过 $pass，跳过 $skip，失败 $fail =="
    return $fail
}

mode="${1:-all}"
case "$mode" in
syntax)
    collect_srcs | run_files syntax || exit 1 ;;
headers)
    collect_headers | run_files syntax || exit 1 ;;
objects)
    collect_srcs | run_files objects || exit 1 ;;
all)
    collect_srcs | run_files syntax || exit 1
    collect_headers | run_files syntax || exit 1 ;;
*)
    echo "用法: bash run.sh [syntax|headers|objects|all]" >&2
    exit 2 ;;
esac
