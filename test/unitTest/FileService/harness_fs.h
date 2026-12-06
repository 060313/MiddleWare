// SPDX-License-Identifier: MIT
// FileService 测试执行机构
//
// 职责：被测激励的施加与判定，不含任何具体用例（用例见 cases_fs.cpp）。
//   - Ctx        ：一次用例执行的世界（临时目录 + 模型实例路径 + 参考模型状态）；
//   - doStimulus ：施加一条激励 → λ 输出断言 → δ 次态断言（可观察投影）→ 推进模型；
//   - assemble   ：装配 s₁(X)（经激励 δ4）。
//
// oracle 规则（《FileService状态模型形式化描述》§6）：
//   输出断言只引用 λ；次态断言只引用 δ 的可观察投影 ⟨exists, read⟩。

#ifndef UNITTEST_FS_HARNESS_H
#define UNITTEST_FS_HARNESS_H

#include "common/include/FileService.h"

#include "fixture_fs.h"
#include "model_fs.h"

#include <iostream>
#include <string>
#include <utility>

namespace fsh {

using fsmodel::Env;
using fsmodel::Event;
using fsmodel::Out;
using fsmodel::State;
using fsmodel::Tag;
using sched::FileService;

// 一次用例执行的世界：独立临时目录（s₀ 起步）+ 模型实例路径 P + 参考模型当前状态
struct Ctx {
    fsfix::TempDir td;
    std::string P;
    State modeled = State::s0();
    int fails = 0;
    bool skip = false;
    bool devi = false;
    bool broken = false;
    std::string note;

    Ctx() : P(td.path() + "/node") {}
};

inline void fail(Ctx& c, const std::string& why) {
    ++c.fails;
    std::cout << "        ! " << why << "\n";
}

// λ 断言：期望对（含 don't-care 载荷）vs SUT 实得对
inline bool pairMatches(const Out& exp, const std::string& payload, bool verdict, std::string& why) {
    if (exp.verdict != verdict) {
        why = "判定分量不符：期望 " + std::string(exp.verdict ? "T" : "F") +
              "，实得 " + std::string(verdict ? "T" : "F");
        return false;
    }
    if (exp.payload && *exp.payload != payload) {
        why = "载荷分量不符：期望 <" + *exp.payload + ">，实得 <" + payload + ">";
        return false;
    }
    return true;
}

// δ 次态断言：经可观察投影 ⟨exists, read⟩（SUT 自身）判定实测世界，与参考次态对照。
// 期望次态 cont == nullopt（X′ 任意）时只断言 occ。
inline bool stateMatches(const State& exp, bool occObs, const std::string& contObs, std::string& why) {
    if (exp.occ != occObs) {
        why = "occ 不符：期望 " + std::string(exp.occ ? "T" : "F") +
              "，实得 " + std::string(occObs ? "T" : "F");
        return false;
    }
    if (exp.occ && exp.cont && *exp.cont != contObs) {
        why = "cont 不符：期望 <" + *exp.cont + ">，实得 <" + contObs + ">";
        return false;
    }
    return true;
}

inline std::pair<bool, std::string> observe(const std::string& path) {
    return {FileService::exists(path), FileService::read(path)};
}

// 施加一条激励：调 SUT → λ 断言 → δ 次态断言 → 推进参考模型。
// read 的判定分量经现行契约的哨兵译码（ε ⇔ 失败）——该译码正是 TC-FS-05 判例的承载偏差。
inline void doStimulus(Ctx& c, const Event& e, Env v) {
    std::string payload;
    bool verdict;
    if (e.tag == Tag::Write) {
        if (v == Env::Short) fsfix::stubArm(1, 1);
        verdict = FileService::write(e.path, e.content);
        if (v == Env::Short) fsfix::stubDisarm();
    } else if (e.tag == Tag::Read) {
        payload = FileService::read(e.path);
        verdict = !payload.empty();
    } else {
        verdict = FileService::exists(e.path);
    }

    const Out exp = fsmodel::lambda(c.modeled, e, v);
    std::string why;
    if (!pairMatches(exp, payload, verdict, why)) {
        fail(c, "λ 断言：" + why);
        return;
    }
    const State nxt = fsmodel::delta(c.modeled, e, v);
    const auto obs = observe(e.path);
    if (!stateMatches(nxt, obs.first, obs.second, why)) {
        fail(c, "δ 次态断言：" + why);
        return;
    }
    c.modeled = nxt;
}

// 装配 s₁(X)：经激励 δ4（write），随模型推进（《FileService夹具迁移》§3 装配路径）
inline void assemble(Ctx& c, const std::string& x) {
    const Event e = fsmodel::evWrite(c.P, x);
    const bool ok = FileService::write(c.P, x);
    const Out exp = fsmodel::lambda(c.modeled, e);
    if (exp.verdict != ok) {
        fail(c, "装配 write 与 λ4 不符：期望 T，实得 " + std::string(ok ? "T" : "F"));
    }
    c.modeled = fsmodel::delta(c.modeled, e);
    if (!ok) {
        c.broken = true;
        fail(c, "装配失败，本用例终止");
    }
}

} // namespace fsh

#endif // UNITTEST_FS_HARNESS_H
