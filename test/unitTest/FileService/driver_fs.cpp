// SPDX-License-Identifier: MIT
// FileService 模型基单元测试 · 运行器
//
// 只负责执行：按 cases_fs.cpp 的用例表逐条运行（每条独占临时目录），
// 汇总四档判定并给出退出码。用例本体见 cases_fs.cpp，断言机构见 harness_fs.h。
//
// 状态：PASS / FAIL（计入退出码）/ SKIP（登记制）/ DEVI（承载偏差判例，不计失败）。
// 运行：make test（以 LD_PRELOAD 挂桩）；不带桩直接运行 ./driver_fs 亦可，
//       仅 TC-FS-08 因桩缺席转 SKIP。

#include "cases_fs.h"

#include <iostream>

namespace {

int g_pass = 0, g_fail = 0, g_skip = 0, g_devi = 0;

} // namespace

int main() {
    std::cout << "FileService 模型基单元测试："
              << fsh::kCaseCount << " 条用例，oracle = 参考模型（model_fs.h）\n";

    for (std::size_t i = 0; i < fsh::kCaseCount; ++i) {
        const fsh::FsCase& cs = fsh::kCases[i];
        fsh::Ctx c;
        if (!c.td.ok()) {
            std::cout << "[FAIL] " << cs.id << " (" << cs.refs << ") 临时目录创建失败\n";
            ++g_fail;
            continue;
        }
        cs.fn(c);
        if (c.skip) {
            ++g_skip;
            std::cout << "[SKIP] " << cs.id << " (" << cs.refs << ") " << c.note << "\n";
        } else if (c.devi) {
            ++g_devi;
            std::cout << "[DEVI] " << cs.id << " (" << cs.refs << ") " << c.note << "\n";
        } else if (c.fails > 0) {
            ++g_fail;
            std::cout << "[FAIL] " << cs.id << " (" << cs.refs << ")\n";
        } else {
            ++g_pass;
            std::cout << "[PASS] " << cs.id << " (" << cs.refs << ") " << c.note << "\n";
        }
    }

    std::cout << "----\n"
              << "PASS " << g_pass << " / FAIL " << g_fail
              << " / SKIP " << g_skip << " / DEVI " << g_devi << "\n";
    return g_fail;
}
