#ifndef SYSTICK_H
#define SYSTICK_H

/*
 * 桩：app/systick.h（真实文件是 GD32 官方 systick 驱动头）。
 * log_base.c 只用到 delay_1ms()。
 */

#include <stdint.h>

void delay_1ms(uint32_t count);

#endif /* SYSTICK_H */
