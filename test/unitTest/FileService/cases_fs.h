// SPDX-License-Identifier: MIT
// FileService 单元测试 · 用例清单
//
// 依据：《FileService夹具迁移》§4（TC-FS-01…13）、主文档《FileService状态模型形式化描述》§4。
// 每条用例 = 一个 tcXX 函数 + 五要素注释块（前置态 / 激励 / 期望 / 依据）；
// 文件头速览表给出全部用例的一屏视图，逐条细节查函数体。

#ifndef UNITTEST_FS_CASES_H
#define UNITTEST_FS_CASES_H

#include "harness_fs.h"

#include <cstddef>

namespace fsh {

// 用例条目：id 与 refs 供报表输出，fn 为用例本体
struct FsCase {
    const char* id;     // 编号（与《FileService夹具迁移》§4 一致）
    const char* refs;   // 依据（δn / λn 锚点）
    void (*fn)(Ctx&);
};

extern const FsCase kCases[];
extern const std::size_t kCaseCount;

} // namespace fsh

#endif // UNITTEST_FS_CASES_H
