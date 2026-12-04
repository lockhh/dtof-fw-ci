# 主机（host）C 单元测试

把 GD32A50x 固件里**可移植的纯逻辑 .c 源码**拿到 PC 上用 MinGW gcc 编译执行，
用「同名桩头文件 + 假外设」替换硬件依赖。测的是**真实源码**（字节不变地复制一份再编译），
不是重写逻辑，也不是目标板测试。

- 编译器：`D:\down\qt\Tools\MinGW\bin\gcc.exe`（gcc 4.7.2，C99）
- 构建器：Python 3（`python host/run_host_tests.py ...`），不需要 make，不需要联网
- 平台：Windows（PowerShell）与 Ubuntu 通用

---

## 1. 快速开始

Windows（PowerShell）：

```powershell
cd D:\DSHWORK\dtof_fw_ci
python host\run_host_tests.py `
    --boot-dir D:\workspace\boot\WorkforTianMuXinWang `
    --app-dir  D:\workspace\app\WorkforTianMuXinWang
```

Ubuntu：

```bash
cd <repo>/dtof_fw_ci
python3 host/run_host_tests.py \
    --boot-dir /path/to/boot/WorkforTianMuXinWang \
    --app-dir  /path/to/app/WorkforTianMuXinWang
```

常用参数：

| 参数 | 说明 |
| --- | --- |
| `--boot-dir` | Boot 仓库根目录（必填） |
| `--app-dir` | App 仓库根目录（必填） |
| `--gcc` | 指定编译器；缺省时 Windows 先试 `D:\down\qt\Tools\MinGW\bin\gcc.exe`，再试 PATH 里的 `gcc`/`cc`；Linux 直接试 PATH。**显式指定但不存在会直接报错，不会偷偷回退** |
| `--out` | 构建目录（默认 `host/build`），exe、`staged/` 源码副本都放这里 |
| `--json` | 汇总结果文件（默认 `<out>/results.json`） |

退出码：`0` 全过；`1` 有用例失败（含编译失败）；`2` 环境错误（找不到 gcc、目录不存在、没有用例）。

---

## 2. 目录结构

```
host/
  README.md                 本文档
  test_framework.h          TEST_CASE / CHECK / CHECK_EQ / JSON Lines 输出
  run_host_tests.py         编译 + 运行 + 汇总（argparse）
  stubs/                    与真实头文件同名的桩（靠 -I 顺序覆盖固件头）
    gd32a50x.h              最小 MCU 头（stdint + __IO + vu8/vu16/vu32）
    cdb.h                   dtof_cal_crc32 原型
    life_cnt.h              三计数结构体/宏；LIFE_CNT_FLASH_ADDR 重定向到假 Flash
    bootloader.h            FLASH_PAGE_SIZE、fmc_state_enum、三个 Flash 原语
    bl24c256.h              EEPROM 四个原语 + 日志区地址常量（文件名故意小写，见 §10）
    systick.h               delay_1ms
    board_hw_config.h       ENABLE_SG_UART = 0（屏蔽 sg_api.h）
    log_base.h              原样镜像真实头（log_ctrl_t，pack(2)）
  mocks/
    mock_flash.c/.h         4 KB 假 Flash + 失败注入 + 调用计数
    mock_eeprom.c/.h        64 KB 假 EEPROM + 失败注入 + 调用计数 + delay_1ms 空实现
  cases/
    test_crc32.c            8 个 case
    test_life_cnt.c         10 个 case
    test_log_base.c         17 个 case
  build/                    生成物（可随时删除重建）
    *.exe                   一个 .c 一个 exe
    staged/                 编译时复制的固件源码副本（见 §3.1）
    results.json            汇总结果
```

---

## 3. 工作原理

### 3.1 桩头文件与 include 搜索顺序（最容易踩的坑）

固件源码里写的是 `#include "life_cnt.h"` 这种**带引号**的形式。C 标准规定：
带引号的 include **先查"包含者文件所在目录"**，再查 `-I` 目录。

