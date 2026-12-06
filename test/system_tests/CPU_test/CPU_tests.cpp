// SPDX-License-Identifier: MIT
// CPU 单元测试 · 测试用例（实现）
//
// 本套件把《CPU 有限状态自动机分析》的转移表（§六）与输出表（§七）逐格落成断言：
// 每个用例先用夹具把对象**送到起始状态**，再施加一个输入符号，最后断言
// (T,B) 的落点、ok / reason、util 与 curFreqKHz 四条。纸上表格与代码一一对应，
// 转移表里哪个格子写错，这里就会有一行 fatal 指出来。
//
// 关键约定（与生产实现对齐，别按直觉改）：
//   1. setFreq **不采样**：q0 --s1--> q2 而不是 q3（util 仍是占位 0）；
//   2. 表读不到时 ok 恒为 false：即使 /proc/stat 读成功，res 也不会被翻回 true；
//   3. scaling_cur_freq 回读失败会**把 ok 置 false**（这点比 §七 的表述更严，
//      用例 S008 显式钉住），但 curFreqKHz 保留旧值；
//   4. 失败不改变状态骨架——唯一例外是「收窄后为空」，它写整表并返回 false
//      （S010 ③ 专门盯这一支）。

#include "CPU_tests.h"
#include "cpu_stub.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace sched {
namespace test {
namespace cputest {

    namespace {

        // 单条断言的记录器：同时更新本用例的 total/fatal 与全局计数
        void record(bool ok, const char* expr, const char* file, int line, int& total,
                    int& fatal) {
            ++total;
            if (!ok) {
                ++fatal;
            }
            test::check(ok, expr, file, line);
        }

        // 用例末行统一格式，与 deviceFile 套件保持一致（ALL:x passed y fatal）
        int finish(const char* tag, int total, int fatal) {
            std::printf("ALL:%d passed %d fatal   [%s]\n", total, fatal, tag);
            return fatal;
        }

        // 终端显示宽度：ASCII 记 1 列，非 ASCII（中文/全角符号）记 2 列。
        // 直接按字节数补空格会因为 UTF-8 三字节字符而错位，输出看起来参差不齐。
        std::size_t displayWidth(const std::string& s) {
            std::size_t width = 0;
            for (std::size_t i = 0; i < s.size();) {
                const unsigned char c = static_cast<unsigned char>(s[i]);
                std::size_t len = 1;
                if ((c & 0x80) == 0) {
                    len = 1;
                } else if ((c & 0xE0) == 0xC0) {
                    len = 2;
                } else if ((c & 0xF0) == 0xE0) {
                    len = 3;
                } else {
                    len = 4;
                }
                width += (len == 1 ? 1 : 2);
                i += len;
            }
            return width;
        }

        // 左对齐补齐到 width 列（不够时只留 1 个空格，不截断）
        std::string padRight(const std::string& s, std::size_t width) {
            const std::size_t w = displayWidth(s);
            return s + std::string(w < width ? width - w : 1, ' ');
        }

        // 档位表的标准内容（乱序 + 重复，3 档），供夹取与回读断言共用
        const int kF1 = 1800000;
        const int kF2 = 2000000;
        const int kF3 = 2200000;

    } // namespace

// 单条断言：cond 为真记 passed，否则记 fatal 并由 test::check 打印 文件:行:表达式
#define STEP(desc, cond)                                                       \
    do {                                                                       \
        const bool ok_ = (cond);                                               \
        std::printf("  %s%s\n", padRight((desc), 52).c_str(),                  \
                    ok_ ? "passed" : "fatal");                                 \
        record(ok_, #cond, __FILE__, __LINE__, total, fatal);                  \
    } while (0)

// 把状态快照打出来（失败排查用，正常路径不打印）
#define DUMP_STATE(s)                                                          \
    std::printf("         T=%d B=%d util=%.6f curFreq=%d tableSize=%d\n",       \
                (s).tableLoaded ? 1 : 0, (s).hasBase ? 1 : 0, (s).util,        \
                (s).curFreqKHz, static_cast<int>((s).tableSize))

// ---------------------------------------------------------------------------
// S004-构造与初态测试
//
// 对应 §三「q0 由构造完成进入」与 §十 I4「构造不产生任何文件 I/O」。
// 现场故意摆成「全部节点就绪」：若构造函数偷读表，q0 立刻会变成 q2/q3。
// ---------------------------------------------------------------------------
int constructionTest() {
    int total = 0;
    int fatal = 0;

    const std::string dir = caseDir("s004");

    // 现场：四个节点齐备（表可读、cur 可读、governor 已 userspace、stat 可读）
    supplyTable(dir);
    supplyCurFreq(dir, kF1);
    supplyGovernorUser(dir);
    supplyStatFrame1(dir);

    // 加上还有 setspeed 与 proc_stat 两个文件：avail / cur / governor / proc_stat = 4
    const std::size_t filesBefore = countFiles(dir);

    CPUProbe cpu(dir, statPathOf(dir), 0, 0);

    const std::size_t filesAfter = countFiles(dir);
    const Snap s = snap(cpu);

    STEP("构造后停在 q0（T=0,B=0）", std::string(qname(s)) == "q0");
    STEP("freqTable_ 为空（构造未读表）", cpu.table().empty());
    STEP("hasPrevSample_ == false（无差分基准）", cpu.hasBase() == false);
    STEP("util == 0（占位值）", utilEq(cpu.util(), 0.0));
    STEP("curFreqKHz == 0（未回读）", cpu.curFreqKHz() == 0);

    // 四个构造实参原样注入（deviceFile 不提供 getter，走探针的只读口）
    STEP("freqPath_ 与实参一致", cpu.freqPath() == dir);
    STEP("statPath_ 与实参一致", cpu.statPath() == statPathOf(dir));
    STEP("freqMin_ == 0", cpu.freqMin() == 0);
    STEP("freqMax_ == 0", cpu.freqMax() == 0);

    // I4：构造前后文件数不变 —— 构造不写、也不新建任何节点
    STEP("I4 构造零 I/O：文件数不变", filesBefore == filesAfter);
    if (filesBefore != filesAfter) {
        std::printf("         构造前 = %d 个文件，构造后 = %d 个\n",
                    static_cast<int>(filesBefore), static_cast<int>(filesAfter));
    }

    // 空路径退化：节点路径拼不出来，读必失败，但不得崩、仍停在 q0
    CPUProbe ghost("", "", 0, 0);
    const ResultInfo r = ghost.refreshInfo();
    const Snap gs = snap(ghost);
    STEP("空路径构造后仍为 q0", std::string(qname(gs)) == "q0");
    STEP("空路径 refreshInfo 不崩且返回失败", r.ok == false);
    STEP("空路径不装载任何档位", ghost.table().empty());

    return finish("S004", total, fatal);
}

// ---------------------------------------------------------------------------
// S005-转移测试（q0 行）
//
// §六 表第 1 行：g_F0→q0、g_F1→q1、g_T0→q2、g_T1→q3、s0→q0、s1→q2、s2→q2。
// 七个符号各用一个**全新实例 + 全新现场**，互不污染。
// ---------------------------------------------------------------------------
int transitionQ0Test() {
    int total = 0;
    int fatal = 0;

    // --- g_F0：表不可读 + stat 不可读 → 自环 q0 ---------------------------
    {
        const std::string dir = caseDir("s005_f0");
        supplyCurFreq(dir, kF1);        // cur 可读，但不影响 (T,B)
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);   // 无 avail、无 proc_stat
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q0 --g_F0--> q0：状态不变", std::string(qname(s)) == "q0");
        STEP("q0 --g_F0--> q0：ok=false", r.ok == false);
        STEP("q0 --g_F0--> q0：reason=refreshInfoFalse", r.reason == Reason::refreshInfoFalse);
    }

    // --- g_F1：表不可读 + stat 可读 → q1（残态）---------------------------
    {
        const std::string dir = caseDir("s005_f1");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);                            // 有 stat、无 avail
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q0 --g_F1--> q1：落点为 q1", std::string(qname(s)) == "q1");
        STEP("q0 --g_F1--> q1：基准已建立", s.hasBase == true);
        STEP("q0 --g_F1--> q1：表仍为空", s.tableLoaded == false);
        STEP("q0 --g_F1--> q1：首帧 util 保持 0", utilEq(s.util, 0.0));
        STEP("q0 --g_F1--> q1：ok=false（表没读到）", r.ok == false);
        STEP("q0 --g_F1--> q1：reason=refreshInfoFalse",
             r.reason == Reason::refreshInfoFalse);
    }

