"""自检：这套测试工具自己不塌，才能信任它给出的结论。

任何一条挂了，都意味着"门禁可能放过了坏代码"或"门禁冤枉了好代码"，优先级最高。
"""

from __future__ import annotations

import hashlib
import json

import allure
import pytest

from fwci import csource, flashmap
from fwci import crc32 as crc
from fwci.config import load_settings

pytestmark = [pytest.mark.gate, allure.feature("门禁自检"), allure.story("测试工具可信度")]


@allure.title("配置能加载且关键字段齐全")
@allure.severity(allure.severity_level.BLOCKER)
def test_gate_config_is_complete(settings) -> None:
    assert settings.static_cfg.get("include"), "static.include 为空，会扫不到任何文件"
    assert settings.max_errors >= 0
    assert settings.max_warnings >= 0
    assert settings.host_cfg.get("min_pass_rate") is not None

    ids = [d["id"] for d in settings.defects]
    assert len(ids) == len(set(ids)), f"已知缺陷 id 重复：{ids}"
    for defect in settings.defects:
        assert defect.get("title"), f"{defect['id']} 缺少 title"
        assert defect.get("rule"), f"{defect['id']} 缺少 rule"

    issue_ids = [i["id"] for i in settings.known_contract_issues]
    assert len(issue_ids) == len(set(issue_ids)), f"契约问题 id 重复：{issue_ids}"


@allure.title("Allure 报告配置可驱动：语言、图标、标题都在")
@allure.severity(allure.severity_level.CRITICAL)
def test_allure_config_is_usable(settings) -> None:
    report = settings.report_cfg
    assert report.get("name"), "config/allure.yml 缺少 report.name"
    assert settings.language, "config/allure.yml 缺少 report.language"
    assert settings.language.startswith("zh"), f"默认语言应为中文，实际 {settings.language}"

    logo = report.get("logo")
    assert logo, "config/allure.yml 缺少 report.logo（公司图标）"
    logo_path = settings.root / logo
    assert logo_path.is_file(), f"图标文件不存在：{logo_path}"
    assert logo_path.stat().st_size > 200, "图标文件太小，可能是空文件"
    svg = logo_path.read_text(encoding="utf-8", errors="replace")
    assert "<svg" in svg, "图标不是 SVG"

    assert settings.categories, "config/allure.yml 缺少 categories（失败分类）"


@allure.title("CRC32 与标准实现一致（防止测试基准本身错）")
@allure.severity(allure.severity_level.BLOCKER)
def test_crc32_selfcheck() -> None:
    # 固件用的不是标准 CRC-32，向量来自板上实测（见 host/cases/test_crc32.c）
    assert crc.dtof_crc32(b"123456789") == 0x1697D06A
    assert crc.dtof_crc32(b"abc") == 0xEBE963C8
    assert crc.dtof_crc32(b"") == 0
    assert len(crc.TABLE) == 256
    payload = bytes(range(64))
    assert crc.dtof_crc32(payload[:10]) != crc.dtof_crc32(payload[:11])


@allure.title("C 解析器在合成代码上行为正确")
@allure.severity(allure.severity_level.CRITICAL)
def test_parser_on_synthetic_source() -> None:
    stripped = csource.strip_noncode(
        '// 注释里的 #define FAKE 1\n'
        '/* 块注释\n#define FAKE2 2 */\n'
        'const char *s = "字符串里的 // 不是注释";\n'
    )
    # 注释整段被抹成空白，字符串内容也被抹掉（避免把字符串里的 // 当注释）
    assert "FAKE" not in stripped
    assert "块注释" not in stripped
    assert "字符串里的" not in stripped
    # 但代码骨架必须原样保留
    assert "const char *s =" in stripped

    regions = flashmap.regions()
    assert regions, "Flash 分区表为空"
    for left in regions:
        for right in regions:
            if left.name == right.name:
                continue
            assert not flashmap.overlaps(left, right), f"分区重叠：{left.name} 与 {right.name}"
    main = [r for r in regions if r.start < 0x08040000]
    assert main == sorted(main, key=lambda r: r.start), "主 Flash 分区没有按地址递增排列"


@allure.title("快照清单存在且与文件一致")
@allure.severity(allure.severity_level.NORMAL)
def test_snapshot_manifest(settings) -> None:
    manifest = settings.paths.boot.parent / "SNAPSHOT.json"
    if settings.paths.source == "live":
        pytest.skip("当前测的是实仓，不校验快照清单")
    assert manifest.is_file(), f"缺少快照清单：{manifest}"

    data = json.loads(manifest.read_text(encoding="utf-8"))
    root = settings.paths.boot.parent
    checked = 0
    for project in ("boot", "app"):
        section = data.get(project) or {}
        assert section.get("files"), f"快照清单里没有 {project} 的文件记录"
        for item in section["files"]:
            rel = str(item["path"])
            path = root / project / rel
            assert path.is_file(), f"清单里有、磁盘上没有：{project}/{rel}"
            # 换行符归一：Windows 上 core.autocrlf 会把 LF 变成 CRLF，
            # 快照清单记的是原始字节，不能因为检出平台不同就判失败。
            digest = hashlib.sha256(path.read_bytes().replace(b"\r\n", b"\n")).hexdigest()
            assert digest == item.get("sha256"), f"{project}/{rel} 内容与快照清单不一致"
            checked += 1
    assert checked >= 10, f"快照只记录了 {checked} 个文件，太少"
    allure.attach(json.dumps({k: data[k].get("commit") for k in ("boot", "app")}, ensure_ascii=False),
                  name="快照来源提交", attachment_type=allure.attachment_type.JSON)