于是只加 `-I host/stubs` 是**不够的**：`boot/LOG/life_cnt.c` 所在目录里就有真的
`life_cnt.h`，它会先命中真头，把 `LIFE_CNT_FLASH_ADDR = 0x08005640` 编进去，
主机上一跑就是访问违例（实测崩溃指令：`mov 0x8005640,%eax`）。

解决办法：**编译前把固件 .c 原样复制到 `build/staged/<repo>/` 再编译**。
staged 目录里只有 .c、没有同名头，带引号的 include 才会落到 `-I host/stubs`，
桩头生效。复制是逐字节的，测的仍然是真实源码；README 里的行号注释也仍然对应原文件。

`-I` 顺序（runner 里固定）：`host/stubs` → `host` → `host/mocks` → 固件目录。

### 3.2 假 Flash 与「绝对地址」映射

`life_cnt.c` 直接 `memcpy(out, (const void *)LIFE_CNT_FLASH_ADDR, 24)` 读绝对地址。
主机上不存在 `0x08005640`，所以 `stubs/life_cnt.h` 把它重定义成进程内数组地址：

```c
extern uint8_t g_fake_flash[4096];
#define LIFE_CNT_FLASH_ADDR ((uintptr_t)&g_fake_flash[0x240])
```

- `0x240` 是真实页内偏移（`0x08005640 - 0x08005400`），块跨页行为与真实一致；
- 用 `uintptr_t` 而不是 `uint32_t`：64 位 Ubuntu（默认 PIE）的静态数组地址可能
  高于 4 GB，截断成 32 位会得到非法指针直接段错误；
- `g_fake_flash` 用 `__attribute__((aligned(1024)))`，页首天然 1 KB 对齐；
- `mock_flash.c` 里所有"绝对地址 → 下标"的换算都按 `uint32_t` 模 2^32 做差，
  两个平台上页内偏移结果一致。

三个 Flash 原语由 `mock_flash.c` 实现，并带失败注入：

| 函数 | 行为 | 注入开关 |
| --- | --- | --- |
| `flash_page_head(addr)` | `addr & ~0x3FF` | `g_mock_page_head_zero` 使其返回 0 |
| `flash_read_1k_and_erase_uint8(page, buf)` | 从假 Flash 拷 1 KB；要求页首对齐 | `g_mock_read_fail` |
| `program_flash_1k(page, buf)` | 校验 1 KB 对齐后整页写回，成功返回 `FMC_READY` | `g_mock_program_fail` |

另有 `g_mock_read_calls` / `g_mock_program_calls` 供断言调用次数。

### 3.3 假 EEPROM

`log_base.c` 只依赖 4 个原语（`e2p_read`、`e2p_write`、`e2p_write_any_lenth`、
`e2p_read_any_lenth`），`mock_eeprom.c` 用 64 KB 数组实现：

- 语义按"理想 EEPROM"：越界返回 `false` 且不碰内存；**不模拟 128 字节页写限制**；
- `g_mock_e2p_read_fail` / `g_mock_e2p_write_fail` 可注入失败；
- `g_mock_e2p_read_calls` / `g_mock_e2p_write_calls` / `g_mock_e2p_bytes_written` 计数；
- `delay_1ms()` 是空实现（只累加 `g_mock_delay_calls`），避免 30+ 个 case 白等。

### 3.4 测试框架（`test_framework.h`）

```c
#define TF_MODULE "crc32"          /* case id 前缀，必须在 include 之前 */
#include "test_framework.h"

TEST_CASE(null_data)
{
    CHECK_EQ(dtof_cal_crc32(NULL, 4U, &crc), 0U);
    CHECK(crc == 0xA5A5A5A5UL);
}
```

- `TEST_CASE(name)` 用 `__attribute__((constructor))` 注册，main 里按**源码行号**排序执行
  （gcc 4.7/MinGW 的 constructor 执行顺序与声明顺序相反，排序后输出稳定可复现）；
