// SPDX-License-Identifier: MIT
// FileService 测试夹具实现（POSIX 直操作，不经被测代码）
//
// 直接使用 POSIX 系统调用而非 std::filesystem：被测域本就是 POSIX 文件语义
//（/proc、sysfs、O_TRUNC、短写），夹具与被测域保持同一词汇。

#include "fixture_fs.h"

#include <fcntl.h>
#include <ftw.h>
#include <stdlib.h>
#include <unistd.h>

#include <cerrno>
#include <vector>

namespace fsfix {

namespace {

// nftw 回调：先深后浅逐项 remove（文件 / 空目录通吃）
int rmCb(const char* f, const struct stat*, int, struct FTW*) {
    return ::remove(f);
}

} // namespace

TempDir::TempDir() {
    static const char tpl[] = "/tmp/fsut_XXXXXX";   // sizeof(tpl) 已含结尾 '\0'
    std::vector<char> buf(tpl, tpl + sizeof(tpl));
    if (char* p = ::mkdtemp(buf.data())) path_.assign(p);
}

TempDir::~TempDir() {
    if (!path_.empty()) {
        ::nftw(path_.c_str(), rmCb, 16, FTW_DEPTH | FTW_PHYS);
    }
}

bool directRead(const std::string& path, std::string& out) {
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    out.clear();
    char buf[4096];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof(buf))) > 0) {
        out.append(buf, static_cast<size_t>(n));
    }
    const bool ok = (n == 0);   // 恰好读到 EOF（非出错）才算成功
    ::close(fd);
    return ok;
}

bool fixUnlink(const std::string& path) {
    return ::unlink(path.c_str()) == 0;
}

bool fixChmodNeg(const std::string& path) {
    return ::chmod(path.c_str(), 0000) == 0;
}

bool fixChmodPos(const std::string& path) {
    return ::chmod(path.c_str(), 0644) == 0;
}

bool fixReplace(const std::string& path, const std::string& content) {
    const std::string tmp = path + ".repl";
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    size_t off = 0;
    while (off < content.size()) {
        const ssize_t w = ::write(fd, content.data() + off, content.size() - off);
        if (w <= 0) {
            ::close(fd);
            return false;
        }
        off += static_cast<size_t>(w);
    }
    ::close(fd);
    return ::rename(tmp.c_str(), path.c_str()) == 0;   // 原子整体替换（D 系列热切换原语）
}

bool stubActive() {
    return ::getenv("FS_STUB_ACTIVE") != nullptr;
}

void stubArm(int shortBytes, int enospcCalls) {
    const std::string sb = std::to_string(shortBytes);
    const std::string ec = std::to_string(enospcCalls);
    ::setenv("FS_STUB_SHORT_BYTES", sb.c_str(), 1);
    ::setenv("FS_STUB_ENOSPC_CALLS", ec.c_str(), 1);
}

void stubDisarm() {
    ::unsetenv("FS_STUB_SHORT_BYTES");
    ::unsetenv("FS_STUB_ENOSPC_CALLS");
}

} // namespace fsfix
