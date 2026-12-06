// SPDX-License-Identifier: MIT
// CPU 单元测试 · 测试用例（声明）
//
// 范围：**只测 sched::CPU 本身的行为**——四状态 Mealy 机的转移（δ）、输出（λ）、
//       不变式与部分性。deviceFile 的解析/收窄算法由 deviceFile_test 的 S001~S003 覆盖，
//       本套件不重复测；ServiceInterface 的协议码映射也不在此。
//
// 用例编号与《CPU 有限状态自动机分析》的章节一一对应，并与 systemTestCases.md 同步：
//
//   S004 构造与初态测试      §三 q0 / §十 I4      —— 构造不读文件、四属性注入、初态为 q0
//   S005 转移测试 · q0 行    §六 表第 1 行        —— 7 个符号全部驱动一遍
//   S006 转移测试 · q1 行    §六 表第 2 行        —— 7 个符号，含「节点恢复」后出 q1
//   S007 转移测试 · q2/q3 行 §六 表第 3、4 行     —— 8 个符号，含 g_F* 不可发生
//   S008 输出函数测试        §七 λ 表             —— ok / reason / util / curFreq 四列
//   S009 不变式测试          §十 I1 / §9.5        —— 基准快照、记忆单调
//   S010 部分性与不可达测试  §9.2 / §9.7 / §十一  —— 无表中不读表、表不倒退、收窄为空的例外
//   S011 最小性区分串测试    §9.4                —— 六对状态的区分串逐对驱动
//   S012 端到端场景测试      综合                  —— 冷启动 → 采样 → 调频 → 掉线 → 恢复
//
// 九个入口均返回「不一致条数」，0 表示该用例全通过；驱动据此汇总是非。

#ifndef SCHED_TEST_CPU_TESTS_H
#define SCHED_TEST_CPU_TESTS_H

namespace sched {
namespace test {
namespace cputest {

    // S004-构造与初态测试
    // 构造后必须停在 q0：(T,B)=(0,0)，util/curFreq 均为 0；四个构造实参原样注入；
    // 且构造前后挂点目录内文件数不变（I4：构造不产生任何文件 I/O）。
    // 返回失败项数。
    int constructionTest();

    // S005-转移测试（q0 行）
    // 从 q0 出发依次施加 g_F0 / g_F1 / g_T0 / g_T1 / s0 / s1 / s2，
    // 每次用独立实例与独立现场，断言落点与 §六 表第 1 行一致。
    int transitionQ0Test();

    // S006-转移测试（q1 行）
    // 先构造「表读不到、stat 可读」的现场把对象送到 q1，再施加 7 个符号。
    // g_T* / s1 / s2 前需把频率表节点「接回来」，模拟节点恢复。
    int transitionQ1Test();

    // S007-转移测试（q2、q3 行）
    // q2 由 setFreq 推进（q0 --s1--> q2），q3 由一次完整采样推进（q0 --g_T1--> q3）。
    // 两个状态下 g_F* 与 s0 形式上不可发生，用例只驱动可发生的 4 + 4 个符号。
    int transitionQ23Test();

    // S008-输出函数测试
    // 逐符号核对 §七 λ 表：ok 与 reason 两列、util 是否被改写、curFreqKHz 是否刷新；
    // 另含 D-32（回读不与目标比对）与「目标不在表内 → 夹取最近档位」两条实现口径。
    int outputTest();

    // S009-不变式测试
    // I1：hasPrevSample_ ⇒ prev 是某次成功 stat 读的快照（失败时不覆盖）；
    // §9.5：表一旦载入不回退、基准一旦建立不撤销；
    // I3'：curFreqKHz 只可能来自「回读成功值 / 写入目标值 / 初值 0」三者之一。
    int invariantTest();

    // S010-部分性与不可达测试
    // ① q2/q3 上不读表（删掉表节点后仍然 ok，证明前置判断生效）；
    // ② 表不会由非空变空（把表节点清空后 freqTable_ 原样保留）；
    // ③ §十一 的例外：收窄后为空时**写整表却返回 false**（失败改变了状态）。
    int partialTest();

    // S011-最小性区分串测试
    // §9.4 的六对状态，按表中给出的区分串实际驱动，断言同一输入串下输出可区分。
    int distinguishTest();

    // S012-端到端场景测试
    // 一条贴近真实运行的序列：冷启动 → 首帧占位 → 第二帧出利用率 → 调频夹取 →
    // 频率节点掉线 → 节点恢复 → 再采样。全程断言状态与输出。
    int scenarioTest();

} // namespace cputest
} // namespace test
} // namespace sched

#endif // SCHED_TEST_CPU_TESTS_H