- 任一 `CHECK` 失败立刻打一行 fail（带 `__FILE__:__LINE__`），**不 abort**，
  后续断言和后续 case 继续跑；
- `CHECK_EQ` 参数只求值一次，按 `unsigned long` 比较，失败信息带两个十六进制值；
- case 结束且无失败时打一行 pass；
- 进程始终 `return 0`；崩溃/超时由 Python 侧按 fail 处理（不会静默漏测）。

输出（stdout，一行一个 JSON 对象）：

```json
{"case":"crc32::null_data","status":"pass","message":"","file":"","line":0}
{"case":"crc32::x","status":"fail","message":"CHECK failed: ...","file":"cases/test_crc32.c","line":42}
```

同一 case 多行 fail 是允许的；`run_host_tests.py` 汇总时合并成**一条**记录（case id 唯一），
每条失败的文件:行号写进 `message`，用 ` | ` 分隔。

---

## 4. 与真实源码的对应关系

| 用例文件 | 被测真实源码 | 依赖桩 | 依赖 mock |
| --- | --- | --- | --- |
| `cases/test_crc32.c` | `boot/24CXX/cdb_crc_32.c` | `cdb.h` | 无 |
| `cases/test_life_cnt.c` | `boot/LOG/life_cnt.c` | `life_cnt.h`、`bootloader.h`（`gd32a50x.h` 兜底） | `mock_flash.c` |
| `cases/test_log_base.c` | `app/LOG/log_base.c` | `bl24c256.h`、`systick.h`、`board_hw_config.h`、`log_base.h` | `mock_eeprom.c` |

runner 里的 `CASES` 字典就是这张表的机器可读版本；新增用例只改那一处。

---

## 5. 用例清单（35 个）

**crc32（8）**
`crc32::null_data`、`crc32::null_crc_out`、`crc32::null_both`、
`crc32::check_vector_123456789`、`crc32::check_vector_extra`、`crc32::empty_input`、
`crc32::determinism`、`crc32::bit_flip_avalanche`

**life_cnt（10）**
`life_cnt::first_power_on`、`life_cnt::healthy_after_app_entry`、
`life_cnt::ota_counter_increments`、`life_cnt::mismatch_flag_set_on_bad_reconcile`、
`life_cnt::crc_corrupt_falls_back_to_defaults`、`life_cnt::magic_corrupt_falls_back_to_defaults`、
`life_cnt::counter_saturation`、`life_cnt::store_fail_still_publishes_ram`、
`life_cnt::rmw_page_boundary`、`life_cnt::power_on_u16_saturation`

**log_base（17）**
`log_base::header_init_out_of_range_high`、`log_base::header_init_out_of_range_low`、
`log_base::header_init_valid_pointer`、`log_base::header_init_boundaries`、
`log_base::verify_align_down`、`log_base::write_success_advances_pointer`、
`log_base::write_fail_keeps_pointer`、`log_base::rollover_to_min_write`、
`log_base::ring_write_saves_pointer`、`log_base::read_cross_ring_end`、
`log_base::read_below_min_fails`、`log_base::read_folds_high_address`、
`log_base::read_failure_propagates`、`log_base::upload_addr_empty_window`、
`log_base::upload_addr_filled_window`、`log_base::upload_addr_wrap_window`、
`log_base::upload_addr_always_in_range`

用例参数取自真实板级配置：`min_write=0x2040`、`max_write=end_addr=0x6FFF`、
`header_len=0x40`、`single_log_len=32`、`upload_log_len=32`，
故 `ring_size = 0x6FFF - 0x2040 + 1 = 0x4FC0`。

---

## 6. 怎么加用例

1. 在 `host/cases/` 下新建 `test_xxx.c`：

   ```c
   #define TF_MODULE "xxx"
   #include "test_framework.h"
   #include "目标头.h"          /* 走 host/stubs 里的桩 */

   TEST_CASE(some_behavior)
   {
       CHECK(...);
       CHECK_EQ(...);
   }
   ```

