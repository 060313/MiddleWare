# test —— system 子系统单元测试

本目录放两套单元测试：`deviceFile_test`（设备文件层，S001~S003）与
`CPU_test`（CPU 设备层，S004~S012，对应《CPU 有限状态自动机分析》的转移表与输出表）。
不依赖任何测试框架，断言原语在 `test_util.h`，每套件一个可执行文件，退出码即成败。

## 目录

```
test/
├─ test_util.h                    断言原语（STEP / 文件行号输出 / 汇总）
└─ system_tests/
   ├─ Makefile                    构建入口
   ├─ deviceFile_test/            S001~S003：构造、表解析去重收窄、写节点
   │  └─ deviceFile_cases/        用例数据（每行一条频率）
   └─ CPU_test/                   S004~S012：四状态 Mealy 机
      ├─ cpu_stub.h               桩模块：CPUProbe 白盒探针 + 伪 sysfs 夹具
      ├─ CPU_tests.cpp/.h         用例本体
      ├─ CPU_test.cpp             驱动：编译期契约断言 + 编排 + 退出码
      └─ systemTestCases.md       用例说明书（步骤 / 预期 / 覆盖矩阵）
```

## 运行

```bash
cd test/system_tests
make                 # 编译并运行本分支可用的全部套件
make CPU_test        # 只跑一个
make list            # 列出启用的套件与被测源码
make clean           # 清掉 build/
```

产物落在 `test/system_tests/build/`，不入库。CPU 套件的伪 sysfs 现场由用例在
`build/test_fake_cpu/<用例名>/` 就地生成，不需要外部数据文件。

## 分支依赖（重要）

两套件都依赖「设备 I/O 三层」：`system/include/deviceFile.h`、
`system/include/CPUFile.h`、`system/src/CPUFile.cpp`，以及 SGYB 分支版本的
`system/src/CPU.cpp` 与 `common/include/FreqUtil.h`。这些目前只在 **SGYB** 分支完整。

Makefile 按依赖文件是否存在自动启用套件，因此：

| 分支 | `make` 行为 |
|---|---|
| SGYB | `suites: deviceFile_test CPU_test`，184 + 37 条断言全跑 |
| jun（当前） | 两个依赖都不在，`make` 只打印跳过提示，本目录作代码存放 |

**合并 SGYB 的设备 I/O 层之后，`make` 会自动启用，不需要改 Makefile。**

## 设计要点

- **不用 mock 框架**：CPU / deviceFile 构造时只拿到目录与固定节点名，夹具直接在磁盘上摆出
  一台伪设备的 sysfs 挂点，换个目录就换台设备，被测代码零感知。
- **故障靠同名目录制造**：要读失败就不建文件；要写失败就把节点建成空目录——对目录可写打开
  必然失败，root 也写不进去。比 `chmod` 只读可靠（root 容器里 chmod 拦不住，会得到假通过）。
- **覆盖口径**：CPU 套件覆盖 δ 表 22 条可发生转移、λ 表全部输出格、I1/I3′/I4 不变式，
  以及 §9.4 六对区分串；q2/q3 上不读表、`setFreq` 不采样等易踩点各有专条。

## 已验证环境

Windows + mingw-w64 g++ 16.2.0（`-std=c++17 -Wall -Wextra`，零告警），
`deviceFile_test` 3 例 37 断言、`CPU_test` 9 例 184 断言全过；
`deviceFile_test` 在 jun 分支上同样可编可跑。目标环境为 Linux，建议在 CI 上复跑一次。
