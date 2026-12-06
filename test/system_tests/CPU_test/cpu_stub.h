// SPDX-License-Identifier: MIT
// CPU 单元测试 · 桩模块（header-only）
//
// 本文件只放**测试替身与夹具**，不含任何用例、不持任何被测对象实例：
//
//   1. CPUProbe —— 被测对象 sched::CPU 的派生白盒探针。把三层基类中的
//      protected 状态（deviceFile::freqTable_ / openEulerCPUFile::hasPrevSample_、
//      prevTotal_、prevIdle_）提升为只读访问；cpuInfo_ 在 CPU 里是 private，
//      故本文件在**包含 CPU.h 之前**把 private 临时展开为 public（见下方宏段），
//      用完立刻 #undef，不外泄到任何其他翻译单元。
//      —— 只加读口，不改任何生产代码、不加测试钩子、不重写被测方法。
//
//   2. 伪 sysfs 夹具 —— cpufreq 的四个节点（scaling_available_frequencies /
//      scaling_cur_freq / scaling_governor / scaling_setspeed）与 /proc/stat
//      全由用例按需摆放。CPU 只把「构造期拿到的目录 + 固定文件名」拼给
//      FileService，故**换目录即换整台设备**，不需要 mock 框架。
//
//      「节点故障」的三档制造方式（跨 Linux / Windows / root 容器都成立）：
//        · 读失败      —— 不建文件，或建成**同名目录**（open 只读后 read 必失败）；
//        · 写失败      —— 建成**同名目录**（open 可写必失败，root 也写不进目录）；
//        · 内容非法    —— 建文件但不给数字（解析器返回空表 / parseInt 返回 false）。
//      不用 chmod 制造只读：root 下只读位拦不住写入，用例会假通过。
//
//   3. 状态快照 —— snap() 把「(T,B) + 两个输出量」压成一个值，qname() 直接
//      映射到自动机状态名 q0/q1/q2/q3，用例里写 CHECK(qname(snap(c)) == "q3")
//      即可，纸上转移表与代码逐格对齐。
//
// 桩模块无 .cpp：探针是类、夹具是短 inline 函数，全部随包含它的编译单元展开。

#ifndef SCHED_TEST_CPU_STUB_H
#define SCHED_TEST_CPU_STUB_H

// --- 标准库与项目头**先全部包含**，让 include guard 生效 -------------------
// 之后展开 private/protected 时，这些头不会二次解析，标准库的访问说明符
// 因此不会被本文件改动。
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/include/FileService.h"
#include "common/include/FreqUtil.h"
#include "common/include/SchedDefs.h"
#include "common/include/SchedTypes.h"
#include "system/include/CPUFile.h"
#include "system/include/deviceFile.h"
#include "test/test_util.h"

// --- 只为读到 CPU::cpuInfo_（private）：在首次包含 CPU.h 前临时展开 --------
// 作用域仅到 #undef 为止；CPU.h 内部包含的 CPUFile.h / deviceFile.h 已含过，
// guard 命中直接跳过，故它们的 protected 段保持原样（freqTable_ 仍靠派生类提升）。
#define private public
#include "system/include/CPU.h"
#undef private

namespace sched {
namespace test {
namespace cputest {

    namespace fs = std::filesystem;
    using Ints = std::vector<int>;

    // 伪设备根目录；每个用例一个子目录，跑测试时 cwd = test/system_tests
    inline const std::string kRoot = "build/test_fake_cpu";

    // cpufreq 节点名（D-17：与 deviceFile 内部拼法一致，写错会静默读不到，
    // 故集中在此一处，用例一律引用常量）
    inline const char* const kAvail = "scaling_available_frequencies";
    inline const char* const kCur = "scaling_cur_freq";
    inline const char* const kGov = "scaling_governor";
    inline const char* const kSpeed = "scaling_setspeed";

    // -----------------------------------------------------------------------
    // 白盒探针
    // -----------------------------------------------------------------------
    class CPUProbe : public sched::CPU {
    public:
        using sched::CPU::CPU; // 继承构造：四个参数与生产构造完全一致

        // deviceFile 侧（protected）
        const Ints& table() const { return freqTable_; }
        const std::string& freqPath() const { return freqPath_; }
        const std::string& statPath() const { return statPath_; }
        int freqMin() const { return freqMin_; }
        int freqMax() const { return freqMax_; }