2. 在 `host/run_host_tests.py` 的 `CASES` 里登记：需要编译哪些真实源码
   （`sources`）、加哪些固件头目录（`includes`）、链接哪些 mock（`mocks`）。
   忘了登记会走 `DEFAULT_CASE`（不编译固件源码、链接全部 mock、四个固件目录都进 `-I`），
   一般也能跑，但显式登记更清楚。

3. 重新跑 runner 即可；用例来源是 `host/cases/*.c` 自动发现，不用改别的地方。

4. 如果被测源码需要新的硬件符号：**优先加桩函数到 `mocks/`**，
   而不是改固件源码（固件源码只读）。

---

## 7. 已知行为（按真实实现文档化，不是 bug 修复）

> 原则：断言以真实源码为准。下面这些行为看起来"意外"，但都是当前实现的真实语义，
> 测试把它们钉住；将来固件改了，测试会立刻报红提示同步。

1. **CRC32 不是标准 CRC-32（ISO-HDLC）**
   `cdb_crc_32.c` 的表由反射多项式 `0xC8DF352F` 生成（对应正常多项式
   `0x1F4ACFB13`——正是源码第 9 行那段乱码注释里的数），标准 CRC-32 是 `0x04C11DB7`。
   因此标准向量 `"123456789"` 的真实结果是 **`0x1697D06A`**，不是 `0xCBF43926`。
   `"a" → 0xAA7B2B08`、`"abc" → 0xEBE963C8`、空输入 → `0x00000000`。
   如果这个多项式不是有意为之，那是一个需要固件侧确认的**契约问题**（例如与上位机
   或 bootloader 的升级包校验是否一致），不是主机测试能单方面"修正"的。

2. **`life_cnt_boot_on_por()` 之后 `mismatch` 立刻为 1**
   `expect = boot - ota`，POR 后 `boot=1, ota=0, app=0`，`app != expect`。
   只有 `life_cnt_app_on_entry()` 执行后 `app=1` 才对上账。所以"上电即 mismatch"
   是正常时序，不是错误。

3. **`life_cnt_boot_on_ota()` 会让 `mismatch=1`**
   该入口只给 `ota_cnt` 加一，不同步 `app_cnt`；`expect = boot - ota` 减小，
   `app` 没跟着变，于是对账必然失败，直到 App 启动调用 `app_on_entry()`。

4. **写 Flash 失败不阻止 RAM 视图发布**
   `life_cnt_store_flash()` 的返回值被 `(void)` 丢弃，`life_cnt_publish()` 照常执行。
   即：Flash 写失败时 `g_life_cnt` 仍然显示新计数、`valid=1`。这是**已知设计**
   （计数是尽力而为的统计，不让写失败阻塞启动流程），调用方无法感知失败。

5. **计数饱和**：`0xFFFFFFFF` 时不再自增，不会回绕成 0；`get_power_on_u16()`
   超过 `0xFFFF` 饱和到 `0xFFFF`。

6. **RMW 是"整页回写"**：一次写操作读 1 KB 页、改页内 24 字节、整页写回；
   块外字节必须保持不变（`rmw_page_boundary` 做了前后快照比对）。

7. **写指针 `0x6FFF` 不会立即回卷**
   `log_write_pointer_verify()` 只把它对齐到 `0x6FE0`（`0x6FFF < 0x701F`，未触发回卷），
   写一次后返回 `0x7000`；要到下一次调用（`0x7000`/`0x701F`）才折回 `min_write`。
   `rollover_to_min_write` 用注释写清了两种边界。

8. **上传起点判定用的"探测字节"在最后一个上传窗口的起点**
   `get_log_upload_addr_ex()` 里 `tail_addr = end_addr + 1 - upload_log_len = 0x6FE0`，
   不是环尾 `0x6FFF`；且只有 `filled <= upload_log_len` **并且**该字节仍是 `0xFF`
   才判定"从未写满"、返回 `min_write`。

