# CPU测试用例说明

> 被测对象：`sched::CPU`（`system/include/CPU.h`），口径为 `origin/SGYB` 分支的实现
> 建模依据：《CPU 有限状态自动机分析》——四状态 Mealy 机（q0/q1/q2/q3 + qf），8 个输入符号
> 状态约定：**T ≜ `!freqTable_.empty()`**，**B ≜ `hasPrevSample_`**
>
> | 状态 | (T,B) | 语义 |
> |---|---|---|
> | q0 | (∅,0) | 冷态：表未载入、无差分基准 |
> | q1 | (∅,1) | 残态：表读不到，但已采过样 |
> | q2 | (T,0) | 半就绪：表已载入，未采样 |
> | q3 | (T,1) | 就绪：表可用且基准已建立 |
>
> 输入符号：`g_F0` / `g_F1`（表不可用，stat 失败 / 成功）、`g_T0` / `g_T1`（表可用，stat 失败 / 成功）、
> `s0`（表空 → 3002）、`s1`（写成功）、`s2`（governor 或写频率失败 → 3003）。
> `getCPUInfo(out)` 与 `refreshInfo()` 属同一符号族（前者 = 后者 + 拷贝出参）。

## 通用说明

- **数据来源**：本套件不使用外部数据文件。每个用例在 `build/test_fake_cpu/<用例名>/` 下
  就地生成一台伪 CPU 的 sysfs 挂点，包含四个 cpufreq 节点与一个 `proc_stat`：
  `scaling_available_frequencies`、`scaling_cur_freq`、`scaling_governor`、`scaling_setspeed`。
- **节点故障的三档制造方式**（Linux / Windows / root 容器都成立）：

    | 故障 | 制造方式 | 生效原因 |
    |---|---|---|
    | 读失败 | 不建文件，或建成同名目录 | 打开失败 / read 失败 → 空串 |
    | 写失败 | 建成同名目录 | 可写打开必然失败，root 也写不进目录 |
    | 内容非法 | 建文件但不写数字 | 解析器返回空表 / parseInt 返回 false |

- **标准档位表**：`2200000 1800000 2000000 2200000`（乱序 + 重复）→ 去重升序后 `{1800000, 2000000, 2200000}`。
- **标准两帧采样**：帧一 `cpu 100 0 100 800`（total=1000, idle=800），
  帧二 `cpu 150 0 150 900`（total=1200, idle=900）→ dTotal=200、dIdle=100 → **util = 0.5**。
- **输出判定**：每条断言打印 `描述 passed/fatal`；失败时由 `test_util.h` 打印 `文件:行:表达式`，
  并在状态相关断言处补打 `T/B/util/curFreq`。用例末行统一 `ALL:x passed y fatal`，
  驱动汇总后以进程退出码判定成败（0 = 全通过）。
- **规模**：9 个用例、**184 条断言**（S004 13 / S005 33 / S006 22 / S007 20 / S008 34 /
  S009 19 / S010 13 / S011 6 / S012 24）。
- **运行方式**：

    ```sh
    cd test/system_tests
    make CPU_test          # 只跑本套件
    make                   # 两个套件一起跑（deviceFile_test + CPU_test）
    ```

---

## S004-构造与初态测试
- 输入数据：无（现场由夹具生成）
- 前置条件：无
- 测试步骤：

    1. 建挂点目录，摆齐四个节点（表可读、cur 可读、governor=userspace、stat 帧一）；
    2. 统计目录内文件数 `before`；
    3. 构造 `CPUProbe(dir, statPath, 0, 0)`；
    4. 再统计文件数 `after`，并与 `before` 比较；
    5. 检查 `freqTable_` 为空、`hasPrevSample_` 为 false、`util`/`curFreqKHz` 为 0；
    6. 检查 `freqPath_`/`statPath_`/`freqMin_`/`freqMax_` 与构造实参逐项一致；
    7. 用空串路径再构造一个对象，调 `refreshInfo()`，检查不崩、仍为 q0、返回失败。

- 预期输出：

    ...
    构造后停在 q0（T=0,B=0）                        passed
    freqTable_ 为空（构造未读表）                    passed
    ...
    I4 构造零 I/O：文件数不变                        passed
    ...
    ALL:13 passed 0 fatal   [S004]

