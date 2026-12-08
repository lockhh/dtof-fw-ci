"""pytest 全局夹具与参数化：配置、固件索引、静态检查结果、主机测试结果。

一次会话只解析一次固件、只跑一次静态规则、只跑一次主机测试，所有用例共享。
"""

from __future__ import annotations

import json
import os
import shutil
import sys
import uuid
from collections.abc import Iterator
from pathlib import Path

import allure
import pytest

from fwci import rules
from fwci.config import ConfigError, load_settings
from fwci.firmware import Firmware
from fwci.hostrun import HostReport, run_host_tests

ROOT = Path(__file__).resolve().parents[1]

@pytest.fixture()
def workdir() -> Iterator[Path]:
    """工作区内的临时目录。

    不用 pytest 自带的 tmp_path：本机沙箱会对系统临时目录下的
    pytest-of-* 目录拒绝 scandir，夹具在 teardown 时直接抛 PermissionError。
    """
    base = ROOT / "build" / "tmp" / uuid.uuid4().hex
    base.mkdir(parents=True, exist_ok=True)
    try:
        yield base
    finally:
        shutil.rmtree(base, ignore_errors=True)



def pytest_addoption(parser: pytest.Parser) -> None:
    group = parser.getgroup("firmware")
    group.addoption("--fw-boot-dir", default=None, metavar="DIR",
                    help="Boot 实仓目录（覆盖环境变量与 gate.yaml）")
    group.addoption("--fw-app-dir", default=None, metavar="DIR",
                    help="App 实仓目录（覆盖环境变量与 gate.yaml）")
    group.addoption("--bench", default=None, metavar="YAML",
                    help="HIL 台架配置；不给则所有 hil 用例跳过")


@pytest.fixture(scope="session")
def settings(request: pytest.FixtureRequest):
    boot = request.config.getoption("--fw-boot-dir")
    app = request.config.getoption("--fw-app-dir")
    if boot and app:
        os.environ["FW_BOOT_DIR"] = str(Path(boot).resolve())
        os.environ["FW_APP_DIR"] = str(Path(app).resolve())
    elif boot or app:
        pytest.fail("--fw-boot-dir 与 --fw-app-dir 必须同时给出（只给一个无法定位另一侧工程）")
    try:
        return load_settings()
    except ConfigError as exc:
        pytest.fail(f"配置不可用：{exc}")


@pytest.fixture(scope="session")
def firmware(settings):
    fw = Firmware(
        settings.paths,
        settings.static_cfg.get("include"),
        settings.static_cfg.get("exclude"),
    )
    if not fw.files:
        pytest.fail(
            "没有扫描到任何 C 文件。请确认 fixtures/snapshot/ 存在，"
            "或通过 --fw-boot-dir/--fw-app-dir 指向真实固件仓库。\n"
            f"当前查找位置：{settings.paths.describe()}"
        )
    allure.attach(
        json.dumps(fw.inventory(), ensure_ascii=False, indent=2),
        name="固件文件清单",
        attachment_type=allure.attachment_type.JSON,
    )
    return fw


@pytest.fixture(scope="session")
def findings(settings, firmware) -> list:
    result = rules.run_rules(firmware, settings)
    allure.attach(
        json.dumps([f.as_dict() for f in result], ensure_ascii=False, indent=2),
        name="静态问题明细",
        attachment_type=allure.attachment_type.JSON,
    )
    return result


@pytest.fixture(scope="session")
def host_report(settings) -> HostReport:
    report = run_host_tests(settings)
    text = "\n".join(filter(None, [
        f"返回码: {report.returncode}",
        f"通过: {report.passed}  失败: {report.failed}  跳过: {report.skipped}",
        f"备注: {report.skipped_reason}" if report.skipped_reason else "",
        "---- 编译诊断 ----" if report.compile_log else "",
        report.compile_log,
    ]))
    allure.attach(text, name="主机测试原始输出", attachment_type=allure.attachment_type.TEXT)
    return report


def _write_environment(results_dir: Path, values: dict[str, str]) -> None:
    r"""写 Allure 的 environment.properties。

    Java 的 properties 读取器默认按 ISO-8859-1 解码，所以非 ASCII 字符必须转成 \\uXXXX，
    否则报告里的中文会变成问号。
    """
    lines = [
        f"{key}={value}".encode("ascii", "backslashreplace").decode("ascii")
        for key, value in values.items()
    ]
    results_dir.mkdir(parents=True, exist_ok=True)
    (results_dir / "environment.properties").write_text(
        "\n".join(lines) + "\n", encoding="ascii", newline="\n"
    )


@pytest.fixture(scope="session", autouse=True)
def _report_environment(settings) -> Iterator[None]:
    """把关键环境写进 Allure 的 Environment 面板，排障时一眼看到被测的是哪份代码。"""
    _write_environment(settings.root / "build" / "allure-results", {
        "固件来源": settings.paths.describe(),
        "静态检查阈值": f"error<={settings.max_errors} / warning<={settings.max_warnings}",
        "契约问题上限": str(settings.max_violations),
        "主机测试通过率下限": str(settings.host_cfg.get("min_pass_rate", 1.0)),
        "已知缺陷基线": f"{len(settings.defects)} 条静态 + {len(settings.known_contract_issues)} 条契约",
        "Python": sys.version.split()[0],
    })
    yield


# ---------------------------------------------------------------------------
# 参数化：把「配置里的缺陷 id」「契约问题 id」「主机测试用例」变成测试参数
# ---------------------------------------------------------------------------

def pytest_generate_tests(metafunc: pytest.Metafunc) -> None:
    try:
        settings = load_settings()
    except ConfigError:
        return  # 由 settings 夹具统一报错，这里只负责别在收集期炸掉

    if "defect_id" in metafunc.fixturenames:
        ids = [d["id"] for d in settings.defects]
        metafunc.parametrize("defect_id", ids or ["<无基线>"], ids=ids or ["<无基线>"])

    if "issue_id" in metafunc.fixturenames:
        ids = [i["id"] for i in settings.known_contract_issues]
        metafunc.parametrize("issue_id", ids or ["<无基线>"], ids=ids or ["<无基线>"])

    if "host_case" in metafunc.fixturenames:
        try:
            report = run_host_tests(settings)
        except Exception as exc:  # 环境问题不该让整个收集阶段崩掉
            metafunc.parametrize("host_case", [f"<主机测试收集失败：{exc}>"])
            return
        # 只把「用例名」当参数：Allure 的标题与参数面板都直接用这个名字，
        # 不要把整个结果字典塞进去（否则报告里会显示一大坨 JSON）。
        names = [str(c.get("case") or "<未命名>") for c in report.cases] or ["<无主机用例>"]
        metafunc.parametrize("host_case", names, ids=names)
