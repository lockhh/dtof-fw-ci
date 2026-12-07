> 本文件由 `config/gate.yaml` 的 `defects:` 基线清单驱动。门禁不会因为这些问题变红，
> 但它们在代码里真实存在，所以单独开单跟踪。
>
> 修好之后要做三件事：删除 `config/gate.yaml` 里对应的基线条目、确认
> `tests/test_static.py` 里那条 `xfail(strict=True)` 转为正常通过、然后跑一次
> `python -m fwci.cli gate` 确认仍是绿的。

| 项 | 值 |
|---|---|
| 缺陷编号 | `{{ id }}` |
| 规则 | `{{ rule }}` |
| 位置 | `{{ file }}`{% if line %} 第 {{ line }} 行{% endif %}{% if match %}（匹配 `{{ match }}`）{% endif %} |

**现象**

{{ note }}

**影响**

{{ impact }}

**验收标准**

- [ ] 该规则在 `{{ file }}` 上不再命中
- [ ] 删除 `config/gate.yaml` 中 `{{ id }}` 这条基线
- [ ] `python -m fwci.cli gate` 全绿，且对应 `xfail` 用例转为 `passed`
- [ ] 若属于 Boot / App 双份代码，同步检查另一侧是否有同样问题

---

<sub>由 `tools/open_baseline_issues.py` 生成 · 报告：https://lockhh.github.io/dtof-fw-ci/</sub>
