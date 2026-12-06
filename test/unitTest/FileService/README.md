# FileService 模型基单元测试

基于状态机模型（Mealy / EFSM）的单元测试套件：测试用例由形式化模型导出，oracle 为可执行参考模型。

## 文件组织

```
FileService/
├── 状态模型与规格（文档）
│   ├── FileService状态模型形式化描述.md   模型规格：状态集、δ/λ 联合表、不变式
│   └── FileService夹具迁移.md             夹具规格：E_fix 词汇、覆盖准则、TC-FS-01…13 用例表
│
├── 测试代码
│   ├── model_fs.h          可执行参考模型（δ/λ 统一定义域 S × Σ_in）
│   ├── harness_fs.h        执行机构：Ctx、λ/δ oracle 断言、激励施加、s₁ 装配
│   ├── cases_fs.h/.cpp     13 条用例本体（文件头有速览表，每条带五要素注释）
│   ├── driver_fs.cpp       运行器：跑用例表、四档判定、汇总退出码
│   ├── fixture_fs.h/.cpp   夹具：临时目录（维持环境前提 N）、δ7–δ10 装配、直读基准
│   └── stub_fs.cpp         短写桩：LD_PRELOAD 拦截 write(2)，制造 δ6 短写条件
│
├── 测试报告.md             首轮运行记录（含逐字输出）
└── Makefile                构建与运行入口
```

依赖关系：`driver_fs → cases_fs → harness_fs → {model_fs, fixture_fs} → 被测对象 common/src/FileService.cpp`。

## 启动命令

在仓库的 `code/MiddleWare` 下工作（下述路径均以此为基准）。

**方式一：Docker 容器（推荐，环境自包含）**

```bash
docker run --rm -v <项目根>:/work \
  -w /work/code/MiddleWare/test/unitTest/FileService \
  schedd-dev:latest make test
```

**方式二：WSL / Linux 本机**

```bash
cd code/MiddleWare/test/unitTest/FileService
make test
```

**make 目标**

| 目标 | 行为 |
|---|---|
| `make test` | 编译全部目标（`-Werror` 零告警），以 `LD_PRELOAD=./stub_fs.so` 挂桩运行，13 条用例全部可用 |
| `make run` | 不挂桩直接运行，TC-FS-08（短写）转 SKIP，其余照常 |
| `make clean` | 清理产物（`driver_fs`、`stub_fs.so`、`*.o`） |

## 结果解读

输出每条用例一行，四档判定：

- **PASS**：λ 输出断言与 δ 次态断言均与参考模型一致；
- **FAIL**：断言不符（计入退出码，退出码 = FAIL 数）；
- **SKIP**：环境依赖缺席（桩未挂载、/proc 或 sysfs 节点不可用），按登记制豁免；
- **DEVI**：承载偏差判例（TC-FS-05 值碰撞），已知契约修订事项，不计失败。

正常结果：`PASS 12 / FAIL 0 / SKIP 0 / DEVI 1`。

## 用例导航

看 `cases_fs.cpp` 文件头的速览表即可总览 13 条用例（编号 / 前置态 / 激励 / 期望 / 依据）；
每条用例的规格出处见《FileService夹具迁移》§4，迁移编号 δn / λn 见《FileService状态模型形式化描述》§4。
