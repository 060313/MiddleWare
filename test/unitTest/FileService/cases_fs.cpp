// SPDX-License-Identifier: MIT
// FileService 单元测试 · 13 条用例本体（《FileService夹具迁移》§4）
//
// 速览表（前置态 / 激励 / 期望 λ / 期望 δ / 依据；⟨e⟩ 代表载荷 ε）：
//
//   编号       前置态         激励              期望 λ     期望 δ      依据
//   TC-FS-01   s₀            read(P)           ⟨e, F⟩    s₀          δ2/λ2
//   TC-FS-02   s₀            exists(P)         ⟨e, F⟩    s₀          δ3/λ3
//   TC-FS-03   s₀            write(P,c)        ⟨e, T⟩    s₁(c)       δ4/λ4
//   TC-FS-04   s₁(X)         read(P)           ⟨X, T⟩    s₁(X)       δ1/λ1
//   TC-FS-05   s₁(ε)         read(P)           ⟨e, T⟩    s₁(ε)       δ1/λ1  ←值碰撞判例
//   TC-FS-06   s₁(X)         exists(P)         ⟨e, T⟩    s₁(X)       δ3/λ3
//   TC-FS-07   s₁(X)         write(P,c′)       ⟨e, T⟩    s₁(c′)      δ5/λ5
//   TC-FS-08   s₁(X)         write 短写(桩)    ⟨e, F⟩    s₁(X′)      δ6/λ6
//   TC-FS-09   s₀            read(ε)           ⟨e, F⟩    s₀          D5
//   TC-FS-10   s₀            write(ε, c)       ⟨e, F⟩    s₀          D5
//   TC-FS-11   s₀            exists(ε)         ⟨e, F⟩    s₀          D5
//   TC-FS-12   s₁(直读基准)  read(/proc/…)     与直读一致 循环读到 EOF  λ1细化
//   TC-FS-13   s₁(直读基准)  read(/sys/…)      与直读一致 无 NUL 填充  λ1细化
//
// 环境前提 N（D6）由夹具全程维持；每个用例独占临时目录，自 s₀ 起步。

#include "cases_fs.h"

