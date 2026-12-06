// SPDX-License-Identifier: MIT
// CPU 单元测试 · 测试驱动程序
//
// 驱动只做三件事：
//   1. 编译期契约断言（继承关系 / 多态析构 / 可实例化）——写错继承链在编译期就炸；
//   2. 按固定顺序编排九个用例，逐块打印标题；
//   3. 汇总失败条数并给出进程退出码（0=全通过），供 make test 直接判定。
//
// 被测对象一律在用例内就地构造，驱动不持有任何 CPU 实例，也不碰伪设备目录。

#include <cstdio>
#include <type_traits>

#include "CPU_tests.h"
#include "system/include/CPU.h"

namespace ct = sched::test::cputest;

// IF-01：CPU 必须经 openEulerCPUFile 继承 deviceFile（三层职责不得合并）
static_assert(std::is_base_of_v<sched::openEulerCPUFile, sched::CPU>,
              "CPU 必须继承 openEulerCPUFile（节点布局在中间层）");
static_assert(std::is_base_of_v<sched::deviceFile, sched::CPU>,
              "CPU 必须间接继承 deviceFile（freqTable_ 与收窄逻辑在基类）");

// IF-02：必须可经基类指针安全析构
static_assert(std::has_virtual_destructor_v<sched::CPU>,
              "CPU 必须可经基类指针安全析构");

// IF-03：设备层是具体类，不能有纯虚残留
static_assert(!std::is_abstract_v<sched::CPU>,
              "CPU 必须是可实例化的具体类（refreshInfo / setFreq 均已实现）");

// IF-04：跨线程共享的对象不可拷贝（拷贝会复制 mutex，语义上必然是错的）
static_assert(!std::is_copy_constructible_v<sched::CPU>,
              "CPU 持有 mutex，不应可拷贝");

int main() {
    int fatal = 0;

    std::printf("== S004 构造与初态测试\n");
    fatal += ct::constructionTest();

    std::printf("\n== S005 转移测试（q0 行）\n");
    fatal += ct::transitionQ0Test();

    std::printf("\n== S006 转移测试（q1 行）\n");
    fatal += ct::transitionQ1Test();

    std::printf("\n== S007 转移测试（q2 / q3 行）\n");
    fatal += ct::transitionQ23Test();

    std::printf("\n== S008 输出函数测试\n");
    fatal += ct::outputTest();

    std::printf("\n== S009 不变式测试\n");
    fatal += ct::invariantTest();

    std::printf("\n== S010 部分性与不可达测试\n");
    fatal += ct::partialTest();

    std::printf("\n== S011 最小性区分串测试\n");
    fatal += ct::distinguishTest();

    std::printf("\n== S012 端到端场景测试\n");
    fatal += ct::scenarioTest();

    std::printf("\n%s (total failed %d)\n", fatal == 0 ? "== all tests passed" : "== some tests failed",
                fatal);
    return fatal == 0 ? 0 : 1;
}