## S005-转移测试（q0 行）
- 输入数据：无
- 前置条件：S004
- 测试步骤（每个符号独立实例 + 独立现场，互不污染）：

    1. `g_F0`：不建 avail、不建 proc_stat → 调 refreshInfo，检查仍 q0、ok=false、reason=refreshInfoFalse；
    2. `g_F1`：不建 avail、建 proc_stat 帧一 → 检查落点 q1、B=1、T=0、util 保持 0、ok=false；
    3. `g_T0`：建 avail、不建 proc_stat → 检查落点 q2、T=1、B=0、ok=false；
    4. `g_T1`：建 avail + proc_stat 帧一 → 检查落点 q3、ok=true、util=0、curFreq=1800000、表为三档升序；
    5. `s0`：建 governor=userspace、不建 avail → 调 setFreq(2000000)，检查仍 q0、reason=freqUnavailable、
       且 `scaling_setspeed` 未被创建；
    6. `s1`：建 avail + governor=userspace → 调 setFreq(2000000)，检查落点 **q2**（不是 q3）、ok=true、
       util 未被改写、节点内容为 `2000000`；
    7. `s2`：建 avail、把 governor 做成**目录** → 调 setFreq(2000000)，检查落点 q2（失败仍推进 T）、
       reason=writeFailed、且未写 `scaling_setspeed`。

- 预期输出：

    ...
    q0 --g_F0--> q0：状态不变                        passed
    q0 --g_F1--> q1：落点为 q1                       passed
    q0 --g_T0--> q2：落点为 q2                       passed
    q0 --g_T1--> q3：落点为 q3                       passed
    q0 --s0--> q0：reason=freqUnavailable(3002)      passed
    q0 --s1--> q2：仍未采样（B=0）                   passed
    q0 --s2--> q2：落点为 q2（失败仍推进了 T）       passed
    ...
    ALL:33 passed 0 fatal   [S005]

## S006-转移测试（q1 行）
- 输入数据：无
- 前置条件：S005
- 测试步骤（共用入态手法：不建 avail + 建 proc_stat 帧一，调一次 `refreshInfo()`）：

    1. `g_F0`：入 q1 后删除 proc_stat → 检查仍 q1、B 不撤销、util 保持、ok=false；
    2. `g_F1`：入 q1 后改写 proc_stat 为帧二 → 检查仍 q1、util=0.5、ok 仍 false；
    3. `g_T0`：入 q1 后补上 avail（模拟节点恢复）、删除 proc_stat → 检查落点 q3、T=1、B=1、ok=false；
    4. `g_T1`：补上 avail、改写 proc_stat 帧二 → 检查落点 q3、ok=true、util=0.5；
    5. `s0`：不补 avail → 调 setFreq，检查仍 q1、reason=freqUnavailable；
    6. `s1`：补 avail、governor 写成 `performance` → 调 setFreq(2200000)，检查落点 q3、ok=true、
       governor 内容已变成 `userspace`、节点写入 `2200000`；
    7. `s2`：补 avail、governor=userspace、把 `scaling_setspeed` 做成**目录** → 检查落点 q3、reason=writeFailed。

- 预期输出：

    ...
    q1 --g_F0--> q1：落点仍为 q1                     passed
    q1 --g_F1--> q1：util = 1 - 100/200 = 0.5        passed
    q1 --g_T0--> q3：落点为 q3                       passed
    q1 --s1--> q3：governor 被切成 userspace         passed
    q1 --s2--> q3：reason=writeFailed(3003)          passed
    ...
    ALL:22 passed 0 fatal   [S006]

## S007-转移测试（q2、q3 行）
- 输入数据：无
- 前置条件：S005、S006
- 测试步骤：

    1. 入 q2：建 avail + governor=userspace，调一次 `setFreq(1800000)`；
    2. `q2 --g_T0-->`：删 proc_stat → 检查仍 q2、util 保持、ok=false；
    3. `q2 --g_T1-->`：建 proc_stat 帧一 → 检查落点 q3、util=0、ok=true；
    4. `q2 --s1-->`：调 `setFreq(2200000)` → 检查仍 q2、ok=true；
    5. `q2 --s2-->`：把 setspeed 做成目录 → 检查仍 q2、reason=writeFailed；
    6. 入 q3：建 avail + proc_stat 帧一，调一次 `refreshInfo()`；
    7. `q3 --g_T0-->` / `--g_T1-->` / `--s1-->` / `--s2-->`：重复第 2~5 步，落点全部为 q3。

- 预期输出：

    ...
    q2 --g_T0--> q2：落点为 q2                       passed
    q2 --g_T1--> q3：落点为 q3                       passed
    q2 --s1--> q2：落点仍为 q2                       passed
    q2 --s2--> q2：reason=writeFailed(3003)          passed
    q3 --g_T1--> q3：util = 0.5                      passed
    q3 --s1--> q3：落点仍为 q3                       passed
    ...
    ALL:20 passed 0 fatal   [S007]

