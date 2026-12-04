#ifndef GD32A50X_H
#define GD32A50X_H

/*
 * 桩：GD32A50x 厂商头文件（真实文件位于固件工程的 MDK/EWARM 依赖里）。
 *
 * 目的：被测源码（bootloader.h 等）会 #include "gd32a50x.h"，而真实的
 * CMSIS 头会牵出整条外设寄存器链，主机上既编不过也没意义。
 * 用 -I host/stubs 把这个同名文件放在搜索路径最前面，即可"顶掉"它。
 *
 * 只保留被测代码真正用到的类型/宏，不模拟任何寄存器。
 */

#include <stdint.h>

/* 厂商头里的 __IO / __I / __O 修饰符 */
#define __IO volatile
#define __I  volatile const
#define __O  volatile

typedef volatile uint8_t  vu8;
typedef volatile uint16_t vu16;
typedef volatile uint32_t vu32;

#endif /* GD32A50X_H */
