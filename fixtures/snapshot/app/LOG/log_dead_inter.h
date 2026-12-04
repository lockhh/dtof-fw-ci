#ifndef __LOG_DEAD_INTER_H__
#define __LOG_DEAD_INTER_H__

#include <stdint.h>
#include <stdbool.h>
#include "log_dead.h"

#define MAX_ASSERT_LEN 128
#define LIMIT_FILE_NAME_LENGTH 64

#define E2P_DEAD_LOG_FORMAT_VERSION_ADDR (0xF000)
#define E2P_DEAD_LOG_WRITE_POINTER_ADDR  (0xF002)
#define E2P_DEAD_LOG_READ_POINTER_ADDR   (0xF004)
#define E2P_DEAD_LOG_COUNTER_ADDR        (0xF006)
#define MIN_E2P_DEAD_LOG_WRITE           (0xF040)
#define MAX_E2P_DEAD_LOG_WRITE           (0xFEC0)

#define SINGLE_E2P_DEAD_LOG_LENGTH       (0x100)
#define E2P_DEAD_LOG_TYPE                (0x04)

#define LOG_VERSION_NO                   (0x0704)
#define EXCEPTION_LOG_TYPE               (0x04)

#define MIN_SP_VALUE                     (0x20002000)
#define MAX_SP_VALUE                     (0x20005000)

#define GET_R0() ({ \
    uint32_t r0; \
    __ASM volatile("mov %0, r0" : "=r"(r0)); \
    r0; \
})

#define GET_R1() ({ \
    uint32_t r1; \
    __ASM volatile("mov %0, r1" : "=r"(r1)); \
    r1; \
})

#define GET_R2() ({ \
    uint32_t r2; \
    __ASM volatile("mov %0, r2" : "=r"(r2)); \
    r2; \
})

#define GET_R3() ({ \
    uint32_t r3; \
    __ASM volatile("mov %0, r3" : "=r"(r3)); \
    r3; \
})

#define GET_R4() ({ \
    uint32_t r4; \
    __ASM volatile("mov %0, r4" : "=r"(r4)); \
    r4; \
})

#define GET_R5() ({ \
    uint32_t r5; \
    __ASM volatile("mov %0, r5" : "=r"(r5)); \
    r5; \
})

#define GET_LR() ({ \
    uint32_t lr; \
    __ASM volatile("mov %0, lr" : "=r"(lr)); \
    lr; \
})

#define GET_PC() ({ \
    uint32_t pc; \
    __ASM volatile("mov %0, pc" : "=r"(pc)); \
    pc; \
})

#define GET_PSR() ({ \
    uint32_t psr; \
    __ASM volatile("mrs %0, psr" : "=r"(psr)); \
    psr; \
})

#define GET_MSP() ({ \
    uint32_t msp; \
    __ASM volatile("mrs %0, msp" : "=r"(msp)); \
    msp; \
})

#define GET_PSP() ({ \
    uint32_t psp; \
    __ASM volatile("mrs %0, psp" : "=r"(psp)); \
    psp; \
})

#define GET_XPSR() ({ \
    uint32_t xpsr; \
    __ASM volatile("mrs %0, xpsr" : "=r"(xpsr)); \
    xpsr;\
})

#define GET_ALL_REGISTERS(pc, msp, r0, r1, r2, r3, r4, r5, lr, xpsr) ({ \
    pc = GET_PC(); \
    msp = GET_MSP(); \
    r0 = GET_R0(); \
    r1 = GET_R1(); \
    r2 = GET_R2(); \
    r3 = GET_R3(); \
    r4 = GET_R4(); \
    r5 = GET_R5(); \
    lr = GET_LR(); \
    xpsr = GET_XPSR(); \
})

#pragma pack(push,1)
typedef struct dead_log_struct
{
    uint32_t MagicNum;
    uint8_t Log_type;
    uint16_t version_no;
    uint32_t time;
    uint8_t opcode;
    uint8_t reset_type;
    uint8_t assert_expr[11];
    char assert_file_name[32];
    uint32_t assert_file_lineno;
    uint32_t pc_reg;
    uint32_t msp_reg;
    uint32_t r0_to_r5_reg[6];
    uint32_t lr_reg;
    uint32_t xpsr_reg;
    uint8_t stack_val[112];
    uint32_t app_check_sum;
    uint32_t power_on_cnt;   /* = Flash app_cnt（原 reserve[4]） */
    uint32_t crc;
} dead_log_t;
#pragma pack(pop)

void write_dead_log_assert_header(const char *expr, dead_log_t* log, char* short_file, uint32_t file_len, int line);
void write_dead_log_common_header(dead_log_t* log, uint8_t reset_type);
bool judge_if_it_need_to_write_dead_log(const char *expr, dead_log_t* log, char* short_file, uint32_t file_len, int line);
uint32_t calculate_app_checksum(void);

#endif
