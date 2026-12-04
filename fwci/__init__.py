"""fwci —— TM-SA100 / DTOF05 固件质量门禁工具包。

模块划分：
    config          读取 config/gate.yaml 与 config/allure.yml
    csource         极简 C 源码解析（去注释、宏、函数、结构体位域）
    firmware        把 Boot / App 两个工程当一个固件来查询
    flashmap        闪存分区表与地址判定
    crc32           CDB 协议使用的 CRC-32（与固件同参数）
    rules           静态检查规则
    contract        契约测试用的编码器（CDB 帧、版本、EEPROM 区）
    cppcheck        可选外部分析器
    allure_report   生成中文 + 自定义图标的 Allure 报告
    cli             命令行入口
"""

__version__ = "0.1.0"