    // --- g_T0：表可读 + stat 不可读 → q2（半就绪）-------------------------
    {
        const std::string dir = caseDir("s005_t0");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);                          // 有 avail、无 proc_stat
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q0 --g_T0--> q2：落点为 q2", std::string(qname(s)) == "q2");
        STEP("q0 --g_T0--> q2：表已载入", s.tableLoaded == true);
        STEP("q0 --g_T0--> q2：基准仍未建立", s.hasBase == false);
        STEP("q0 --g_T0--> q2：ok=false（stat 没读到）", r.ok == false);
    }

    // --- g_T1：表可读 + stat 可读 → q3（就绪）----------------------------
    {
        const std::string dir = caseDir("s005_t1");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q0 --g_T1--> q3：落点为 q3", std::string(qname(s)) == "q3");
        STEP("q0 --g_T1--> q3：ok=true", r.ok == true);
        STEP("q0 --g_T1--> q3：reason=none", r.reason == Reason::none);
        STEP("q0 --g_T1--> q3：首帧 util=0", utilEq(s.util, 0.0));
        STEP("q0 --g_T1--> q3：curFreq 已回读", s.curFreqKHz == kF1);
        STEP("q0 --g_T1--> q3：表为去重升序三档", cpu.table() == std::vector<int>({kF1, kF2, kF3}));
    }

    // --- s0：读表仍为空 → 3002，自环 q0 ----------------------------------
    {
        const std::string dir = caseDir("s005_s0");
        supplyGovernorUser(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);    // 无 avail
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("q0 --s0--> q0：状态不变", std::string(qname(s)) == "q0");
        STEP("q0 --s0--> q0：ok=false", r.ok == false);
        STEP("q0 --s0--> q0：reason=freqUnavailable(3002)",
             r.reason == Reason::freqUnavailable);
        STEP("q0 --s0--> q0：没写任何节点", !nodeExists(dir + "/" + kSpeed));
    }

    // --- s1：表可读 + 写成功 → q2（**不是** q3：setFreq 不采样）----------
    {
        const std::string dir = caseDir("s005_s1");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyGovernorUser(dir);
        supplyStatFrame1(dir);                             // stat 就位也不该被读
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("q0 --s1--> q2：落点为 q2", std::string(qname(s)) == "q2");
        STEP("q0 --s1--> q2：表已载入", s.tableLoaded == true);
        STEP("q0 --s1--> q2：仍未采样（B=0）", s.hasBase == false);
        STEP("q0 --s1--> q2：ok=true", r.ok == true);
        STEP("q0 --s1--> q2：util 未被本次调用改写", utilEq(s.util, 0.0));
        STEP("q0 --s1--> q2：写进节点的是目标值",
             FileService::read(dir + "/" + kSpeed) == std::to_string(kF2));
    }

    // --- s2：表可读、governor 写失败 → 3003，但表已装载 → q2 -------------
    {
        const std::string dir = caseDir("s005_s2");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        mkdirAs(dir + "/" + kGov);     // governor 做成目录：读空 → 写必失败
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("q0 --s2--> q2：落点为 q2（失败仍推进了 T）", std::string(qname(s)) == "q2");
        STEP("q0 --s2--> q2：ok=false", r.ok == false);
        STEP("q0 --s2--> q2：reason=writeFailed(3003)", r.reason == Reason::writeFailed);
        STEP("q0 --s2--> q2：governor 失败时不写频率", !nodeExists(dir + "/" + kSpeed));
    }

    return finish("S005", total, fatal);
}