        // openEulerCPUFile 侧（protected）
        bool hasBase() const { return hasPrevSample_; }
        std::uint64_t prevTotal() const { return prevTotal_; }
        std::uint64_t prevIdle() const { return prevIdle_; }

        // CPU 侧（private，靠上方宏段展开）
        double util() const { return cpuInfo_.util; }
        int curFreqKHz() const { return cpuInfo_.curFreqKHz; }
    };

    // 自动机状态快照：(T, B) 决定状态名，util / curFreqKHz 是 λ 的输出位
    struct Snap {
        bool tableLoaded = false; // T ≜ !freqTable_.empty()
        bool hasBase = false;     // B ≜ hasPrevSample_
        double util = 0.0;
        int curFreqKHz = 0;
        std::uint64_t prevTotal = 0;
        std::uint64_t prevIdle = 0;
        std::size_t tableSize = 0;
    };

    inline Snap snap(const CPUProbe& cpu) {
        Snap s;
        s.tableLoaded = !cpu.table().empty();
        s.hasBase = cpu.hasBase();
        s.util = cpu.util();
        s.curFreqKHz = cpu.curFreqKHz();
        s.prevTotal = cpu.prevTotal();
        s.prevIdle = cpu.prevIdle();
        s.tableSize = cpu.table().size();
        return s;
    }

    // (T,B) → 状态名；与《CPU 有限状态自动机分析》§三 一一对应
    inline const char* qname(const Snap& s) {
        if (!s.tableLoaded) {
            return s.hasBase ? "q1" : "q0";
        }
        return s.hasBase ? "q3" : "q2";
    }

    // -----------------------------------------------------------------------
    // 夹具：伪 sysfs
    // -----------------------------------------------------------------------

    // 每个用例独立目录，先清后建，避免上一轮残留污染
    inline std::string caseDir(const std::string& name) {
        const std::string dir = kRoot + "/" + name;
        fs::remove_all(dir);
        fs::create_directories(dir);
        return dir;
    }

    // 写一个伪设备节点（父目录已由 caseDir 建好）
    inline void put(const std::string& path, const std::string& text) {
        FileService::write(path, text);
    }

    // 把节点做成**同名目录**：读必失败、写必失败，且 root 也写不进去
    inline void mkdirAs(const std::string& path) {
        fs::remove_all(path);
        fs::create_directories(path);
    }

    // 让节点「消失」（内核节点被卸载 / 权限变化 / 设备掉线）
    inline void dropNode(const std::string& path) {
        std::error_code ec;
        fs::remove(path, ec);
    }

    inline bool nodeExists(const std::string& path) {
        std::error_code ec;
        return fs::exists(path, ec);
    }

    // 目录内文件数（I4「构造零 I/O」用：构造前后文件数必须相等）
    inline std::size_t countFiles(const std::string& dir) {
        std::error_code ec;
        std::size_t n = 0;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->is_regular_file(ec)) {
                ++n;
            }
        }
        return n;
    }

    // ---- 标准现场：一台「全绿」的 CPU --------------------------------

    // 档位表文本（空格分隔，故意乱序 + 重复，逼近内核节点的真实形态）
    inline std::string tableText() {
        return "2200000 1800000 2000000 2200000\n";
    }

    // 供上频率表节点（表可读 → T 可推进）
    inline void supplyTable(const std::string& dir, const std::string& text = tableText()) {
        put(dir + "/" + kAvail, text);
    }

    // 供上当前频率节点（回读成功 → curFreqKHz 被刷新）
    inline void supplyCurFreq(const std::string& dir, int kHz = 1800000) {
        put(dir + "/" + kCur, std::to_string(kHz) + "\n");
    }

    // governor 已是 userspace → setFreq 跳过切换，直接写频率
    inline void supplyGovernorUser(const std::string& dir) {
        put(dir + "/" + kGov, "userspace\n");
    }

    // governor 是别的调度器 → setFreq 必须先切换
    inline void supplyGovernorOther(const std::string& dir) {
        put(dir + "/" + kGov, "performance\n");
    }

    // /proc/stat 的 cpu 汇总行：user / nice / system / idle 四个有效分量，
    // 其余 6 个分量补 0（parseProcStat 取前 8 项求和为 total，idle = fields[3]+fields[4]）
    inline std::string statText(std::uint64_t user, std::uint64_t nice,
                                std::uint64_t sys, std::uint64_t idle) {
        return "cpu  " + std::to_string(user) + " " + std::to_string(nice) + " " +
               std::to_string(sys) + " " + std::to_string(idle) + " 0 0 0 0 0 0\n" +
               "cpu0 1 1 1 1 1 1 1 1 0 0\n";
    }