## S008-输出函数测试
- 输入数据：无
- 前置条件：S005（转移全部通过后才能断言输出列）
- 测试步骤：

    1. `g_F0`：入 q1 后连采两帧（util=0.5），删 proc_stat → 检查 ok=false、reason=refreshInfoFalse、
       util 不被改写、curFreq 因 cur 可读而照常刷新；
    2. `g_F1`：入 q1 后连采两帧 → 检查首帧 util=0、第二帧 util=0.5、ok 两帧均为 false；
    3. `g_T0`：入 q3 后连采两帧（util=0.5），删 proc_stat → 检查 ok=false、util 保留 0.5（不清零）；
    4. `g_T1`：入 q3 后换帧二、并把 cur 改成 2000000 → 检查 ok=true、reason=none、util=0.5、curFreq=2000000；
    5. `g_T1` 但删掉 `scaling_cur_freq` → 检查 ok=false（回读失败也压 ok）、util 仍算出 0.5、curFreq 保留旧值；
    6. `s0`：入 q1 后调 setFreq → 检查 3002、util 与 curFreq 均不变；
    7. `s1` 与 D-32：cur 节点恒报 2200000，调 setFreq(2000000) → 检查节点被写入 2000000、ok=true、
       curFreqKHz=2200000（回读值与目标不一致也判成功，不与目标比对）；
    8. 夹取：表 `{1800000,2000000,2200000}`，分别调 setFreq(1000000) / (1900000) / (2400000) →
       检查写入值依次为 1800000 / 1800000（并列取小） / 2200000，且三次均 ok=true。

- 预期输出：

    ...
    λ(g_F0)：util 不被改写                           passed
    λ(g_F1)：second 帧 ok 仍为 false（表没读到就不翻真） passed
    λ(g_T1, 无 cur)：ok=false（回读失败也压 ok）     passed
    D-32：curFreq 取回读值 2200000（不比对、不报错） passed
    clamp 低于最低档 → 1800000
        夹取后写入值正确                             passed
    ...
    ALL:34 passed 0 fatal   [S008]

## S009-不变式测试
- 输入数据：无
- 前置条件：S008
- 测试步骤：

    1. **I1**：入 q3，喂帧一 → 检查 prevTotal=1000、prevIdle=800；换帧二 → 检查 prev=1200/900；
       删 proc_stat → 检查 prev 不被覆盖；写入 `cpu 1 2`（字段不足）→ 检查仍不覆盖；
       写入 `cpu0 ...`（首行不是汇总行）→ 检查仍不覆盖；
    2. **§9.5 表单调**：入 q3 后删 avail → 检查表不丢；把 avail 内容清空 → 检查表不丢且内容未变；
       再调 setFreq → 检查不因节点清空而回 3002；
    3. **§9.5 基准单调**：入 q1 后依次删 proc_stat、删 cur、补 avail → 三次检查 B 始终为 true，末态为 q3；
    4. **I3 反例**：cur 节点报 1700000（不在档位表内）→ 检查 1700000 确实不在表内、
       但 curFreqKHz 仍照抄该值，从而证明 I3 原表述「curFreqKHz ∈ freqTable ∪ {0}」不成立，
       应弱化为 I3'「curFreqKHz ∈ {回读值, 写入目标值, 初值 0}」。

- 预期输出：

    ...
    I1：读失败时 prev 不被覆盖（total）              passed
    §9.5：节点清空后表不丢（非空时压根不重读）       passed
    §9.5：任意失败组合后仍停在 q3 侧                 passed
    I3 反例：curFreqKHz 仍照抄节点值（I3 原表述不成立） passed
    ...
    ALL:19 passed 0 fatal   [S009]

## S010-部分性与不可达测试
- 输入数据：无
- 前置条件：S009
- 测试步骤：

    1. **q3 上不读表**：入 q3 后删 avail、换帧二，调 refreshInfo → 检查 ok=true（若读了表会因表节点消失而变 false）；
    2. **q2 上不读表**：入 q2 后删 avail、建帧一 → 检查 ok=true；
    3. **T 不倒退**：入 q2 后把 avail 内容改成 `0`、调 refreshInfo → 检查表仍非空、状态名不变、档位数量不变；
    4. **收窄为空的例外**：表三档 + 收窄区间 `[3000000, 4000000]`（全部排除）→ 构造后调 refreshInfo，
       检查 ok=false 但 `freqTable_` 已被写入**未收窄的整表**、落点 q3 —— 即「失败却改变了状态」。