9. **`log_header_init()` 只做范围检查**
   只在 `ptr > max_write` 或 `ptr < min_write` 时重写头并返回 `min_write`；
   不检查对齐（对齐是 `log_write_pointer_verify()` 的事），`0xFFFF` 空 EEPROM
   会命中 `> max_write` 分支。

10. **mock 的简化**：EEPROM 不模拟 128 字节页写、不模拟 I2C 时序/应答；
    Flash 的 `flash_read_1k_and_erase_uint8()` 不真的先擦除（整页写回覆盖，语义等价）；
    `delay_1ms()` 空实现；`ENABLE_SG_UART=0`，因此 `log_flush_uart_after_e2p()`
    不会调用 `sg_api_poll()`。

---

## 8. 结果文件

`results.json` 是**数组**，一项一个 case（case id 唯一）：

```json
{
  "case": "log_base::write_fail_keeps_pointer",
  "status": "fail",
  "message": "host\\cases\\test_log_base.c:123: CHECK failed: ...",
  "file": "host\\cases\\test_log_base.c",
  "line": 123,
  "case_file": "test_log_base.c",
  "file_elapsed_ms": 340
}
```

- `status`：`pass` / `fail`；
- 编译失败时：该文件**所有** case 各一条 `fail`，`message` 里带编译器日志**最后 40 行**
  （错误通常出现在末尾；完整日志同时打印在控制台）；
- 进程崩溃/超时：未产出 JSON 的 case 记为 `fail`，`message` 带退出码或超时说明；
- `file_elapsed_ms` 是**该 case 所属文件**的编译+运行总耗时（不是单 case 耗时）。

---

## 9. 限制

- 只测纯逻辑/可移植代码；任何依赖真实外设时序、中断、DMA、Flash 寿命的语义不在范围内。
- 指针宽度、字节序、结构体对齐按主机（x86-64 / i686，小端）语义；固件若是大端或
  有 `#pragma pack` 差异需单独核对（`log_base.h` 已保留 `pack(2)`）。
- 不替代目标板冒烟测试；它是"逻辑回归"的第一道门。

---

## 10. 踩坑记录（给后来者）

1. **带引号的 include 先查源文件目录**（§3.1）。这是本项目最大的坑：只加 `-I stubs`
   时 `life_cnt.c` 仍然用真头，主机上读 `0x08005640` 直接 `0xC0000005`。
   现象是"只有第一个 case 有输出、然后进程崩"，容易误判成框架问题。
2. **`uintptr_t` 不能省**：`(uint32_t)&array` 在 64 位 Linux 上截断成非法指针；
   32 位 Windows 上两者一样。桩里用 `uintptr_t`，mock 里按模 2^32 算偏移。
3. **gcc 4.7 只到 C99**：不能用 `_Static_assert`、`__builtin_add_overflow`；
   静态断言改用 `CHECK_EQ(sizeof(x), N)` 放在 case 里（`rmw_page_boundary` 就是这么做的）。
4. **constructor 执行顺序**：MinGW gcc 4.7 上 `__attribute__((constructor))` 的执行顺序
   与声明顺序相反，所以框架给每个 case 记 `__LINE__`、在 main 里按行号排序。
5. **Windows 文件名大小写不敏感**：`log_base.c` 写的是 `#include "bl24c256.h"`，
   真实文件是 `BL24C256.h`，Windows 能编、Ubuntu 编不过。桩文件名故意用小写，
   把这条平台差异抹平；staged 复制又保证不会命中固件里的大写真头。
6. **不要用 PowerShell 的 `Get-Content | Set-Content` 改 UTF-8 源码/脚本**：
   Windows PowerShell 5 会按 ANSI(GBK) 读写，中文注释会变乱码、甚至语法错误。
   用支持 UTF-8 的编辑器或 Python 改文件。
7. **固件源码不许加 `-Werror`**：老代码告警很多（`-Wsign-compare` 等）；
   runner 只带 `-Wall -Wextra`，告警不致命。自己的测试/mock 代码保持零告警。