namespace fsh {
namespace {

// ---------------------------------------------------------------- TC-FS-01
// 前置态  : s₀（全新临时目录）
// 激励    : read(P)
// 期望    : λ = ⟨ε, F⟩；δ: s₀ → s₀
// 依据    : δ2 / λ2
void tc01(Ctx& c) {
    doStimulus(c, fsmodel::evRead(c.P), Env::Full);
    c.note = "s₀ read(P) -> <e,F>";
}

// ---------------------------------------------------------------- TC-FS-02
// 前置态  : s₀
// 激励    : exists(P)
// 期望    : λ = ⟨ε, F⟩；δ: s₀ → s₀
// 依据    : δ3 / λ3
void tc02(Ctx& c) {
    doStimulus(c, fsmodel::evExists(c.P), Env::Full);
    c.note = "s₀ exists(P) -> <e,F>";
}

// ---------------------------------------------------------------- TC-FS-03
// 前置态  : s₀（N 保证父目录可写）
// 激励    : write(P, c)，c = "cfg=on\n"
// 期望    : λ = ⟨ε, T⟩；δ: s₀ → s₁(c)（创建）
// 依据    : δ4 / λ4
void tc03(Ctx& c) {
    doStimulus(c, fsmodel::evWrite(c.P, "cfg=on\n"), Env::Full);
    c.note = "s₀ write(P,c) -> <e,T>";
}

// ---------------------------------------------------------------- TC-FS-04
// 前置态  : s₁(X)，经 write(P,X) 装配
// 激励    : read(P)
// 期望    : λ = ⟨X, T⟩；δ: s₁(X) → s₁(X)（查询无副作用）
// 依据    : δ1 / λ1
void tc04(Ctx& c) {
    assemble(c, "hello\n");
    if (!c.broken) doStimulus(c, fsmodel::evRead(c.P), Env::Full);
    c.note = "s₁(X) read(P) -> <X,T>";
}

// ---------------------------------------------------------------- TC-FS-05
// 前置态  : s₁(ε)，经 write(P, ε) 装配（空文件）
// 激励    : read(P)
// 期望    : 模型 λ = ⟨ε, T⟩；现行契约以 ε 为失败哨兵 → 二者不可区分
// 依据    : δ1 / λ1；承载偏差判例（D4 禁止哨兵编码），DEVI 记录、驱动契约修订
void tc05(Ctx& c) {
    assemble(c, "");
    if (c.broken) return;
    const std::string got = FileService::read(c.P);
    if (got.empty()) {
        c.devi = true;
        c.note = "值碰撞判例：模型 <e,T> 与现行契约哨兵编码（\"\"=失败）不可区分，驱动契约修订";
    } else {
        fail(c, "空文件应读出 ε，实得非空载荷");
    }
    c.modeled = fsmodel::delta(c.modeled, fsmodel::evRead(c.P));
}

// ---------------------------------------------------------------- TC-FS-06
// 前置态  : s₁(X)，经 write(P,X) 装配
// 激励    : exists(P)
// 期望    : λ = ⟨ε, T⟩；δ: s₁(X) → s₁(X)
// 依据    : δ3 / λ3
void tc06(Ctx& c) {
    assemble(c, "hello\n");
    if (!c.broken) doStimulus(c, fsmodel::evExists(c.P), Env::Full);
    c.note = "s₁(X) exists(P) -> <e,T>";
}

// ---------------------------------------------------------------- TC-FS-07
// 前置态  : s₁(X)
// 激励    : write(P, c′)，c′ = "world\n"（完整写）
// 期望    : λ = ⟨ε, T⟩；δ: s₁(X) → s₁(c′)（覆盖写）
// 依据    : δ5 / λ5
void tc07(Ctx& c) {
    assemble(c, "hello\n");
    if (!c.broken) doStimulus(c, fsmodel::evWrite(c.P, "world\n"), Env::Full);
    c.note = "s₁(X) write(P,c') 完整写 -> <e,T>";
}

// ---------------------------------------------------------------- TC-FS-08
// 前置态  : s₁(X)
// 激励    : write 短写（环境参数 v = Short，经 LD_PRELOAD 桩注入）
// 期望    : λ = ⟨ε, F⟩；δ: s₁(X) → s₁(X′)，X′ ∈ Σ* 任意 → 仅断言 occ
// 依据    : δ6 / λ6（唯一非确定迁移）
// 备注    : 桩缺席（未以 LD_PRELOAD 运行）时登记 SKIP
void tc08(Ctx& c) {
    if (!fsfix::stubActive()) {
        c.skip = true;
        c.note = "登记 SKIP：桩未注入（须以 LD_PRELOAD=./stub_fs.so 运行）";
        return;
    }
    assemble(c, "hello\n");
    if (!c.broken) doStimulus(c, fsmodel::evWrite(c.P, "world\n"), Env::Short);
    c.note = "s₁(X) write 短写 -> <e,F>，X' 任意仅断言 occ";
}

// ---------------------------------------------------------------- TC-FS-09
// 前置态  : s₀
// 激励    : read(ε)（D5 全局守卫：路径为空）
// 期望    : λ = ⟨ε, F⟩；δ 不被触发，s₀ 不变
// 依据    : D5
void tc09(Ctx& c) {
    doStimulus(c, fsmodel::evRead(""), Env::Full);
    c.note = "D5 read(e) -> <e,F>";
}

// ---------------------------------------------------------------- TC-FS-10
// 前置态  : s₀
// 激励    : write(ε, c)（D5 全局守卫）
// 期望    : λ = ⟨ε, F⟩；δ 不被触发
// 依据    : D5
void tc10(Ctx& c) {
    doStimulus(c, fsmodel::evWrite("", "x"), Env::Full);
    c.note = "D5 write(e,c) -> <e,F>";
}

// ---------------------------------------------------------------- TC-FS-11
// 前置态  : s₀
// 激励    : exists(ε)（D5 全局守卫）
// 期望    : λ = ⟨ε, F⟩；δ 不被触发
// 依据    : D5
void tc11(Ctx& c) {
    doStimulus(c, fsmodel::evExists(""), Env::Full);
    c.note = "D5 exists(e) -> <e,F>";
}

// ---------------------------------------------------------------- TC-FS-12
// 前置态  : s₁(direct)，direct = 夹具直读 /proc/version 的内容（对照基准）
// 激励    : read(/proc/version)（st_size 恒 0 的 /proc 节点）
// 期望    : λ 载荷与直读逐字节一致；δ 只作 s₁ 保持
// 依据    : λ1 载荷细化（§3.3 read-S3：循环读到 EOF，不按 st_size 截断）
// 备注    : /proc 不可用时登记 SKIP
void tc12(Ctx& c) {
    static const char* kProc = "/proc/version";
    std::string direct;
    if (!fsfix::directRead(kProc, direct) || direct.empty()) {
        c.skip = true;
        c.note = "登记 SKIP：/proc/version 不可用";
        return;
    }
    c.modeled = State::s1(direct);
    doStimulus(c, fsmodel::evRead(kProc), Env::Full);
    c.note = "/proc 节点 read 与直读一致（循环读到 EOF，不按 st_size=0 截断）";
}

// ---------------------------------------------------------------- TC-FS-13
// 前置态  : s₁(direct)，direct = 夹具直读的 sysfs 节点内容（对照基准）
// 激励    : read(sysfs 节点)（st_size 恒 4096）
// 期望    : λ 载荷与直读一致，不含尾部 NUL；δ 只作 s₁ 保持
// 依据    : λ1 载荷细化（§3.3 read-S3）
// 备注    : 候选节点逐个探测，全部不可用时登记 SKIP
void tc13(Ctx& c) {
    const char* candidates[] = {
        "/sys/kernel/vmcoreinfo",
        "/sys/kernel/mm/transparent_hugepage/enabled",
    };
    for (const char* p : candidates) {
        std::string direct;
        if (!fsfix::directRead(p, direct) || direct.empty()) continue;
        c.modeled = State::s1(direct);
        doStimulus(c, fsmodel::evRead(p), Env::Full);
        c.note = "sysfs 节点 read 与直读一致（不按 st_size=4096 截断、无 NUL 填充）";
        return;
    }
    c.skip = true;
    c.note = "登记 SKIP：无可用 sysfs 文本节点";
}

} // namespace

const FsCase kCases[] = {
    {"TC-FS-01", "δ2/λ2",  tc01},
    {"TC-FS-02", "δ3/λ3",  tc02},
    {"TC-FS-03", "δ4/λ4",  tc03},
    {"TC-FS-04", "δ1/λ1",  tc04},
    {"TC-FS-05", "δ1/λ1",  tc05},
    {"TC-FS-06", "δ3/λ3",  tc06},
    {"TC-FS-07", "δ5/λ5",  tc07},
    {"TC-FS-08", "δ6/λ6",  tc08},
    {"TC-FS-09", "D5",     tc09},
    {"TC-FS-10", "D5",     tc10},
    {"TC-FS-11", "D5",     tc11},
    {"TC-FS-12", "λ1细化", tc12},
    {"TC-FS-13", "λ1细化", tc13},
};

const std::size_t kCaseCount = sizeof(kCases) / sizeof(kCases[0]);

} // namespace fsh