// ---------------------------------------------------------------------------
// S006-转移测试（q1 行）
//
// §六 表第 2 行：g_F0→q1、g_F1→q1、g_T0→q3、g_T1→q3、s0→q1、s1→q3、s2→q3。
// q1 是「表读不到但已采样」的残态，进入方式固定为 q0 --g_F1-->。
// g_T* / s1 / s2 要求表可用，故执行前把 avail 节点「接回来」，模拟节点恢复。
// ---------------------------------------------------------------------------
int transitionQ1Test() {
    int total = 0;
    int fatal = 0;

    // 进入 q1 的统一手法：无 avail + stat 帧一 → 一次 refreshInfo
    const auto enterQ1 = [](CPUProbe& cpu) { cpu.refreshInfo(); };

    // --- g_F0：表仍不可读 + stat 也读不到 → q1 自环 ----------------------
    {
        const std::string dir = caseDir("s006_f0");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);
        const Snap before = snap(cpu);

        dropNode(statPathOf(dir));                          // 采样也失败
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q1 --g_F0--> q1：落点仍为 q1", std::string(qname(s)) == "q1");
        STEP("q1 --g_F0--> q1：基准不被撤销", s.hasBase == true);
        STEP("q1 --g_F0--> q1：util 保持上一拍", utilEq(s.util, before.util));
        STEP("q1 --g_F0--> q1：ok=false", r.ok == false);
    }

    // --- g_F1：表仍不可读 + stat 可读 → q1，且能算出差分 -----------------
    {
        const std::string dir = caseDir("s006_f1");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);

        supplyStatFrame2(dir);                              // 第二帧
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q1 --g_F1--> q1：落点仍为 q1", std::string(qname(s)) == "q1");
        STEP("q1 --g_F1--> q1：util = 1 - 100/200 = 0.5", utilEq(s.util, 0.5));
        STEP("q1 --g_F1--> q1：ok 仍为 false（表没读到）", r.ok == false);
    }

    // --- g_T0：表接回来 + stat 读不到 → q3 -------------------------------
    {
        const std::string dir = caseDir("s006_t0");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);

        supplyTable(dir);                                   // 节点恢复
        dropNode(statPathOf(dir));                          // 但采样失败
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q1 --g_T0--> q3：落点为 q3", std::string(qname(s)) == "q3");
        STEP("q1 --g_T0--> q3：表已载入", s.tableLoaded == true);
        STEP("q1 --g_T0--> q3：基准保持", s.hasBase == true);
        STEP("q1 --g_T0--> q3：ok=false（stat 失败）", r.ok == false);
    }

    // --- g_T1：表接回来 + stat 可读 → q3 --------------------------------
    {
        const std::string dir = caseDir("s006_t1");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);

        supplyTable(dir);
        supplyStatFrame2(dir);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("q1 --g_T1--> q3：落点为 q3", std::string(qname(s)) == "q3");
        STEP("q1 --g_T1--> q3：ok=true", r.ok == true);
        STEP("q1 --g_T1--> q3：util = 0.5", utilEq(s.util, 0.5));
    }

    // --- s0：表仍不可用 → 3002，q1 自环 --------------------------------
    {
        const std::string dir = caseDir("s006_s0");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);

        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("q1 --s0--> q1：落点仍为 q1", std::string(qname(s)) == "q1");
        STEP("q1 --s0--> q1：reason=freqUnavailable(3002)",
             r.reason == Reason::freqUnavailable);
    }

    // --- s1：表接回来 + 写成功 → q3 ------------------------------------
    {
        const std::string dir = caseDir("s006_s1");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);

        supplyTable(dir);
        supplyGovernorOther(dir);            // 顺便验证切 governor 这一支
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF3;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("q1 --s1--> q3：落点为 q3", std::string(qname(s)) == "q3");
        STEP("q1 --s1--> q3：ok=true", r.ok == true);
        STEP("q1 --s1--> q3：governor 被切成 userspace",
             FileService::read(dir + "/" + kGov).find("userspace") == 0);
        STEP("q1 --s1--> q3：写进节点的是目标值",
             FileService::read(dir + "/" + kSpeed) == std::to_string(kF3));
    }

    // --- s2：表接回来、setspeed 写失败 → 3003，q3 ----------------------
    {
        const std::string dir = caseDir("s006_s2");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        enterQ1(cpu);

        supplyTable(dir);
        supplyGovernorUser(dir);             // 跳过 governor 分支
        mkdirAs(dir + "/" + kSpeed);         // 写频率必失败
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF3;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("q1 --s2--> q3：落点为 q3", std::string(qname(s)) == "q3");
        STEP("q1 --s2--> q3：reason=writeFailed(3003)", r.reason == Reason::writeFailed);
    }

    return finish("S006", total, fatal);
}

