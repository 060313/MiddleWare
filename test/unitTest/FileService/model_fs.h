// SPDX-License-Identifier: MIT
// 可执行参考模型 —— FileService 状态模型
//
// 形式对应（《FileService状态模型形式化描述》）：
//   S     = { s₀ } ∪ { s₁(X) : X ∈ Σ* }                        （D1：存在性 + 内容，权限不入状态）
//   Σ_in  = { read(P) } ∪ { write(P, c) } ∪ { exists(P) }      （D3：事件 = 标签 + 路径 + 内容）
//   Σ_out = Σ* × B                                             （D4：⟨载荷, 判定⟩）
//   δ : S × Σ_in → S                                           （全函数，有效域 G ∧ N）
//   λ : S × Σ_in → Σ_out                                       （全函数，同上）
//
// δ 与 λ 的定义域统一为 S × Σ_in：路径与内容是事件自身的分量，不进入函数签名；
// 两个函数签名同型，域上的取值由联合表（§4）逐行给出。
// write 的守卫分裂（完整写 / 短写）由环境参数 v ∈ Env 承载：事件本身不变，v 由环境
// （桩注入层）选择、被测代码不可控——对应形式化讨论中的 write(P, c, v)。
// D5（G：路径非空）在模型内显式判断；D6（N：可读 + 父目录可写）由夹具保证，模型内不判断。

#ifndef UNITTEST_FS_MODEL_H
#define UNITTEST_FS_MODEL_H

#include <optional>
#include <string>
#include <utility>

namespace fsmodel {

enum class Tag { Read, Write, Exists };
enum class Env { Full, Short };   // v：write 的环境写入量选择；Short 仅由桩注入层制造

// Σ_in：事件 = 标签 + 路径 +（仅 write 有意义）内容
struct Event {
    Tag tag;
    std::string path;
    std::string content;   // Read / Exists 上恒为 ε
};

inline Event evRead(std::string p)                 { return Event{Tag::Read,   std::move(p), {}}; }
inline Event evWrite(std::string p, std::string c) { return Event{Tag::Write,  std::move(p), std::move(c)}; }
inline Event evExists(std::string p)               { return Event{Tag::Exists, std::move(p), {}}; }

// Σ_out：⟨载荷, 判定⟩；payload == nullopt 表示"载荷任意"（X′ 情形的 don't-care）
struct Out {
    std::optional<std::string> payload;
    bool verdict;
};

// S：occ + cont；cont == nullopt 表示"存在但内容任意"（δ6 短写的 X′ 全称量词）
struct State {
    bool occ = false;
    std::optional<std::string> cont;

    static State s0()    { return State{false, std::nullopt}; }
    static State s1(std::string x) { return State{true, std::optional<std::string>(std::move(x))}; }
    static State s1Any() { return State{true, std::nullopt}; }
};

// D5：全局守卫（调用侧）
inline bool G(const Event& e) { return !e.path.empty(); }

// δ : S × Σ_in → S（全函数；v 仅对 Write 有意义）
inline State delta(const State& s, const Event& e, Env v = Env::Full) {
    if (!G(e)) return s;                                       // D5：δ 不被触发
    switch (e.tag) {
        case Tag::Read:   return s;                            // δ1 / δ2（查询恒等）
        case Tag::Exists: return s;                            // δ3（查询恒等）
        case Tag::Write:
            if (v == Env::Short) return State::s1Any();        // δ6：O_TRUNC + 部分传输 → s₁(X′)，X′ 任意
            return State::s1(e.content);                       // δ4（创建）/ δ5（覆盖写）
    }
    return s;                                                  // 不可达
}

// λ : S × Σ_in → Σ_out（全函数；v 仅对 Write 有意义）
inline Out lambda(const State& s, const Event& e, Env v = Env::Full) {
    if (!G(e)) return Out{std::string(""), false};             // D5：守卫失败值
    switch (e.tag) {
        case Tag::Read:
            if (!s.occ) return Out{std::string(""), false};    // λ2（载荷约定：失败载荷恒 ε）
            if (s.cont) return Out{*s.cont, true};             // λ1
            return Out{std::nullopt, true};                    // λ1（X′ 任意：载荷不断言）
        case Tag::Exists:
            return Out{std::string(""), s.occ};                // λ3：载荷恒 ε，判定 = ω(s)
        case Tag::Write:
            if (v == Env::Short) return Out{std::string(""), false};  // λ6
            return Out{std::string(""), true};                 // λ4 / λ5
    }
    return Out{std::string(""), false};                        // 不可达
}

// 夹具迁移 δ_fix : S × E_fix → S（《FileService夹具迁移》§2）。
// ¬rd 世界在模型域外（D6 之下不存在），chmod 两个方向返回 nullopt 表示"出模型域"。
enum class FixOp { Del, Replace, ChmodNeg, ChmodPos };
struct FixEvent {
    FixOp op;
    std::string path;
    std::string content;   // 仅 Replace 有意义
};

inline std::optional<State> deltaFix(const State& s, const FixEvent& f) {
    switch (f.op) {
        case FixOp::Del:      return State::s0();                                // δ7
        case FixOp::Replace:  return s.occ ? State::s1(f.content) : State::s0(); // δ10
        case FixOp::ChmodNeg: return std::nullopt;                              // δ8：模型域外
        case FixOp::ChmodPos: return std::nullopt;                              // δ9：模型域外
    }
    return std::nullopt;
}

} // namespace fsmodel

#endif // UNITTEST_FS_MODEL_H
