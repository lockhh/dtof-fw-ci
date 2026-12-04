#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "alarm_handle_sum.h"
#include "BL24C256.h"
#include "mpq_7920.h"
#include "control.h"
#include "timer.h"
#include "log.h"


const uint8_t pmic_alarm_addr1 = 0x27;
const uint8_t pmic_alarm_addr2 = 0x28;
const uint8_t pmic_alarm_addr3 = 0x29;


uint32_t last_detect_time = 0;
uint32_t last_clear_time = 0;
const uint32_t detect_period = 100;
const uint32_t clear_period = 1000;


Alarm_Manage_Typedef g_alarm_list[FaultMax] = 
{
    [FaultOfMcuSevereHighTemp] = {
        .alarm_id = FaultOfMcuSevereHighTemp,
        .alarm_generate = board_severe_high_temp_monitor,
        .alarm_clear = board_severe_high_temp_alarm_clear
    },

    [FaultOfMcuLowTemp] = {
        .alarm_id = FaultOfMcuLowTemp,
        .alarm_generate = board_low_temp_monitor,
        .alarm_clear = board_low_temp_alarm_clear
    },

    [FaultOfMcuHighTemp] = {
        .alarm_id = FaultOfMcuHighTemp,
        .alarm_generate = board_high_temp_monitor,
        .alarm_clear = board_high_temp_alarm_clear
    },

    [FaultOfMcuFlashEraseErr] = {
        .alarm_id = FaultOfMcuFlashEraseErr,
        .alarm_generate = mcu_flash_erase_monitor,
        .alarm_clear = mcu_flash_erase_alarm_clear
    },

    [FaultOfMcuFlashWriteErr] = {
        .alarm_id = FaultOfMcuFlashWriteErr,
        .alarm_generate = mcu_flash_write_monitor,
        .alarm_clear = mcu_flash_write_alarm_clear
    },

    [FaultOfMcuSpadReadErr] = {
        .alarm_id = FaultOfMcuSpadReadErr,
        .alarm_generate = mcu_spad_read_monitor,
        .alarm_clear = mcu_spad_read_alarm_clear
    },

    [FaultOfMcuSpadWriteErr] = {
        .alarm_id = FaultOfMcuSpadWriteErr,
        .alarm_generate = mcu_spad_write_monitor,
        .alarm_clear = mcu_spad_write_alarm_clear
    },

    [FaultOfMcuLddReadErr] = {
        .alarm_id = FaultOfMcuLddReadErr,
        .alarm_generate = mcu_ldd_read_monitor,
        .alarm_clear = mcu_ldd_read_alarm_clear
    },

    [FaultOfMcuLddWriteErr] = {
        .alarm_id = FaultOfMcuLddWriteErr,
        .alarm_generate = mcu_ldd_write_monitor,
        .alarm_clear = mcu_ldd_write_alarm_clear
    },

    [FaultOfMcuVoltage5V5General] = {
        .alarm_id = FaultOfMcuVoltage5V5General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltage5V5Severe] = {
        .alarm_id = FaultOfMcuVoltage5V5Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageLdd5V1General] = {
        .alarm_id = FaultOfMcuVoltageLdd5V1General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageLdd5V1Severe] = {
        .alarm_id = FaultOfMcuVoltageLdd5V1Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageSenN20V1General] = {
        .alarm_id = FaultOfMcuVoltageSenN20V1General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageSenN20V1Severe] = {
        .alarm_id = FaultOfMcuVoltageSenN20V1Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageSen1V81General] = {
        .alarm_id = FaultOfMcuVoltageSen1V81General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageSen1V81Severe] = {
        .alarm_id = FaultOfMcuVoltageSen1V81Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageSen3V31General] = {
        .alarm_id = FaultOfMcuVoltageSen3V31General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageSen3V31Severe] = {
        .alarm_id = FaultOfMcuVoltageSen3V31Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageVccLdGeneral] = {
        .alarm_id = FaultOfMcuVoltageVccLdGeneral,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageVccLdSevere] = {
        .alarm_id = FaultOfMcuVoltageVccLdSevere,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageAvdd11PllGeneral] = {
        .alarm_id = FaultOfMcuVoltageAvdd11PllGeneral,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageAvdd11PllSevere] = {
        .alarm_id = FaultOfMcuVoltageAvdd11PllSevere,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltage12VGeneral] = {
        .alarm_id = FaultOfMcuVoltage12VGeneral,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltage12VSevere] = {
        .alarm_id = FaultOfMcuVoltage12VSevere,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuVoltageAvdd111General] = {
        .alarm_id = FaultOfMcuVoltageAvdd111General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageAvdd111Severe] = {
        .alarm_id = FaultOfMcuVoltageAvdd111Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

     [FaultOfMcuVoltageDvdd111General] = {
        .alarm_id = FaultOfMcuVoltageDvdd111General,
        .alarm_generate = adc_general_alarm_monitor,
        .alarm_clear = adc_general_alarm_clear
    },

    [FaultOfMcuVoltageDvdd111Severe] = {
        .alarm_id = FaultOfMcuVoltageDvdd111Severe,
        .alarm_generate = adc_severe_alarm_monitor,
        .alarm_clear = adc_severe_alarm_clear
    },

    [FaultOfMcuPmicReadErr] = {
        .alarm_id = FaultOfMcuPmicReadErr,
        .alarm_generate = mcu_pmic_read_monitor,
        .alarm_clear = mcu_pmic_read_alarm_clear
    },

     [FaultOfMcuI2cErr] = {
        .alarm_id = FaultOfMcuI2cErr,
        .alarm_generate = mcu_iic_ctrl_monitor,
        .alarm_clear = mcu_iic_alarm_clear
    },

    [FaultOfMcuNmiErr] = {
        .alarm_id = FaultOfMcuNmiErr,
        .alarm_generate = mcu_nmi_monitor,
        .alarm_clear = mcu_nmi_alarm_clear
    },

    [FaultOfMcuModuleInitErr] = {
        .alarm_id = FaultOfMcuModuleInitErr,
        .alarm_generate = mcu_init_status_monitor,
        .alarm_clear = mcu_init_alarm_clear
    },

    [FaultOfMcuChipSevereHighTemp] = {
        .alarm_id = FaultOfMcuChipSevereHighTemp,
        .alarm_generate = chip_severe_high_temp_monitor,
        .alarm_clear = chip_severe_high_temp_alarm_clear
    },

    [FaultOfMcuChipHighTemp] = {
        .alarm_id = FaultOfMcuChipHighTemp,
        .alarm_generate = chip_high_temp_monitor,
        .alarm_clear = chip_high_temp_alarm_clear
    },

    [FaultOfMcuChipLowTemp] = {
        .alarm_id = FaultOfMcuChipLowTemp,
        .alarm_generate = chip_low_temp_monitor,
        .alarm_clear = chip_low_temp_alarm_clear
    },

    [FaultOfPmicBuck1] = {
        .alarm_id = FaultOfPmicBuck1,
        .alarm_generate = pmic_pgbuck1_alarm_monitor,
        .alarm_clear = clear_pmic_pgbuck1_alarm
    },

    [FaultOfPmicBuck2] = {
        .alarm_id = FaultOfPmicBuck2,
        .alarm_generate = pmic_pgbuck2_alarm_monitor,
        .alarm_clear = clear_pmic_pgbuck2_alarm
    },

    [FaultOfPmicBuck3] = {
        .alarm_id = FaultOfPmicBuck3,
        .alarm_generate = pmic_pgbuck3_alarm_monitor,
        .alarm_clear = clear_pmic_pgbuck3_alarm
    },

    [FaultOfPmicBuck4] = {
        .alarm_id = FaultOfPmicBuck4,
        .alarm_generate = pmic_pgbuck4_alarm_monitor,
        .alarm_clear = clear_pmic_pgbuck4_alarm
    },

    [FaultOfPmicOverTemp] = {
        .alarm_id = FaultOfPmicOverTemp,
        .alarm_generate = pmic_otempp_alarm_monitor,
        .alarm_clear = clear_pmic_otempp_alarm
    },

    [FaultOfPmicChipTemp] = {
        .alarm_id = FaultOfPmicChipTemp,
        .alarm_generate = pmic_otwarning_alarm_monitor,
        .alarm_clear = clear_pmic_otwarning_alarm
    },
};

//告警监控
void alarm_all_detect(void);
//告警清除
void alarm_all_clear(void);

/* 已无 I2C SPAD/LDD：跳过旧芯片读写、帧同步；NMI 在循环外单独跑 */
static uint8_t mcu_fault_should_skip(uint8_t i)
{
    if(i == FaultOfMcuNmiErr) {
        return 1U;
    }
    if((i >= FaultOfMcuSpadReadErr) && (i <= FaultOfMcuLddWriteErr)) {
        return 1U;
    }
    if(i == FaultOfMcuFsyncErr) {
        return 1U;
    }
    return 0U;
}

void mcu_alarm_detect(void)
{
    uint8_t i;

    for(i = FaultOfMcuSevereHighTemp; i <= FaultOfMcuChipLowTemp; i++)
    {
        uint8_t mcu_alarm_bit_val;

        if(mcu_fault_should_skip(i) != 0U) {
            continue;
        }

        mcu_alarm_bit_val = fault_check(i);

        if((g_alarm_list[i].alarm_generate != NULL) && (mcu_alarm_bit_val == BIT_VAL0))
        {
            g_alarm_list[i].alarm_generate(i);
        }
    }

    mcu_nmi_monitor(FaultOfMcuNmiErr);
}

void mcu_alarm_clear(void)
{
    uint8_t i;

    for(i = FaultOfMcuSevereHighTemp; i <= FaultOfMcuChipLowTemp; i++)
    {
        uint8_t mcu_alarm_bit_val;

        if(mcu_fault_should_skip(i) != 0U) {
            continue;
        }

        mcu_alarm_bit_val = fault_check(i);

        if((g_alarm_list[i].alarm_clear != NULL) && (mcu_alarm_bit_val == BIT_VAL1))
        {
            g_alarm_list[i].alarm_clear(i);
        }
    }

    mcu_nmi_alarm_clear(FaultOfMcuNmiErr);
}

void pmic_alarm_detect(void)
{
    uint8_t reg_0x27_val = 0;
    uint8_t reg_0x28_val = 0;
    uint8_t reg_0x29_val = 0;

    bool read_0x27_res = pmic_read_a_byte(pmic_alarm_addr1, &reg_0x27_val);
    if(!read_0x27_res)
    {
        return;
    }
    reg_0x27_val = ~reg_0x27_val;
    
    bool read_0x28_res = pmic_read_a_byte(pmic_alarm_addr2, &reg_0x28_val);
    if(!read_0x28_res)
    {
        return;
    }

    bool read_0x29_res = pmic_read_a_byte(pmic_alarm_addr3, &reg_0x29_val);
    if(!read_0x29_res)
    {
        return;
    }

    // 定义目标uint16_t变量，用于拼接最终结果 bit0~bit7    0x027寄存器的全部8位,bit8 0x29寄存器的bit2,bit12~bit15 0x28寄存器的bit4~bit7
    

    // 步骤1：填充bit0~bit7（直接赋值，因为reg_0x27_val刚好8位）
    reg_pmic_val |= (uint16_t)reg_0x27_val;  // 等价于 reg_pmic_val = reg_0x27_val;

    // 步骤2：提取0x29寄存器的bit2，移到bit8位并填充
    // 1. 提取bit2：用&0x04（二进制00000100）保留bit2，其余位清0
    uint8_t reg_29_bit2 = reg_0x29_val & 0x04;
    // 2. 左移6位：将bit2移到bit8位置（2+6=8），再转换为uint16_t避免溢出
    reg_pmic_val |= (uint16_t)(reg_29_bit2 << 6);

    // 步骤3：提取0x28寄存器的bit4~bit7，移到bit12~bit15位并填充
    // 1. 提取bit4~bit7：用&0xF0（二进制11110000）保留高4位，其余位清0
    uint8_t reg_28_bit4_7 = reg_0x28_val & 0xF0;
    // 2. 左移8位：将bit4~bit7移到bit12~bit15位置（4+8=12，7+8=15）
    reg_pmic_val |= (uint16_t)(reg_28_bit4_7 << 8);


    pmic_alarm_register.pgbuck1_alarm = reg_0x27_val & 0x01;
    pmic_alarm_register.pgbuck2_alarm = reg_0x27_val & 0x02;
    pmic_alarm_register.pgbuck3_alarm = reg_0x27_val & 0x04;
    pmic_alarm_register.pgbuck4_alarm = reg_0x27_val & 0x08;
    pmic_alarm_register.otempp_alarm = reg_pmic_val & 0x4000;
    pmic_alarm_register.otwarning_alarm = reg_pmic_val & 0x8000;

    if(pmic_alarm_register.pgbuck1_alarm || pmic_alarm_register.pgbuck2_alarm || pmic_alarm_register.pgbuck3_alarm
    || pmic_alarm_register.pgbuck4_alarm || pmic_alarm_register.otempp_alarm || pmic_alarm_register.otwarning_alarm)
    {
        for(uint8_t i = FaultOfPmicBuck1; i <= FaultOfPmicChipTemp; i++)
        {
            uint8_t pmic_alarm_bit_val = fault_check(i);
            
            if(g_alarm_list[i].alarm_generate != NULL && pmic_alarm_bit_val == BIT_VAL0)
            {
                g_alarm_list[i].alarm_generate(i);  //遍历调用pmic告警监测函数
            }   
            else
            {
                //do nothing
            }
        }
    }
    else
    {
        pgbuck1_alarm_cnt = 0;
        pgbuck2_alarm_cnt = 0;
        pgbuck3_alarm_cnt = 0;
        pgbuck4_alarm_cnt = 0;
        otempp_alarm_cnt = 0;
        otwarning_alarm_cnt = 0;
    }

    mpq7920_write_reg(MPQ_I2C_ADDRESS, pmic_alarm_addr2, (reg_0x28_val | 0xC0));
}


void pmic_alarm_clear(void)
{
    uint8_t reg_0x27_val = 0;
    uint8_t reg_0x28_val = 0;
    uint8_t reg_0x29_val = 0;
    
    bool read_pmic_addr1_res = read_pmic_addr1_res = pmic_read_a_byte(pmic_alarm_addr1, &reg_0x27_val);
    if(!read_pmic_addr1_res)
    {
        return;
    }
    reg_0x27_val = ~reg_0x27_val;

    
    bool read_pmic_addr2_res = read_pmic_addr2_res = pmic_read_a_byte(pmic_alarm_addr2, &reg_0x28_val);
    if(!read_pmic_addr2_res)
    {
        return;
    }

    
    bool read_pmic_addr3_res = read_pmic_addr3_res = pmic_read_a_byte(pmic_alarm_addr3, &reg_0x29_val);
    if(!read_pmic_addr3_res)
    {
        return;
    }

    // 定义目标uint16_t变量，用于拼接最终结果 bit0~bit7    0x027寄存器的全部8位,bit8 0x29寄存器的bit2,bit12~bit15 0x28寄存器的bit4~bit7

    // 步骤1：填充bit0~bit7（直接赋值，因为reg_0x27_val刚好8位）
    reg_pmic_val |= (uint16_t)reg_0x27_val;  // 等价于 reg_pmic_val = reg_0x27_val;

    // 步骤2：提取0x29寄存器的bit2，移到bit8位并填充
    // 1. 提取bit2：用&0x04（二进制00000100）保留bit2，其余位清0
    uint8_t reg_29_bit2 = reg_0x29_val & 0x04;
    // 2. 左移6位：将bit2移到bit8位置（2+6=8），再转换为uint16_t避免溢出
    reg_pmic_val |= (uint16_t)(reg_29_bit2 << 6);

    // 步骤3：提取0x28寄存器的bit4~bit7，移到bit12~bit15位并填充
    // 1. 提取bit4~bit7：用&0xF0（二进制11110000）保留高4位，其余位清0
    uint8_t reg_28_bit4_7 = reg_0x28_val & 0xF0;
    // 2. 左移8位：将bit4~bit7移到bit12~bit15位置（4+8=12，7+8=15）
    reg_pmic_val |= (uint16_t)(reg_28_bit4_7 << 8);


    pmic_alarm_register.pgbuck1_alarm = reg_0x27_val & 0x01;
    pmic_alarm_register.pgbuck2_alarm = reg_0x27_val & 0x02;
    pmic_alarm_register.pgbuck3_alarm = reg_0x27_val & 0x04;
    pmic_alarm_register.pgbuck4_alarm = reg_0x27_val & 0x08;
    pmic_alarm_register.otempp_alarm = reg_pmic_val & 0x4000;
    pmic_alarm_register.otwarning_alarm = reg_pmic_val & 0x8000;

    if(!pmic_alarm_register.pgbuck1_alarm || !pmic_alarm_register.pgbuck2_alarm || !pmic_alarm_register.pgbuck3_alarm
    || !pmic_alarm_register.pgbuck4_alarm || !pmic_alarm_register.otempp_alarm || !pmic_alarm_register.otwarning_alarm)
    {
        for(uint8_t i = FaultOfPmicBuck1; i <= FaultOfPmicChipTemp; i++)
        {
            uint8_t pmic_alarm_bit_val = fault_check(i);
            
            if(g_alarm_list[i].alarm_clear != NULL && pmic_alarm_bit_val == BIT_VAL1)
            {
                g_alarm_list[i].alarm_clear(i);  //遍历调用pmic告警监测函数
            }   
            else
            {
                //do nothing
            }
        }
    }
    else
    {
        pgbuck1_alarm_clear_cnt = 0;
        pgbuck2_alarm_clear_cnt = 0;
        pgbuck3_alarm_clear_cnt = 0;
        pgbuck4_alarm_clear_cnt = 0;
        otempp_alarm_clear_cnt = 0;
        otwarning_alarm_clear_cnt = 0;
    }

    mpq7920_write_reg(MPQ_I2C_ADDRESS, pmic_alarm_addr2, (reg_0x28_val | 0xC0)); 
}


void alarm_all_detect(void)
{
    pmic_alarm_detect();
    mcu_alarm_detect();  
}

void alarm_all_clear(void)
{   
    pmic_alarm_clear();
    mcu_alarm_clear(); 
}



void alarm_handler_total(void)
{
    alarm_log_union_t alarm_log = {0};
    uint32_t current_time = get_1ms_counter();

    e2p_write_status = E2P_WRITE_IDLE;

    if(current_time - last_clear_time >= clear_period)
    {
        alarm_all_clear(); //每隔1000ms执行一次

        last_clear_time = current_time;
    }   

    if(current_time - last_detect_time >= detect_period)
    {
        alarm_all_detect(); //每隔100ms执行一次
        
        last_detect_time = current_time;
    }

    if(e2p_write_status == E2P_WRITE_IDLE && s_alarm_container.count)
    {
        alarm_container_get_highest(&alarm_log);

        write_alarmlog_to_eeprom(&alarm_log, single_alarm_log_len);
    }

    memcpy(&(iic1_register_map.error_status_register_map.module_primary_alarm_summary_register_1), &(reg_contents.module_primary_alarm_summary_register_1), 
            sizeof(error_status_internal_reg_m)-offsetof(error_status_internal_reg_m, module_primary_alarm_summary_register_1));

    alarm_detail_i2c_refresh_flags();
}


uint8_t read_0x2000_buf[8] = {0};

uint8_t read_0x2040_buf[16] = {0};
uint8_t read_0x2050_buf[16] = {0};
uint8_t read_0x2060_buf[16] = {0};
uint8_t read_0x2070_buf[16] = {0};
uint8_t read_0x2080_buf[16] = {0};
uint8_t read_0x2090_buf[16] = {0};
uint8_t read_0x20A0_buf[16] = {0};
uint8_t read_0x20B0_buf[16] = {0};
uint8_t read_0x20C0_buf[16] = {0};
uint8_t read_0x20D0_buf[16] = {0};
uint8_t read_0x20E0_buf[16] = {0};
uint8_t read_0x20F0_buf[16] = {0};
uint8_t read_0x2100_buf[16] = {0};
uint8_t read_0x2110_buf[16] = {0};
uint8_t read_0x2120_buf[16] = {0};
uint8_t read_0x2130_buf[16] = {0};
uint8_t read_0x2140_buf[16] = {0};
uint8_t read_0x2150_buf[16] = {0};
uint8_t read_0x2160_buf[16] = {0};
uint8_t read_0x2170_buf[16] = {0};
uint8_t read_0x2180_buf[16] = {0};
uint8_t read_0x2190_buf[16] = {0};
uint8_t read_0x21A0_buf[16] = {0};
uint8_t read_0x21B0_buf[16] = {0};
uint8_t read_0x21C0_buf[16] = {0};
uint8_t read_0x21D0_buf[16] = {0};
uint8_t read_0x21E0_buf[16] = {0};
uint8_t read_0x21F0_buf[16] = {0};


static uint16_t start_addr = 0x2040;
void read_from_eeprom_test(void)
{

    //delay_1ms(3);
    e2p_read(0x2040, read_0x2040_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2050, read_0x2050_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2060, read_0x2060_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2070, read_0x2070_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2080, read_0x2080_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2090, read_0x2090_buf, 16);
    //delay_1ms(3);
    e2p_read(0x20A0, read_0x20A0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x20B0, read_0x20B0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x20C0, read_0x20C0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x20D0, read_0x20D0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x20E0, read_0x20E0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x20F0, read_0x20F0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2100, read_0x2100_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2110, read_0x2110_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2120, read_0x2120_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2130, read_0x2130_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2140, read_0x2140_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2150, read_0x2150_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2160, read_0x2160_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2170, read_0x2170_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2180, read_0x2180_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2190, read_0x2190_buf, 16);
    //delay_1ms(3);
    e2p_read(0x21A0, read_0x21A0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x21B0, read_0x21B0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x21C0, read_0x21C0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x21D0, read_0x21D0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x21E0, read_0x21E0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x21F0, read_0x21F0_buf, 16);
    //delay_1ms(3);
    e2p_read(0x2000, read_0x2000_buf, 8);


/*
    uint8_t write_val_1[8] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    e2p_write(0x2000, write_val_1, 8);


    uint8_t write_val[32] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
    };

    for(int i = 0; i < 63; i ++)
    {
        e2p_write(start_addr, write_val, 32);
        start_addr += 0x20;
    }
*/
}

uint8_t read_0xC002_buf[2] = {0};
void read_oplog_test(void)
{
    e2p_read(0xC002, read_0xC002_buf, 2);

/*
    static uint16_t op_log_start_addr = 0xC040;
    uint8_t write_val_1[8] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    e2p_write(0xC000, write_val_1, 8);


    uint8_t write_val[32] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
    };

    for(int i = 0; i < 382; i ++)
    {
        e2p_write(op_log_start_addr, write_val, 32);
        op_log_start_addr += 0x20;
    }
*/
}
