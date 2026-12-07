# TM-SA100 固件质量门禁（dtof_fw_ci）

[![CI](https://github.com/lockhh/dtof-fw-ci/actions/workflows/ci.yml/badge.svg)](https://github.com/lockhh/dtof-fw-ci/actions/workflows/ci.yml)
[![报告](https://img.shields.io/badge/Allure-最新中文报告-22d3ee)](https://lockhh.github.io/dtof-fw-ci/)

仓库：[github.com/lockhh/dtof-fw-ci](https://github.com/lockhh/dtof-fw-ci) ·
在线报告：[lockhh.github.io/dtof-fw-ci](https://lockhh.github.io/dtof-fw-ci/)（根地址永远跳最近一次构建）

从 TM-SA100 定位模组的 **Boot** 与 **App** 两个 GD32A503 工程里，把「不需要上板、不需要台架」就能验证的
部分抽出来，做成一条可重复执行的门禁流水线：

```
静态检查（先）  →  测试用例（后）  →  Allure 中文报告  →  GitHub Actions 归档
     │                  │
     │                  ├── L1 静态规则：直接扫 C 源码
     │                  ├── L2 主机单元测试：把真实 .c 拉到 PC 上用 gcc 编译运行
     │                  └── L3 契约测试：Boot ↔ App 的宏、帧格式、Flash 分区、EEPROM 布局
     └── 不通过就停下，不浪费后面的编译和测试时间
```

被测对象是固件源码本身（快照或真实仓库），不修改固件、不下载固件、不依赖硬件。

## 目录结构

```
dtof_fw_ci/
├── config/
│   ├── gate.yaml           # 门禁唯一判定源：阈值、规则开关、已知缺陷基线、豁免
│   └── allure.yml          # 报告唯一配置源：报告名、语言、公司图标、主色、分类
├── assets/logo.svg         # 公司图标（换图标只替换这个文件）
├── fwci/                   # 门禁引擎（纯 Python，零外部依赖，除 PyYAML）
│   ├── csource.py          #   C 源码解析：函数 / 结构体 / 宏 / 去注释
│   ├── firmware.py         #   固件索引：两侧工程合并视图、表达式求值、Flash 地址
│   ├── flashmap.py         #   Flash 分区表 + 与源码宏的一致性检查
│   ├── rules.py            #   12 条静态规则 + 基线折抵
│   ├── gate.py             #   静态门禁判定（先于测试执行）
│   ├── contract.py         #   Boot ↔ App 契约：CDB 帧编解码、共享宏、EEPROM 五区
│   ├── crc32.py            #   固件同款 CRC-32（非标准多项式，见下文）
│   ├── cppcheck.py         #   可选增强：装了 cppcheck 就用
│   ├── hostrun.py          #   调用 host/run_host_tests.py 并解析结果
│   ├── allure_report.py    #   生成报告 + 注入公司图标/中文标题
│   └── cli.py              #   命令行入口
├── host/                   # L2 主机单元测试（C 语言）—— 直接编译真实固件源码
│   ├── cases/              #   35 个用例：CRC32 / 寿命计数 / 日志环形缓冲
│   ├── stubs/              #   GD32 外设头文件桩（让固件代码能在 PC 上编过）
│   ├── mocks/              #   假 Flash + 假 EEPROM（带失败注入）
│   ├── test_framework.h    #   极简断言框架，输出 JSON Lines
│   └── run_host_tests.py   #   编译 + 运行 + 汇总
├── tests/                  # pytest 用例（Allure 的测试主体）
│   ├── test_static.py      #   静态问题门禁 + 7 个「已知缺陷」守护用例
│   ├── test_contract.py    #   契约一致性
│   ├── test_host.py        #   把 35 个 C 用例翻译成 pytest 用例
│   └── test_selfcheck.py   #   自检：配置、解析器、快照清单
├── tools/
│   ├── snapshot_fixtures.py    # 从真实仓库抽取固件快照（含 sha256 清单）
│   ├── ci_status.py            # 汇总单次门禁结果 → build/ci-status.json
│   ├── build_pages.py          # 生成 Pages 站点：首页 + 趋势页 + 归档报告
│   └── open_baseline_issues.py # 把基线缺陷批量开成 GitHub Issue（默认演练）
├── fixtures/snapshot/      # 固件快照（CI 用，不需要访问私有仓库）
└── .github/
    ├── workflows/
    │   ├── ci.yml                 # 静态 → 测试/报告 → 站点发布 → PR 评论
    │   └── open-defect-issues.yml # 手动触发：基线缺陷批量开单
    └── ISSUE_TEMPLATE/defect.yml  # 缺陷单模板（四条验收标准）
```

## 快速开始

```bash
# 1. 安装依赖
python -m pip install -r requirements.txt

# 2. 跑完整门禁（静态 → 测试 → 报告）
python -m fwci.cli gate

# 3. 打开报告
python -m http.server 8000 -d build/allure-report   # 浏览器访问 http://localhost:8000
```

在 Windows 上，主机单元测试需要 gcc（自动探测 MinGW）；Allure 需要 Java（自动探测本机 JRE）。
两者都找不到时不会让门禁崩掉：主机用例跳过、报告步骤给出明确提示。

常用子命令：

| 命令 | 作用 |
|---|---|
| `python -m fwci.cli static` | 只跑静态检查，几十毫秒 |
| `python -m fwci.cli test` | 只跑 pytest |
| `python -m fwci.cli report` | 用已有结果生成报告 |
| `python -m fwci.cli gate` | 完整门禁（CI 里跑的就是这条） |
| `python -m fwci.cli gate --boot-dir <Boot> --app-dir <App>` | 直接测真实仓库，而不是快照 |

## 测试用例从哪来

不是另写一套「玩具」测试，而是**从真实固件里挑出纯软件可验证的逻辑**：

| 层次 | 测什么 | 数量 | 依赖 |
|---|---|---|---|
| L1 静态规则 | 中断安全、位域越界、局部遮蔽、Flash 分区一致性、看门狗、长度检查…… | 12 条规则 | 无 |
| L2 主机单元测试 | CRC32 算法、寿命计数（上电/OTA/对账）、EEPROM 日志环形缓冲 | 35 个 C 用例 | gcc |
| L3 契约测试 | 14 个共享宏取值、CDB 帧编解码、Flash 八分区、EEPROM 五区容量、错误码 | 30+ | 无 |
| 总 | | **86 个 pytest 用例** | |

L2 的关键手法：把 `cdb_crc_32.c`、`life_cnt.c`、`log_base.c` **原样**复制到 `host/build/staged/` 编译，
只把它依赖的硬件头文件换成 `host/stubs/` 里的桩、把 Flash/EEPROM 换成带失败注入的 mock。
所以测的是真实源码，不是复制品——改坏了固件，这里会红。

## 静态规则（12 条）

| 规则 | 级别 | 关注点 |
|---|---|---|
| `watchdog-not-armed` | error | 有喂狗调用但 `fwdgt_init()` 从未执行——狗没启动，喂了也白喂 |
| `interrupt-safety` | error | 在中断处理函数里关闭自己的中断使能 → 一次错误后永久失聪 |
| `bitfield-truncation` | error | 1 位位域被赋 `0x4000`，高位静默丢失 |
| `variable-shadowing` | error | 局部数组遮蔽同名全局变量，赋值全丢 |
| `duplicate-macro` | error | 同一工程里同名宏取不同值 |
| `flash-region-consistency` | error | Flash 分区表与源码里的宏不一致 / 分区重叠 / 有空洞 / 执行区落到 DataFlash |
| `unchecked-length` | warning | `if (len < 4)` 分支里没 return，随后用 `buffer[len-4]` 当下标 |
| `ota-flag-never-set` | warning | 「升级完成、允许跳转」的赋值只活在注释里 |
| `unbounded-copy` | warning | `strcpy` / `sprintf` 等无界拷贝 |
| `busy-wait-no-timeout` | warning | `while (标志位)` 死等，无超时变量 |
| `header-guard-missing` | warning | 头文件缺 include guard |
| `flash-magic-literal` | info | 硬编码 `0x080xxxxx` 的统计（只提示，不阻断） |

规则阈值、启用/禁用、豁免全部在 `config/gate.yaml`：

```yaml
static:
  max_errors: 0          # 未登记的 error 上限
  max_warnings: 400      # 未登记的 warning 上限
  disabled_rules: []     # 临时关掉某条规则
waivers:                 # 精确豁免（误报、历史包袱）
  - rule: flash-magic-literal
    file: app/24CXX/control.c
```

## 已知缺陷基线：让 CI 立刻变绿，同时盯着债务

固件里已经存在 7 处确认的缺陷（3 条 error 级、4 条 warning 级）。如果直接开门禁，第一天就是红的，
没人会再看它。这里的做法是**基线 + 反向守护**：

```yaml
defects:
  - id: BUG-APP-I2C-ER-01
    rule: interrupt-safety
    file: app/24CXX/i2c.c
    line: 796
    ...
```

* 基线内的问题**折抵**，不阻断构建；
* 每条基线都对应一个 `xfail(strict=True)` 的 pytest 用例（断言「这里不该有问题」）；
* 缺陷被修好 → 该用例 XPASS → **构建失败**，提示你删掉基线条目；
* 出现**新**缺陷 → 不在基线里 → error 直接阻断。

这样 CI 从第一天起就是绿的，但绿得有意义：它只会因为「新问题」或「修好了忘记销账」而变红。

当前基线（详见 `config/gate.yaml` 注释）：

| ID | 位置 | 问题 |
|---|---|---|
| `BUG-APP-I2C-ER-01` | `app/24CXX/i2c.c:796` | I2C 错误中断末尾关掉 ADDM/RBNE/STPDET，一次总线错误后永久失聪 |
| `BUG-APP-PMIC-BITFIELD-01` | `app/ALARM/alarm_handle_sum.c:388` | PMIC 告警 1 位位域被赋 `0x02/0x04/0x4000`，只有 BUCK1 能报 |
| `BUG-APP-SHADOW-OTP-01` | `app/24CXX/control.c:1447` | 局部 `otp_head[24]` 遮蔽全局结构体 |
| `BUG-APP-WDT-01` | `app/main.c:157` | 喂狗但从未 `fwdgt_init()` |
| `BUG-BOOT-WDT-01` | `boot/24CXX/i2c.c:470` | `fwdgt_init()` 无人调用 |
| `BUG-BOOT-OTA-FLAG-01` | `boot/24CXX/cdb_data_handle.c:243` | `st.ota_ok=OTA_OK` 被注释，Boot 到点不跳转 |
| `BUG-APP-CRC-GUARD-01` | `app/24CXX/cdb_data_handle.c:1809` | 长度不足只置错误码、没有 return，随后负下标取 CRC |
| `BUG-APP-DEAD-LOG-CAP-01` | `app/LOG/log_dead_inter.h` | 死机日志区 3968 字节装 15 条 256 字节记录，剩 128 字节永远写不满（契约类基线） |

## 一个必须知道的发现：固件 CRC32 不是标准 CRC-32

`boot/24CXX/cdb_crc_32.c` 的查表用的是反射多项式 **`0xC8DF352F`**（正常式 `0x1F4ACFB13`），
而标准 CRC-32 是 `0xEDB88320`。同一段数据的值不同：

| 输入 | 固件算法 | 标准 CRC-32 |
|---|---|---|
| `"123456789"` | `0x1697D06A` | `0xCBF43926` |
| `"abc"` | `0xEBE963C8` | 不同 |
| 空 | `0x00000000` | `0x00000000` |

`fwci/crc32.py` 实现的是**固件算法**，所以 CDB 帧尾、OTA 包头、日志校验能对得上；
`tests/test_contract.py` 里有一条用例专门盯着这个差异，防止有人「顺手改成标准实现」。

> 如果上位机协议要求标准 CRC-32，那这是固件侧的既有 bug，需要固件同学确认——本工具不擅自改。

## Allure 报告：默认中文，图标可换

报告的一切都在 `config/allure.yml`：

```yaml
report:
  name: "TM-SA100 固件质量门禁报告"   # 浏览器标题 + 侧边栏
  language: zh                        # 默认中文，可改 en / ja / ru ...
  logo: assets/logo.svg               # 换公司图标：替换文件即可，支持 svg/png/ico
  logo_size: 26px
  brand_text: "TM-SA100 · 固件质量门禁"
  accent: "#22D3EE"                   # 主色（图标、标题栏、链接悬停）
  remove_analytics: true              # 删掉 Allure 自带的 Google Analytics，内网干净
```

**换公司图标的两种方式**（都不用改代码）：

1. 用自己的文件覆盖 `assets/logo.svg`；
2. 把 `report.logo` 指向任意 `.svg/.png/.ico` 路径。

实现原理：先 `allure generate --lang zh --name <名字>` 生成原生报告，再往 `index.html` 注入
一小段 CSS/JS——把侧边栏 `.side-nav__brand-icon` 的 `background-image` 换成图标文件的
data URI、改标题、改品牌文字、加主色、换成 favicon。注入是幂等的，重复跑不会叠加。

报告里还有：

* **Environment 面板**：固件来源（快照/实仓）、两侧 commit、静态阈值、基线数量、Python 版本；
* **中文失败分类**：静态检查失败 / 契约不一致 / 主机单元测试失败 / 环境问题 / 已知缺陷；
* **趋势图**：`build/allure-history` 里保存历史，CI 用 cache 串起来。

## CI（GitHub Actions）

`.github/workflows/ci.yml` 五个 job：

```
static（静态检查）──┬── gate（测试 + Allure 报告）
                    │        ├── publish（gh-pages：首页 + 趋势页 + 归档报告）
                    │        └── comment（PR 上贴门禁摘要）
                    └── windows（Windows 下的静态 + 契约，跳过需要 gcc 的主机用例）
```

* `gate` 依赖 `static`，所以「先静态、后测试」在流水线层面就是硬顺序；`static` 失败时测试根本不会启动。
* `publish` 和 `comment` 都是 `if: always()`：门禁红了也要把失败记录发布出去、把摘要贴到 PR 上。
  `publish` 只会回探线上报告是否 200，不回探就退出 0；但 12 次仍拿不到 200 会打 `::warning::`。

产物：

* Artifact `allure-report`：可直接下载打开的完整报告；
* Artifact `gate-static.json` / `gate-summary.md` / `ci-status.json`：机器可读的静态结果、摘要、状态台账；
* `gh-pages` 分支上的站点：`https://<owner>.github.io/<repo>/`（首页 + 趋势页 + 每次构建的归档报告）。

只想跑部分测试时：`python -m fwci.cli gate --pytest-args "-m 'not host'"`（也可以写成
`python -m fwci.cli gate -- -m "not host"`，`--` 后面的参数原样交给 pytest）。

## 站点：首页、趋势页、归档报告

`tools/build_pages.py` 把「本次报告」和 `gh-pages` 上已有的历史拼接成静态站点，纯 HTML + 内联 SVG，
不依赖 JS 库，也不需要连数据库：

* **首页** 显示最新一次的门禁结论、静态问题数、用例通过率，以及最近 40 次构建的明细表；
* **趋势页** 用堆叠柱状图（通过 / 失败 / 跳过）+ 通过率折线展示跨 run 走势，一眼能看出「哪次开始变差」；
* **归档** 每次构建的报告原样拷到 `reports/<run>/`，历史构建永远点得开，不会被「只保留最新」覆盖掉；
* 静态检查就失败、没走到测试的构建，也会留一行「静态未通过」——**失败的记录比成功的记录更值得看**。

本地预览站点：

```bash
python tools/build_pages.py --run 42 --sha $(git rev-parse --short HEAD) \
  --report build/allure-report --out build/pages-site
python -m http.server 8000 -d build/pages-site
```

## PR 评论：把门禁摘要贴进代码评审

`.github/workflows/ci.yml` 的 `comment` job 在 PR 上留言，内容是一张三行表（静态 / 用例 / 结论）、
报告与日志链接，以及折叠的「未登记问题」列表（最多 15 条）。同一个 PR 反复推送时**更新同一条评论**
而不是刷屏（靠隐藏标记 `<!-- fwci-gate-comment -->` 定位旧评论）。

只对**同仓库分支**生效（`head.repo.full_name == github.repository`）：fork 来的 PR 拿不到写权限，
硬贴会直接失败，不如跳过。

## 缺陷单：基线不该只躺在 YAML 里

`config/gate.yaml` 的 `defects` 是「已知缺陷基线」——它让 CI 立刻变绿，但也容易变成没人认领的技术债。
`tools/open_baseline_issues.py` 把每条基线开成一张 Issue：

* 默认**演练**：只生成 `build/defect-issues.md` 供你审阅，不调用 API；
* `--apply` 才真正建单，按 `[基线缺陷] <编号> · <标题>` 查重，重复触发不会刷出第二张；
* 正文含规则、`文件:行号`、问题描述、建议改法，以及**四条验收标准**（CI 全绿 / 该条命中数为 0 / 从
  `gate.yaml` 删除基线 / 提交里带上编号）；
* 修好一条就删 `gate.yaml` 里的对应条目——`xfail(strict=True)` 会立刻提示你删，CI 也会跑
  `test_baseline_entry_is_still_live` 提醒。

触发方式：仓库 **Actions → 基线缺陷开单 → Run workflow**（`apply` 勾上才建单；`only` 可只处理指定编号）。
鉴权用内置 `GITHUB_TOKEN`（需要 `issues: write`），不需要额外 PAT。

## 接入真实固件仓库

CI 里用 `fixtures/snapshot/`（没有私有仓库访问权限也能跑）。本地想看最新代码：

```bash
python -m fwci.cli gate \
  --boot-dir D:/workspace/boot/WorkforTianMuXinWang \
  --app-dir  D:/workspace/app/WorkforTianMuXinWang
```

刷新快照（把当前固件固化进仓库，CI 用的就是它）：

```bash
python tools/snapshot_fixtures.py --boot-dir <Boot> --app-dir <App>
```

快照里带 `SNAPSHOT.json`：每侧工程的 git commit、每个文件的 sha256。
`tests/test_selfcheck.py` 会逐文件核对 sha256——快照被手改过会立刻发现。

## 加一个新用例

* **静态规则**：在 `fwci/rules.py` 里写一个 `rule_xxx(fw, settings)` 函数，返回 `Finding` 列表，
  再加进 `RULES`。规则只读 `fw` 索引，不做 I/O。
* **契约检查**：在 `fwci/contract.py` 里加一个 `xxx_drift(fw)` 返回 `list[str]`，
  在 `tests/test_contract.py` 里断言为空。
* **主机单元测试**：在 `host/cases/` 下加一个 `test_xxx.c`，用 `host/test_framework.h` 的
  `TEST_CASE` / `CHECK_EQ` 写断言。runner 会自动发现、编译、运行，pytest 自动翻译成用例。
* **固件文件**：如果要测新的固件文件，把它加进 `tools/snapshot_fixtures.py` 的 `FILES`，重跑快照。

## 已知边界

* 静态规则是**正则 + 轻量解析**，不是完整 C 前端：宏展开只做到「简单常量」，函数体内不做数据流分析。
  设计上宁可有少量漏报，也不要大量误报——误报多了就没人看报告了。
* 主机单元测试只覆盖**与硬件解耦**的模块（CRC、寿命计数、日志环形缓冲）。外设驱动需要上板验证。
* `cppcheck` 是可选增强，没装就跳过（CI 上不装，保证零依赖可复现）。
* 报告里的「趋势图」需要 `build/allure-history` 存在；第一次跑只有单点。跨 run 的走势看站点趋势页更直观。
* 站点趋势页的历史来自 `gh-pages` 分支。如果 `gh-pages` 被清空，趋势会从下一次构建重新开始（报告归档也一起没）。
* PR 摘要评论只在同仓库分支的 PR 上出现；fork PR 静默跳过。
* 本机 Windows 沙箱里 `pytest` 自带的 `tmp_path` 不可用（系统临时目录被拒 `scandir`），
  用例统一用 `conftest.py` 的 `workdir` 夹具（在 `build/tmp/` 下建目录），CI 上两种都正常。