- 预期输出：

    ...
    ① q3 上 g_T1 仍 ok=true（没去读表）              passed
    ② T 不倒退（非空仍非空）                         passed
    ③ 收窄为空 → 返回 false（ok=false）              passed
    ③ 但整表被写进 freqTable_（失败却改了状态）      passed
    ...
    ALL:13 passed 0 fatal   [S010]

## S011-最小性区分串测试
- 输入数据：无
- 前置条件：S005~S010
- 测试步骤（按《分析》§9.4 表逐对驱动）：

    1. q0 vs q1，区分串 `g_T1`：q0 首帧 → util=0；q1 已有基准 → util=0.5，检查两者不同；
    2. q0 vs q2，区分串 `s0`：q0 返回 3002；q2 表已载入 → 成功，检查可区分；
    3. q0 vs q3，区分串 `s0`：同上；
    4. q1 vs q2，区分串 `s0`：q1 返回 3002；q2 成功；
    5. q1 vs q3，区分串 `s0`：同上；
    6. q2 vs q3，区分串 `g_T1`：q2 首帧 → util=0；q3 → util=0.5，检查两者不同。

- 预期输出：

    ...
    q0/u 上 g_T1 输出 util：0 vs 0.5 → 可区分        passed
    q0 vs q2 上 s0：一个 3002 一个成功 → 可区分       passed
    q2 vs q3 上 g_T1：util 0 vs 0.5 → 可区分          passed
    ...
    ALL:6 passed 0 fatal   [S011]

## S012-端到端场景测试
- 输入数据：无
- 前置条件：S004~S011（单点全绿后才跑场景回归）
- 测试步骤（一条设备生命周期，七步连续，不换实例）：

    1. 冷启动：无 avail、cur=1800000、governor=performance、stat 帧一 → 检查 q1、util=0、ok=false；
    2. 第二拍：stat 改帧二 → 检查仍 q1、util=0.5、ok=false；
    3. 表上线：补 avail，调 setFreq(1900000) → 检查落点 q3、ok=true、节点写入 1800000（夹取）、
       governor 切成 userspace、util 不被调频改写；
    4. 稳态：stat 换 `cpu 200 0 200 1000`（total=1400, idle=1000）→ 检查仍 q3、util=0.5、ok=true；
    5. 掉线：删 avail 与 cur → 检查仍 q3、表仍在、curFreq 保留旧值、ok=false；
    6. 恢复：补 avail、cur 改 2000000 → 检查仍 q3、curFreq=2000000、ok=true；
    7. 收尾：调 setFreq(1800000) → 检查 ok=true、仍 q3、节点写入 1800000。

- 预期输出：

    ...
    [1] 冷启动首拍落到 q1                            passed
    [3] 夹取到 1800000                               passed
    [3] governor 由 performance 切到 userspace       passed
    [5] 掉线后状态仍为 q3（不回退）                  passed
    [6] curFreq 刷新为 2000000                       passed
    ...
    ALL:24 passed 0 fatal   [S012]

---

## 覆盖矩阵

| 转移 | 用例 | 转移 | 用例 |
|---|---|---|---|
| q0 --g_F0--> q0 | S005 | q1 --s1--> q3 | S006 |
| q0 --g_F1--> q1 | S005 | q1 --s2--> q3 | S006 |
| q0 --g_T0--> q2 | S005 | q2 --g_T0--> q2 | S007 |
| q0 --g_T1--> q3 | S005 | q2 --g_T1--> q3 | S007 |
| q0 --s0--> q0 | S005 | q2 --s1--> q2 | S007 |
| q0 --s1--> q2 | S005 | q2 --s2--> q2 | S007 |
| q0 --s2--> q2 | S005 | q3 --g_T0--> q3 | S007 |
| q1 --g_F0--> q1 | S006 | q3 --g_T1--> q3 | S007 |
| q1 --g_F1--> q1 | S006 | q3 --s1--> q3 | S007 |
| q1 --g_T0--> q3 | S006 | q3 --s2--> q3 | S007 |
| q1 --s0--> q1 | S006 | | |

**转移覆盖率**：§六 表中 q0~q3 四行的 22 条可发生转移全部覆盖；q2/q3 上的 `g_F*`、`s0`
按 §9.2 属部分性（不可发生），由 S010 ① 从「删表后仍 ok」侧面证伪。`fin`（析构）由
S007/S011 中 `unique_ptr` 释放路径隐式覆盖（平凡析构，无副作用可断言）。

**输出覆盖率**：§七 λ 表 8 行全部覆盖（S008）。

**不变式覆盖率**：I1（S009）、I2（由 deviceFile_test/S003 覆盖，本套件不重复）、
I3（S009 给出反例并弱化为 I3'）、I4（S004）。
