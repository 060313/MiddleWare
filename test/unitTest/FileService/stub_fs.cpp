// SPDX-License-Identifier: MIT
// FileService 测试桩：write(2) 注入层（LD_PRELOAD）
//
// 职责：构造 δ6 的环境条件 v = Short——短写若干次后转永久 ENOSPC，保证无论被测实现
//       采取"短写即失败"还是"写循环重试"策略，最终 write 都以失败告终（§3.3 write-S3.1）。
// 控制协议：由驱动经 fsfix::stubArm / stubDisarm 以 setenv 装卸载——
//       FS_STUB_SHORT_BYTES=<n>   装载标记：拦截到的普通文件 write(2) 实际写入至多 n 字节
//       FS_STUB_ENOSPC_CALLS=<k>  放行 k 次注入写后，其余 write(2) 一律 ENOSPC
// 约束：仅拦截 fd ≥ 3 的普通文件（S_ISREG），不触及驱动自身输出（stdout / stderr / 管道）。

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <dlfcn.h>
#include <errno.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

ssize_t (*g_real)(int, const void*, size_t) = nullptr;

long envLong(const char* key) {
    const char* v = ::getenv(key);
    return v ? ::atol(v) : -1L;
}

ssize_t callReal(int fd, const void* buf, size_t n) {
    if (g_real) return g_real(fd, buf, n);
    return static_cast<ssize_t>(::syscall(SYS_write, fd, buf, n));
}

} // namespace

__attribute__((constructor)) static void fsStubInit() {
    g_real = reinterpret_cast<ssize_t (*)(int, const void*, size_t)>(::dlsym(RTLD_NEXT, "write"));
    ::setenv("FS_STUB_ACTIVE", "1", 1);
}

extern "C" ssize_t write(int fd, const void* buf, size_t n) {
    const long shortBytes = envLong("FS_STUB_SHORT_BYTES");
    const bool armed = (shortBytes >= 0);
    static bool s_prevArmed = false;
    static long s_allowed = 0;
    if (armed && !s_prevArmed) s_allowed = envLong("FS_STUB_ENOSPC_CALLS");   // 新装载窗口：重置配额
    s_prevArmed = armed;

    if (!armed || n == 0 || fd < 3) return callReal(fd, buf, n);

    struct stat st;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) return callReal(fd, buf, n);

    if (s_allowed <= 0) {
        errno = ENOSPC;
        return -1;
    }
    --s_allowed;
    const size_t m = (static_cast<size_t>(shortBytes) < n) ? static_cast<size_t>(shortBytes) : n;
    return callReal(fd, buf, m);   // 短写：只搬 m < n 字节
}
