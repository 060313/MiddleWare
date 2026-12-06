// SPDX-License-Identifier: MIT
// FileService 测试夹具接口
//
// 职责（《FileService夹具迁移》）：
//   - 维持环境前提 N(P)（D6）：可写临时目录、不改动权限位；
//   - 执行 E_fix 词汇 δ7–δ10（删除 / chmod⁻ / chmod⁺ / 整体替换）；
//   - 短写桩（stub_fs.so）的运行时装载控制。
// 所有文件操作均不经被测代码（sched::FileService），保证夹具与 SUT 独立。

#ifndef UNITTEST_FS_FIXTURE_H
#define UNITTEST_FS_FIXTURE_H

#include <string>

namespace fsfix {

// 临时目录（RAII）：夹具自 s₀ 起步的物理前提；析构时递归清除（δ7 teardown）。
class TempDir {
public:
    TempDir();
    ~TempDir();
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    bool ok() const { return !path_.empty(); }
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

// 夹具直读（不经被测代码）：TC-FS-12 / 13 的对照基准（循环读到 EOF，不依赖 st_size）。
bool directRead(const std::string& path, std::string& out);

// E_fix 词汇（δ7–δ10）。一般用例只隐式使用 δ7（teardown）；
// chmod 一族破坏环境前提 N，仅在环境故障注入时启用，一般用例不碰。
bool fixUnlink(const std::string& path);                                // δ7
bool fixChmodNeg(const std::string& path);                              // δ8（一般用例不启用）
bool fixChmodPos(const std::string& path);                              // δ9（一般用例不启用）
bool fixReplace(const std::string& path, const std::string& content);   // δ10：tmp + rename 原子替换

// 短写桩（stub_fs.so，经 LD_PRELOAD 加载）的运行时控制。
bool stubActive();                                      // 桩是否已注入进程
void stubArm(int shortBytes, int enospcCalls);          // 装载：放行 enospcCalls 次短写（每次至多 shortBytes 字节），其后一律 ENOSPC
void stubDisarm();                                      // 卸载

} // namespace fsfix

#endif // UNITTEST_FS_FIXTURE_H