    // stat 文件路径固定放在用例目录内，与 cpufreq 节点同目录但不重名
    inline std::string statPathOf(const std::string& dir) { return dir + "/proc_stat"; }

    // 供上 stat（total = user+nice+sys+idle，idle = idle+0）
    inline void supplyStat(const std::string& dir, std::uint64_t user, std::uint64_t nice,
                           std::uint64_t sys, std::uint64_t idle) {
        put(statPathOf(dir), statText(user, nice, sys, idle));
    }

    // 两帧标准采样：帧一 total=1000/idle=800，帧二 total=1200/idle=900
    // → dTotal=200、dIdle=100 → util = 1 - 100/200 = 0.5（二进制可精确表示）
    inline void supplyStatFrame1(const std::string& dir) { supplyStat(dir, 100, 0, 100, 800); }
    inline void supplyStatFrame2(const std::string& dir) { supplyStat(dir, 150, 0, 150, 900); }

    // -----------------------------------------------------------------------
    // 断言辅助
    // -----------------------------------------------------------------------
    inline const char* reasonName(sched::Reason r) {
        switch (r) {
        case sched::Reason::none: return "none";
        case sched::Reason::serviceNotRunning: return "serviceNotRunning";
        case sched::Reason::schedulerAbsent: return "schedulerAbsent";
        case sched::Reason::modelNotReady: return "modelNotReady";
        case sched::Reason::inferenceFailed: return "inferenceFailed";
        case sched::Reason::deviceUnknown: return "deviceUnknown";
        case sched::Reason::freqUnavailable: return "freqUnavailable(3002)";
        case sched::Reason::writeFailed: return "writeFailed(3003)";
        case sched::Reason::refreshInfoFalse: return "refreshInfoFalse";
        case sched::Reason::getStateFalse: return "getStateFalse";
        }
        return "unknown";
    }

    // 利用率按 1e-9 容差比较：差分结果是唯一形态，不做模糊匹配
    inline bool utilEq(double a, double b) {
        const double d = a - b;
        return (d < 0 ? -d : d) < 1e-9;
    }

    inline std::string dump(const Ints& v) {
        std::string out = "[";
        for (std::size_t i = 0; i < v.size(); ++i) {
            if (i != 0) out += ", ";
            out += std::to_string(v[i]);
        }
        return out;
    }

    // 状态断言：失败时把 (T,B,util,curFreq) 全打出来，避免只看到一个 "false"
    inline void checkState(const Snap& s, const char* want, const char* expr,
                           const char* file, int line) {
        const std::string got = qname(s);
        if (got == want) {
            test::check(true, expr, file, line);
            return;
        }
        test::check(false, expr, file, line);
        std::printf("         实际状态 = %s (T=%d B=%d util=%.6f curFreq=%d)\n",
                    got.c_str(), s.tableLoaded ? 1 : 0, s.hasBase ? 1 : 0, s.util,
                    s.curFreqKHz);
        std::printf("         期望状态 = %s\n", want);
    }

    // 返回值断言：ok + reason 一起看（只判 ok 会漏掉「失败却给了错码」）
    inline void checkResult(const sched::ResultInfo& r, bool wantOk, sched::Reason wantReason,
                            const char* expr, const char* file, int line) {
        if (r.ok == wantOk && r.reason == wantReason) {
            test::check(true, expr, file, line);
            return;
        }
        test::check(false, expr, file, line);
        std::printf("         实际 = ok:%s reason:%s message:%s\n", r.ok ? "true" : "false",
                    reasonName(r.reason), r.message.c_str());
        std::printf("         期望 = ok:%s reason:%s\n", wantOk ? "true" : "false",
                    reasonName(wantReason));
    }

} // namespace cputest
} // namespace test
} // namespace sched

// 展开为完全限定名，避免依赖包含上下文
#define CHECK_STATE(snap, want) \
    ::sched::test::cputest::checkState((snap), (want), #snap " == " want, __FILE__, __LINE__)

#define CHECK_RESULT(res, wantOk, wantReason)                                    \
    ::sched::test::cputest::checkResult((res), (wantOk), (wantReason),           \
                                        "ResultInfo{ok=" #wantOk ", reason=" #wantReason "}", \
                                        __FILE__, __LINE__)

#endif // SCHED_TEST_CPU_STUB_H