// ---------------------------------------------------------------------------
// S007-转移测试（q2、q3 行）
//
// §六 表第 3、4 行。两个状态下 g_F* 与 s0 形式上不可发生（§9.2 部分性），
// 故每行只驱动可发生的 4 个符号；「不可发生」另由 S010 ① 从侧面证伪。
// q2 的进入方式用 q0 --s1-->（顺带再确认一次 setFreq 不采样），q3 用 q0 --g_T1-->。
// ---------------------------------------------------------------------------
int transitionQ23Test() {
    int total = 0;
    int fatal = 0;

    // 统一的 q2 现场：表 + cur + governor，用一次 setFreq 把对象推进去
    const auto enterQ2 = [](const std::string& dir) {
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyGovernorUser(dir);
        CPUProbe* cpu = new CPUProbe(dir, statPathOf(dir), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF1;
        cpu->setFreq(f);
        return cpu;
    };

    // 统一的 q3 现场：表 + cur + stat，用一次 refreshInfo 把对象推进去
    const auto enterQ3 = [](const std::string& dir) {
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe* cpu = new CPUProbe(dir, statPathOf(dir), 0, 0);
        cpu->refreshInfo();
        return cpu;
    };

    // --- q2 --g_T0--> q2 -------------------------------------------------
    {
        const std::string dir = caseDir("s007_q2_t0");
        std::unique_ptr<CPUProbe> cpu(enterQ2(dir));
        const Snap pre = snap(*cpu);

        dropNode(statPathOf(dir));
        const ResultInfo r = cpu->refreshInfo();
        const Snap s = snap(*cpu);
        STEP("q2 --g_T0--> q2：落点为 q2", std::string(qname(s)) == "q2");
        STEP("q2 --g_T0--> q2：util 保持入态值", utilEq(s.util, pre.util));
        STEP("q2 --g_T0--> q2：ok=false", r.ok == false);
    }

    // --- q2 --g_T1--> q3 -------------------------------------------------
    {
        const std::string dir = caseDir("s007_q2_t1");
        std::unique_ptr<CPUProbe> cpu(enterQ2(dir));

        supplyStatFrame1(dir);                              // 首帧
        const ResultInfo r = cpu->refreshInfo();
        const Snap s = snap(*cpu);
        STEP("q2 --g_T1--> q3：落点为 q3", std::string(qname(s)) == "q3");
        STEP("q2 --g_T1--> q3：首帧 util=0", utilEq(s.util, 0.0));
        STEP("q2 --g_T1--> q3：ok=true", r.ok == true);
    }

    // --- q2 --s1--> q2 ---------------------------------------------------
    {
        const std::string dir = caseDir("s007_q2_s1");
        std::unique_ptr<CPUProbe> cpu(enterQ2(dir));

        Freq f;
        f.device = "cpu";
        f.freqKHz = kF3;
        const ResultInfo r = cpu->setFreq(f);
        const Snap s = snap(*cpu);
        STEP("q2 --s1--> q2：落点仍为 q2", std::string(qname(s)) == "q2");
        STEP("q2 --s1--> q2：ok=true", r.ok == true);
    }

    // --- q2 --s2--> q2 ---------------------------------------------------
    {
        const std::string dir = caseDir("s007_q2_s2");
        std::unique_ptr<CPUProbe> cpu(enterQ2(dir));

        supplyGovernorUser(dir);
        mkdirAs(dir + "/" + kSpeed);                        // 写频率失败
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF3;
        const ResultInfo r = cpu->setFreq(f);
        const Snap s = snap(*cpu);
        STEP("q2 --s2--> q2：落点仍为 q2", std::string(qname(s)) == "q2");
        STEP("q2 --s2--> q2：reason=writeFailed(3003)", r.reason == Reason::writeFailed);
    }

    // --- q3 --g_T0--> q3 -------------------------------------------------
    {
        const std::string dir = caseDir("s007_q3_t0");
        std::unique_ptr<CPUProbe> cpu(enterQ3(dir));
        const Snap pre = snap(*cpu);

        dropNode(statPathOf(dir));
        const ResultInfo r = cpu->refreshInfo();
        const Snap s = snap(*cpu);
        STEP("q3 --g_T0--> q3：落点仍为 q3", std::string(qname(s)) == "q3");
        STEP("q3 --g_T0--> q3：util 保持", utilEq(s.util, pre.util));
        STEP("q3 --g_T0--> q3：ok=false", r.ok == false);
    }

    // --- q3 --g_T1--> q3 -------------------------------------------------
    {
        const std::string dir = caseDir("s007_q3_t1");
        std::unique_ptr<CPUProbe> cpu(enterQ3(dir));

        supplyStatFrame2(dir);                              // 第二帧
        const ResultInfo r = cpu->refreshInfo();
        const Snap s = snap(*cpu);
        STEP("q3 --g_T1--> q3：落点仍为 q3", std::string(qname(s)) == "q3");
        STEP("q3 --g_T1--> q3：util = 0.5", utilEq(s.util, 0.5));
        STEP("q3 --g_T1--> q3：ok=true", r.ok == true);
    }

    // --- q3 --s1--> q3 ---------------------------------------------------
    {
        const std::string dir = caseDir("s007_q3_s1");
        std::unique_ptr<CPUProbe> cpu(enterQ3(dir));

        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu->setFreq(f);
        const Snap s = snap(*cpu);
        STEP("q3 --s1--> q3：落点仍为 q3", std::string(qname(s)) == "q3");
        STEP("q3 --s1--> q3：ok=true", r.ok == true);
    }

    // --- q3 --s2--> q3 ---------------------------------------------------
    {
        const std::string dir = caseDir("s007_q3_s2");
        std::unique_ptr<CPUProbe> cpu(enterQ3(dir));

        supplyGovernorUser(dir);
        mkdirAs(dir + "/" + kSpeed);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu->setFreq(f);
        const Snap s = snap(*cpu);
        STEP("q3 --s2--> q3：落点仍为 q3", std::string(qname(s)) == "q3");
        STEP("q3 --s2--> q3：reason=writeFailed(3003)", r.reason == Reason::writeFailed);
    }

    return finish("S007", total, fatal);
}

// ---------------------------------------------------------------------------
// S008-输出函数测试
//
// §七 λ 表逐格核对：同一 (状态,符号) 的输出四列。除表内条目外，另加两条
// 实现口径：D-32（回读不与目标比对）与「目标越界 → 夹取最近档位」。
// ---------------------------------------------------------------------------
int outputTest() {
    int total = 0;
    int fatal = 0;

    // --- g_F0：表读不到、stat 也读不到：ok=false，util 不变 ---------------
    {
        const std::string dir = caseDir("s008_f0");
        supplyCurFreq(dir, kF1);                 // cur 可读 → 允许刷新 curFreq
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();                        // 建立基准，util=0
        supplyStatFrame2(dir);
        cpu.refreshInfo();                        // util=0.5
        const Snap pre = snap(cpu);

        dropNode(statPathOf(dir));
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("λ(g_F0)：ok=false", r.ok == false);
        STEP("λ(g_F0)：reason=refreshInfoFalse", r.reason == Reason::refreshInfoFalse);
        STEP("λ(g_F0)：util 不被改写", utilEq(s.util, pre.util));
        STEP("λ(g_F0)：cur_freq 可读 → curFreq 照常刷新", s.curFreqKHz == kF1);
    }

    // --- g_F1：表读不到、stat 可读：ok 仍为 false（易踩点）---------------
    {
        const std::string dir = caseDir("s008_f1");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        const ResultInfo r1 = cpu.refreshInfo();  // 首帧
        STEP("λ(g_F1)：首帧 util=0（占位）", utilEq(cpu.util(), 0.0));

        supplyStatFrame2(dir);
        const ResultInfo r2 = cpu.refreshInfo();  // 第二帧
        STEP("λ(g_F1)：第二帧 util=0.5", utilEq(cpu.util(), 0.5));
        STEP("λ(g_F1)：首帧 ok=false", r1.ok == false);
        STEP("λ(g_F1)：第二帧 ok 仍为 false（表没读到就不翻真）", r2.ok == false);
        STEP("λ(g_F1)：reason=refreshInfoFalse", r2.reason == Reason::refreshInfoFalse);
    }

    // --- g_T0：表可读、stat 读不到：ok=false，util 保留 ------------------
    {
        const std::string dir = caseDir("s008_t0");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();
        supplyStatFrame2(dir);
        cpu.refreshInfo();                        // util=0.5，q3
        const Snap pre = snap(cpu);

        dropNode(statPathOf(dir));
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("λ(g_T0)：ok=false", r.ok == false);
        STEP("λ(g_T0)：reason=refreshInfoFalse", r.reason == Reason::refreshInfoFalse);
        STEP("λ(g_T0)：util 保留上一拍的 0.5", utilEq(s.util, 0.5));
        STEP("λ(g_T0)：util 未被清零（不是丢一帧就打 0）", utilEq(s.util, pre.util));
    }

    // --- g_T1：全绿：ok=true，util 更新，curFreq 刷新 --------------------
    {
        const std::string dir = caseDir("s008_t1");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();

        supplyStatFrame2(dir);
        supplyCurFreq(dir, kF2);                  // 频率也变了
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("λ(g_T1)：ok=true", r.ok == true);
        STEP("λ(g_T1)：reason=none", r.reason == Reason::none);
        STEP("λ(g_T1)：util=0.5", utilEq(s.util, 0.5));
        STEP("λ(g_T1)：curFreq 刷新为节点值", s.curFreqKHz == kF2);
    }

    // --- g_T1 但 cur_freq 读不到：ok 也被置 false（实现比 §七 更严）------
    {
        const std::string dir = caseDir("s008_t1_nocur");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();

        supplyStatFrame2(dir);
        dropNode(dir + "/" + kCur);               // 回读失败
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("λ(g_T1, 无 cur)：ok=false（回读失败也压 ok）", r.ok == false);
        STEP("λ(g_T1, 无 cur)：reason=refreshInfoFalse",
             r.reason == Reason::refreshInfoFalse);
        STEP("λ(g_T1, 无 cur)：util 仍按 stat 算出来", utilEq(s.util, 0.5));
        STEP("λ(g_T1, 无 cur)：curFreq 保留旧值", s.curFreqKHz == kF1);
    }

    // --- s0：3002，不改 util / curFreq ---------------------------------
    {
        const std::string dir = caseDir("s008_s0");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();
        supplyStatFrame2(dir);
        cpu.refreshInfo();
        const Snap pre = snap(cpu);

        Freq f;
        f.device = "cpu";
        f.freqKHz = kF1;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("λ(s0)：ok=false", r.ok == false);
        STEP("λ(s0)：reason=freqUnavailable(3002)", r.reason == Reason::freqUnavailable);
        STEP("λ(s0)：util 不变", utilEq(s.util, pre.util));
        STEP("λ(s0)：curFreq 不变", s.curFreqKHz == pre.curFreqKHz);
    }

    // --- s1 与 D-32：写的和读回的不一致，也判成功 -----------------------
    {
        const std::string dir = caseDir("s008_s1_d32");
        supplyTable(dir);
        supplyGovernorUser(dir);
        supplyCurFreq(dir, kF3);                  // 节点始终报 2200000
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);

        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;                          // 想写 2000000
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("D-32：写入值为目标 2000000",
             FileService::read(dir + "/" + kSpeed) == std::to_string(kF2));
        STEP("D-32：ok 只取写入结果 → true", r.ok == true);
        STEP("D-32：curFreq 取回读值 2200000（不比对、不报错）", s.curFreqKHz == kF3);
    }

    // --- s1 的夹取：目标不在表内 → 最近合法档位 -------------------------
    {
        const std::string dir = caseDir("s008_clamp");
        supplyTable(dir);                         // 表 = {1800000, 2000000, 2200000}
        supplyGovernorUser(dir);
        supplyCurFreq(dir, kF1);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);

        const int targets[3] = {1000000, 1900000, 2400000};
        const int wants[3] = {kF1, kF1, kF3};     // 下越界→最低档；1900000 并列取小；上越界→最高档
        const char* notes[3] = {"低于最低档 → 1800000", "并列取较小者 → 1800000",
                                "高于最高档 → 2200000"};
        for (int i = 0; i < 3; ++i) {
            Freq f;
            f.device = "cpu";
            f.freqKHz = targets[i];
            const ResultInfo r = cpu.setFreq(f);
            const std::string got = FileService::read(dir + "/" + kSpeed);
            std::printf("  clamp %s\n", notes[i]);
            STEP("    夹取后写入值正确", got == std::to_string(wants[i]));
            STEP("    越界夹取不算失败（ok=true）", r.ok == true);
        }
    }

    return finish("S008", total, fatal);
}

