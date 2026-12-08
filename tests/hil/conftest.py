"""HIL 夹具：没有 --bench 时整组跳过；每条用例前冷复位并保留现场快照。"""

from __future__ import annotations

import json

import pytest


@pytest.fixture(scope="session")
def bench(request):
    path = request.config.getoption("--bench")
    if not path:
        pytest.skip("未指定台架配置（--bench config/bench.fake.yaml）")
    from fwci.hil.bench import Bench, load_bench_config

    instance = Bench(load_bench_config(path))
    instance.reset()
    yield instance
    instance.close()


@pytest.fixture
def dut(bench):
    bench.reset()
    yield bench.dut
    snapshot = json.dumps(bench.snapshot(), ensure_ascii=False, indent=2)
    try:
        import allure

        allure.attach(snapshot, name="台架现场快照", attachment_type=allure.attachment_type.JSON)
    except Exception:  # noqa: BLE001 - 没有 allure 时不影响用例
        pass
