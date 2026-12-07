"""L2 主机单元测试：把真实 C 源码拉到 PC 上编译运行。

用例本身写在 host/cases/*.c 里（C 语言，断言 + 打印 JSON），
这里只负责把结果翻译成 pytest 用例，让它在 Allure 里和其它测试排在一起。
"""

from __future__ import annotations

import allure
import pytest

pytestmark = [pytest.mark.host, allure.feature("主机单元测试"), allure.story("纯软件可验证逻辑")]


@allure.title("主机测试能跑起来（编译环境可用）")
@allure.severity(allure.severity_level.BLOCKER)
def test_host_suite_available(host_report) -> None:
    if host_report.skipped_reason:
        pytest.skip(host_report.skipped_reason)
    assert host_report.returncode is not None
    if host_report.compile_log:
        allure.attach(host_report.compile_log, name="编译诊断",
                      attachment_type=allure.attachment_type.TEXT)
    assert host_report.compile_log == "" or host_report.cases, (
        "编译失败，且一个用例都没跑起来：\n" + host_report.compile_log
    )


@allure.title("主机单元测试通过率达标")
@allure.severity(allure.severity_level.BLOCKER)
def test_host_pass_rate(settings, host_report) -> None:
    if host_report.skipped_reason:
        pytest.skip(host_report.skipped_reason)
    floor = float(settings.host_cfg.get("min_pass_rate", 1.0))
    assert host_report.pass_rate >= floor, (
        f"通过率 {host_report.pass_rate:.1%} 低于下限 {floor:.0%}"
        f"（通过 {host_report.passed} / 失败 {host_report.failed}）"
    )


# 把 C 用例的模块前缀翻译成中文，标题里就是「CRC32 校验 · bit_flip_avalanche」这种可读名字。
CASE_MODULES = {"crc32": "CRC32 校验", "life_cnt": "寿命计数", "log_base": "日志环"}


def _case_title(name: str) -> str:
    module, sep, short = name.partition("::")
    if sep and short:
        return f"{CASE_MODULES.get(module, module)} · {short}"
    return name


@allure.title("主机单元测试用例")
@allure.severity(allure.severity_level.CRITICAL)
def test_host_case(host_case, host_report) -> None:
    if host_case == "<无主机用例>" or host_case.startswith("<"):  # 占位参数：runner 没有产出任何用例
        pytest.skip("host/run_host_tests.py 没有输出用例（见主机测试能跑起来那条）")
    case = next((c for c in host_report.cases if str(c.get("case")) == host_case), None)
    if case is None:
        pytest.skip(f"本次主机测试结果里没有 {host_case}（可能编译失败）")
    allure.dynamic.title(_case_title(host_case))
    allure.dynamic.parameter("用例", host_case)
    detail = "\n".join(filter(None, [
        f"用例：{case.get('case')}",
        f"结果：{case.get('status')}",
        f"位置：{case.get('file')}:{case.get('line')}",
        f"信息：{case.get('message')}",
    ]))
    allure.attach(detail, name="用例细节", attachment_type=allure.attachment_type.TEXT)

    status = case.get("status")
    if status == "skip":
        pytest.skip(case.get("message") or "用例主动跳过")
    assert status == "pass", f"{case.get('case')} 失败：{case.get('message')}"
