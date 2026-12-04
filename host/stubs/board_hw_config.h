#ifndef BOARD_HW_CONFIG_H
#define BOARD_HW_CONFIG_H

/*
 * 桩：app/board_hw_config.h 的最小版本。
 *
 * 真实头默认 ENABLE_SG_UART=1，此时 log_base.c 会 #include "sg_api.h"
 * 并调用 sg_api_poll()。主机测试不需要对端 MCU，置 0 即可把 SG 相关
 * 依赖整段裁掉（见 log_base.c 第 5~14 行）。
 *
 * 注意：必须在任何包含之前定义，真实头里是 #ifndef 保护，因此这里
 * 直接给出 0 的固定值，测试环境不提供"打开 SG"的开关。
 */

#define ENABLE_SG_UART  0

#endif /* BOARD_HW_CONFIG_H */