// ---------------------------------------------------------------------------
// S009-不变式测试
//
// I1（基准快照只来自成功读）、§9.5（记忆单调：T 与 B 只增不减）、
// I3'（curFreqKHz 的三个来源）。**注意 I3 的原始表述不成立**——见最后一段。
// ---------------------------------------------------------------------------
int invariantTest() {
    int total = 0;
    int fatal = 0;

    // --- I1：prev* 必须是某次成功 stat 读的快照 -------------------------
    {
        const std::string dir = caseDir("s009_i1");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);                    // total=1000 idle=800
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();

        STEP("I1：帧一后 prevTotal=1000", cpu.prevTotal() == 1000u);
        STEP("I1：帧一后 prevIdle=800", cpu.prevIdle() == 800u);

        supplyStatFrame2(dir);                    // total=1200 idle=900
        cpu.refreshInfo();
        STEP("I1：帧二后 prevTotal=1200", cpu.prevTotal() == 1200u);
        STEP("I1：帧二后 prevIdle=900", cpu.prevIdle() == 900u);

        dropNode(statPathOf(dir));                // 读失败
        cpu.refreshInfo();
        STEP("I1：读失败时 prev 不被覆盖（total）", cpu.prevTotal() == 1200u);
        STEP("I1：读失败时 prev 不被覆盖（idle）", cpu.prevIdle() == 900u);

        // 内容非法：字段不足 4 个
        put(statPathOf(dir), "cpu 1 2\n");
        cpu.refreshInfo();
        STEP("I1：字段不足时 prev 不被覆盖", cpu.prevTotal() == 1200u);

        // 首行不是 cpu 汇总行
        put(statPathOf(dir), "cpu0 1 1 1 1 1 1 1\n");
        cpu.refreshInfo();
        STEP("I1：首行不是 cpu 行时 prev 不被覆盖", cpu.prevTotal() == 1200u);
    }

    // --- §9.5：表一旦载入不回退 ---------------------------------------
    {
        const std::string dir = caseDir("s009_mono_table");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();
        const std::size_t n0 = cpu.table().size();

        dropNode(dir + "/" + kAvail);             // 节点掉线
        cpu.refreshInfo();
        STEP("§9.5：表节点掉线后表不丢", cpu.table().size() == n0);

        put(dir + "/" + kAvail, "");              // 节点在但内容空
        cpu.refreshInfo();
        STEP("§9.5：节点清空后表不丢（非空时压根不重读）", cpu.table().size() == n0);
        STEP("§9.5：表内容未被改写", cpu.table() == std::vector<int>({kF1, kF2, kF3}));

        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r = cpu.setFreq(f);
        STEP("§9.5：表还在 → 调频不因节点清空而回 3002", r.ok == true);
    }

    // --- §9.5：基准一旦建立不撤销 -------------------------------------
    {
        const std::string dir = caseDir("s009_mono_base");
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();
        STEP("§9.5：首次采样后 B=1", cpu.hasBase() == true);

        dropNode(statPathOf(dir));
        cpu.refreshInfo();
        STEP("§9.5：stat 掉线后 B 仍为 1", cpu.hasBase() == true);

        dropNode(dir + "/" + kCur);
        cpu.refreshInfo();
        STEP("§9.5：cur_freq 掉线后 B 仍为 1", cpu.hasBase() == true);

        supplyTable(dir);                         // 表来了
        cpu.refreshInfo();
        STEP("§9.5：任意失败组合后仍停在 q3 侧", std::string(qname(snap(cpu))) == "q3");
    }

    // --- I3 反例：curFreqKHz 可以不在档位表内 -------------------------
    // 《分析》§十 I3 写的是「curFreqKHz ∈ freqTable_ ∪ {0}」。实测不成立：
    // 实现直接照抄 scaling_cur_freq 的回读值，不做表内校验（CPU.cpp refreshInfo 末段）。
    // 这不是缺陷——中间档 / 降频 / 热控都会让节点值落在档位表之外。
    // 故本套件把 I3 弱化为 I3'：curFreqKHz ∈ {回读值, 写入目标值, 初值 0}。
    {
        const std::string dir = caseDir("s009_i3");
        supplyTable(dir);                         // 表 = {1800000, 2000000, 2200000}
        supplyCurFreq(dir, 1700000);              // 节点报一个表外的值
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();
        const bool inTable =
            std::find(cpu.table().begin(), cpu.table().end(), 1700000) != cpu.table().end();
        STEP("I3 反例：节点值 1700000 不在表内", inTable == false);
        STEP("I3 反例：curFreqKHz 仍照抄节点值（I3 原表述不成立）",
             cpu.curFreqKHz() == 1700000);
        STEP("I3'：curFreqKHz 来自回读值", cpu.curFreqKHz() == 1700000);
    }

    return finish("S009", total, fatal);
}

// ---------------------------------------------------------------------------
// S010-部分性与不可达测试
//
// ① q2/q3 上 g_F* 不可发生：把表节点头掉，refreshInfo 仍返回 ok —— 证明它没去读表；
// ② 不存在「T 由非空变空」的转移；
// ③ §十一 的例外分支：收窄后为空 → **写整表却返回 false**（失败改变了状态）。
// ---------------------------------------------------------------------------
int partialTest() {
    int total = 0;
    int fatal = 0;

    // --- ① q3 上不读表 ------------------------------------------------
    {
        const std::string dir = caseDir("s010_q3_noread");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        cpu.refreshInfo();
        STEP("① 入态为 q3", std::string(qname(snap(cpu))) == "q3");

        dropNode(dir + "/" + kAvail);             // 表节点消失
        supplyStatFrame2(dir);
        const ResultInfo r = cpu.refreshInfo();
        STEP("① q3 上 g_T1 仍 ok=true（没去读表）", r.ok == true);
        STEP("① 表内容不受影响", cpu.table() == std::vector<int>({kF1, kF2, kF3}));
    }

    // --- ① q2 上不读表 ------------------------------------------------
    {
        const std::string dir = caseDir("s010_q2_noread");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyGovernorUser(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF1;
        cpu.setFreq(f);
        STEP("① 入态为 q2", std::string(qname(snap(cpu))) == "q2");

        dropNode(dir + "/" + kAvail);
        supplyStatFrame1(dir);
        const ResultInfo r = cpu.refreshInfo();
        STEP("① q2 上 g_T1 仍 ok=true（没去读表）", r.ok == true);
    }

    // --- ② 表不会由非空变空（不存在这样的转移）------------------------
    {
        const std::string dir = caseDir("s010_no_downgrade");
        supplyTable(dir);
        supplyCurFreq(dir, kF1);
        supplyGovernorUser(dir);
        CPUProbe cpu(dir, statPathOf(dir), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        cpu.setFreq(f);

        const Snap before = snap(cpu);
        put(dir + "/" + kAvail, "0\n");           // 节点内容变成非法
        cpu.refreshInfo();
        const Snap after = snap(cpu);
        STEP("② T 不倒退（非空仍非空）", after.tableLoaded == true);
        STEP("② 状态名不变", std::string(qname(after)) == std::string(qname(before)));
        STEP("② 档位数量不变", after.tableSize == before.tableSize);
    }

    // --- ③ 收窄后为空：写整表 + 返回 false（§十一 特别提醒）----------
    {
        const std::string dir = caseDir("s010_narrow_empty");
        supplyTable(dir);                         // 1800000 / 2000000 / 2200000
        supplyCurFreq(dir, kF1);
        supplyStatFrame1(dir);
        // 收窄区间把三档全部排除在外
        CPUProbe cpu(dir, statPathOf(dir), 3000000, 4000000);
        const Snap before = snap(cpu);
        STEP("③ 入态为 q0", std::string(qname(before)) == "q0");

        const ResultInfo r = cpu.refreshInfo();
        const Snap after = snap(cpu);
        STEP("③ 收窄为空 → 返回 false（ok=false）", r.ok == false);
        STEP("③ 但整表被写进 freqTable_（失败却改了状态）", after.tableLoaded == true);
        STEP("③ 落点为 q3（表非空 + 采样成功）", std::string(qname(after)) == "q3");
        STEP("③ 表内容是未收窄的整表", cpu.table() == std::vector<int>({kF1, kF2, kF3}));
    }

    return finish("S010", total, fatal);
}

// ---------------------------------------------------------------------------
// S011-最小性区分串测试
//
// §9.4：六对状态各有一条区分串。这里按表逐对实际驱动，断言「同一输入串下
// 输出不同」—— Mealy 机的区分看的是输出序列，不是落点。
// 探针另用 CPUInfo 出参确认「外部可见量」也确实不同，而不只是内部字段不同。
// ---------------------------------------------------------------------------
int distinguishTest() {
    int total = 0;
    int fatal = 0;

    // q0 vs q1：区分串 g_T1。q0 首帧 util=0；q1 已有一帧基准 → util=0.5
    {
        const std::string d0 = caseDir("s011_q0");
        supplyTable(d0);
        supplyCurFreq(d0, kF1);
        supplyStatFrame1(d0);                     // 只有一帧 → 首帧占位
        CPUProbe q0(d0, statPathOf(d0), 0, 0);
        CPUInfo out0;
        q0.getCPUInfo(out0);

        const std::string d1 = caseDir("s011_q1");
        supplyCurFreq(d1, kF1);
        supplyStatFrame1(d1);
        CPUProbe q1(d1, statPathOf(d1), 0, 0);
        q1.refreshInfo();                         // 送到 q1，基准已建立
        supplyTable(d1);
        supplyStatFrame2(d1);
        CPUInfo out1;
        q1.getCPUInfo(out1);

        STEP("q0/u 上 g_T1 输出 util：0 vs 0.5 → 可区分",
             utilEq(out0.util, 0.0) && utilEq(out1.util, 0.5));
    }

    // q0 vs q2：区分串 s0。q0（表不可用）回 3002；q2（表已载入）照常执行
    {
        const std::string d0 = caseDir("s011_q0_s0");
        supplyGovernorUser(d0);
        CPUProbe q0(d0, statPathOf(d0), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r0 = q0.setFreq(f);

        const std::string d2 = caseDir("s011_q2_s0");
        supplyTable(d2);
        supplyCurFreq(d2, kF1);
        supplyGovernorUser(d2);
        CPUProbe q2(d2, statPathOf(d2), 0, 0);
        const ResultInfo warm = q2.setFreq(f);    // 先推进到 q2
        const ResultInfo r2 = q2.setFreq(f);      // 再施加同一个 s0

        STEP("q0 vs q2 上 s0：一个 3002 一个成功 → 可区分",
             r0.reason == Reason::freqUnavailable && r2.ok == true);
        (void)warm;
    }

    // q0 vs q3：同上（q3 由一次全绿采样建立）
    {
        const std::string d0 = caseDir("s011_q0_vs_q3");
        supplyGovernorUser(d0);
        CPUProbe q0(d0, statPathOf(d0), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r0 = q0.setFreq(f);

        const std::string d3 = caseDir("s011_q3_s0");
        supplyTable(d3);
        supplyCurFreq(d3, kF1);
        supplyGovernorUser(d3);
        supplyStatFrame1(d3);
        CPUProbe q3(d3, statPathOf(d3), 0, 0);
        q3.refreshInfo();
        const ResultInfo r3 = q3.setFreq(f);

        STEP("q0 vs q3 上 s0：3002 vs 成功 → 可区分",
             r0.reason == Reason::freqUnavailable && r3.ok == true);
    }

    // q1 vs q2：区分串 s0。q1 表不可用 → 3002；q2 表已载入 → 成功
    {
        const std::string d1 = caseDir("s011_q1_s0");
        supplyStatFrame1(d1);
        CPUProbe q1(d1, statPathOf(d1), 0, 0);
        q1.refreshInfo();
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r1 = q1.setFreq(f);

        const std::string d2 = caseDir("s011_q1_vs_q2");
        supplyTable(d2);
        supplyCurFreq(d2, kF1);
        supplyGovernorUser(d2);
        CPUProbe q2(d2, statPathOf(d2), 0, 0);
        q2.setFreq(f);
        const ResultInfo r2 = q2.setFreq(f);

        STEP("q1 vs q2 上 s0：3002 vs 成功 → 可区分",
             r1.reason == Reason::freqUnavailable && r2.ok == true);
    }

    // q1 vs q3：同上
    {
        const std::string d1 = caseDir("s011_q1b_s0");
        supplyStatFrame1(d1);
        CPUProbe q1(d1, statPathOf(d1), 0, 0);
        q1.refreshInfo();
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF2;
        const ResultInfo r1 = q1.setFreq(f);

        const std::string d3 = caseDir("s011_q3b_s0");
        supplyTable(d3);
        supplyCurFreq(d3, kF1);
        supplyGovernorUser(d3);
        supplyStatFrame1(d3);
        CPUProbe q3(d3, statPathOf(d3), 0, 0);
        q3.refreshInfo();
        const ResultInfo r3 = q3.setFreq(f);

        STEP("q1 vs q3 上 s0：3002 vs 成功 → 可区分",
             r1.reason == Reason::freqUnavailable && r3.ok == true);
    }

    // q2 vs q3：区分串 g_T1。q2 首帧 util=0；q3 有基准 → util=0.5
    {
        const std::string d2 = caseDir("s011_q2_t1");
        supplyTable(d2);
        supplyCurFreq(d2, kF1);
        supplyGovernorUser(d2);
        CPUProbe q2(d2, statPathOf(d2), 0, 0);
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF1;
        q2.setFreq(f);                            // → q2
        supplyStatFrame1(d2);
        CPUInfo out2;
        q2.getCPUInfo(out2);                      // 首帧 → util 0

        const std::string d3 = caseDir("s011_q3_t1");
        supplyTable(d3);
        supplyCurFreq(d3, kF1);
        supplyStatFrame1(d3);
        CPUProbe q3(d3, statPathOf(d3), 0, 0);
        q3.refreshInfo();                         // → q3
        supplyStatFrame2(d3);
        CPUInfo out3;
        q3.getCPUInfo(out3);

        STEP("q2 vs q3 上 g_T1：util 0 vs 0.5 → 可区分",
             utilEq(out2.util, 0.0) && utilEq(out3.util, 0.5));
    }

    return finish("S011", total, fatal);
}

// ---------------------------------------------------------------------------
// S012-端到端场景测试
//
// 一条贴近真实运行的序列，把前面单点断言串成「一次设备生命周期」：
//   冷启动（表未就绪）→ 两拍采样 → 表上线 → 调频（夹取 + 切 governor）→
//   频率节点掉线 → 节点恢复 → 降频收尾。
// 每一步都断言状态、ok 与关键输出，答辩演示时可直接以此作为运行样例。
// ---------------------------------------------------------------------------
int scenarioTest() {
    int total = 0;
    int fatal = 0;

    const std::string dir = caseDir("s012");
    supplyCurFreq(dir, kF1);
    supplyGovernorOther(dir);                     // 现场默认 performance
    supplyStatFrame1(dir);
    // 注意：此刻 avail 节点尚未出现（cpufreq 驱动还没注册）

    CPUProbe cpu(dir, statPathOf(dir), 0, 0);

    // 第 1 步：冷启动首拍 —— 表读不到、采样成功 → q1，util 占位 0
    {
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("[1] 冷启动首拍落到 q1", std::string(qname(s)) == "q1");
        STEP("[1] 首帧 util=0", utilEq(s.util, 0.0));
        STEP("[1] ok=false（表还没就绪）", r.ok == false);
    }

    // 第 2 步：第二拍 —— 仍 q1，但差分生效
    {
        supplyStatFrame2(dir);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("[2] 第二拍仍为 q1", std::string(qname(s)) == "q1");
        STEP("[2] util=0.5", utilEq(s.util, 0.5));
        STEP("[2] ok 仍为 false", r.ok == false);
    }

    // 第 3 步：频率节点上线，第一次调频 —— 夹取 + 切 governor → q3
    {
        supplyTable(dir);
        Freq f;
        f.device = "cpu";
        f.freqKHz = 1900000;                      // 表内没有 → 夹到 1800000
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("[3] 调频后落到 q3", std::string(qname(s)) == "q3");
        STEP("[3] ok=true", r.ok == true);
        STEP("[3] 夹取到 1800000",
             FileService::read(dir + "/" + kSpeed) == std::to_string(kF1));
        STEP("[3] governor 由 performance 切到 userspace",
             FileService::read(dir + "/" + kGov).find("userspace") == 0);
        STEP("[3] util 不被调频改写", utilEq(s.util, 0.5));
    }

    // 第 4 步：稳态采样 —— 仍在 q3，差分继续
    {
        supplyStat(dir, 200, 0, 200, 1000);       // total=1400 idle=1000
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("[4] 稳态仍为 q3", std::string(qname(s)) == "q3");
        STEP("[4] ok=true", r.ok == true);
        STEP("[4] util 按新两帧算（1-100/200=0.5）", utilEq(s.util, 0.5));
    }

    // 第 5 步：频率节点掉线 —— 表与 curFreq 都保住，只改输出
    {
        const Snap pre = snap(cpu);
        dropNode(dir + "/" + kAvail);
        dropNode(dir + "/" + kCur);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("[5] 掉线后状态仍为 q3（不回退）", std::string(qname(s)) == "q3");
        STEP("[5] 表仍在", s.tableLoaded == true);
        STEP("[5] curFreq 保留旧值", s.curFreqKHz == pre.curFreqKHz);
        STEP("[5] ok=false（cur_freq 读不到）", r.ok == false);
    }

    // 第 6 步：节点恢复 —— 回读刷新，仍 q3
    {
        supplyCurFreq(dir, kF2);
        supplyTable(dir);
        const ResultInfo r = cpu.refreshInfo();
        const Snap s = snap(cpu);
        STEP("[6] 恢复后仍为 q3", std::string(qname(s)) == "q3");
        STEP("[6] curFreq 刷新为 2000000", s.curFreqKHz == kF2);
        STEP("[6] ok=true", r.ok == true);
    }

    // 第 7 步：降频收尾 —— 成功且不核对回读
    {
        Freq f;
        f.device = "cpu";
        f.freqKHz = kF1;
        const ResultInfo r = cpu.setFreq(f);
        const Snap s = snap(cpu);
        STEP("[7] 降频成功", r.ok == true);
        STEP("[7] 仍为 q3", std::string(qname(s)) == "q3");
        STEP("[7] 节点写入 1800000",
             FileService::read(dir + "/" + kSpeed) == std::to_string(kF1));
    }

    return finish("S012", total, fatal);
}

#undef STEP
#undef DUMP_STATE

} // namespace cputest
} // namespace test
} // namespace sched
