/*!
    \file    main.c
    \brief   GD32A503C_START borad test project

    \version 2025-01-03
*/
#include "stdio.h"
#include "gd32a50x.h"
#include "gd32a50x_gpio.h"
#include "systick.h"
#include "adc.h"
#include "i2c.h"
#include "mpq_7920.h"
#include "timer.h"
#include "control.h"
#include "gpio.h"
#include "exti.h"
#include "adc.h"
#include "ntc.h"
#include "bl24c256.h"
#include "bootloader.h"
#include "cdb.h"
#include "alarm_handle_sum.h"
#include "board_hw_config.h"
#include "log.h"
#if ENABLE_SG_UART
#include "sg_config.h"
#include "sg_api.h"
#include "sg_alarm.h"
#include "sg_fw_upgrade.h"
#include "sg_uart_driver.h"
/* TODO(cleanup): 联调同步保底路径，量产 SG_SPAD_CFG_USE_SYNC=0 后可删整段 */
#if SG_SPAD_CFG_USE_SYNC
#include "sg_api_sync.h"
#endif
#endif
#define DATAFLASH_ENABLE_FLAG_ADDR_FOR_BUGFIX   (*(volatile uint32_t *)0x40022068)//选项字节1的基地址，用于判断dataflash是否使能
//#define BOOT_DELAY_TIME_FOR_BUGFIX              (*(volatile uint32_t *)0x080050b4)//BOOT等待时间查询
//#define READ_RUN_TIME     ( *(uint32_t*)0x08005016)

#if ENABLE_SG_UART
volatile uint8_t g_spad_cfg_applied = 0U;
sg_spad_config_t g_spad_cfg;
volatile uint32_t g_spad_cfg_dirty = 0U; /* IIC 改项后 OR 对应 SG_SPAD_DIRTY_* */
#endif

int main(void)
{
    iic1_register_map.error_status_register_map.module_work_status=0x00;
    SCB->VTOR=0x08006000;
    cdb_answer_refresh(0x00,0x00,0x0010);//刷新跳转状态为忙，跳转0x0010读为忙
    systick_config();
    system_init();
#if ENABLE_SG_UART
    (void)sg_api_init();
    sg_spad_config_init_default(&g_spad_cfg);
    g_spad_cfg_applied = 0U;

    /* pin_init 已拉低 SPAD 复位；USART 就绪后再释放，主循环做握手/配置 */
    delay_1ms(SPAD_RST_HOLD_MS);
    SPAD_RST_SET;
    sg_api_link_handshake_reset();

/* TODO(cleanup): 联调同步 handshake/apply，异步主路径验证完后删除 */
#if SG_SPAD_CFG_USE_SYNC
    if(sg_api_link_handshake_wait(0U) == SG_OK) {
        if(sg_api_apply_spad_config_sync(&g_spad_cfg) == SG_OK) {
            g_spad_cfg_applied = 1U;
            write_apply_cfg_result(0U, 0U);
        }
    }
#endif
#endif
    static volatile uint32_t last_ms_tick = 0;
		/* 本板 MCU 自升级备份区检测（非对端 SPAD OTA） */
		//backup_detect();
//    if((DATAFLASH_ENABLE_FLAG_ADDR_FOR_BUGFIX==0xffff8ff0)&&(BOOT_DELAY_TIME_FOR_BUGFIX!=0x01))
//    {
//        flash_write_4_byte(0x080050b4,0x01);//在boot中多等待100ms,适配新boot
//    }
    while(1)
    {
#if ENABLE_SG_UART
        sg_api_poll();

        /* 升级优先：每圈读 0x5520 魔数（正式路径，勿当联调删）
         * AAAABBBB→首次烧录(Boot，不握手；全新板产线预置/CDB 勾选仅Boot)
         * AABBCCDD→固件更新(APP，须先握手；对端已有 APP 时 OTA)
         * CDB 只 arm(写 size+魔数)，真正 UART 升级靠本轮询 */
        sg_try_upgrade_from_flash_flag();

        /* TODO(cleanup): Flash 魔数触发 0x0136，联调用；改 CDB/I2C 后删 */
        /* 0x08005580=0xDDDDDDDD → CMD_CLEAR_USER_FLASH_FLAG，应答 OK 后清标志 */
        sg_try_clear_user_flash_flag_from_flash();

        /* TODO(cleanup): 告警周期查询+落盘联调，量产关宏后可删调用与实现 */
        /* SG_ALARM_QUERY_PERIODIC_ENABLE=1：每 1s 查对端告警并落盘 */
        sg_alarm_query_poll();

        /* 八通道：SPAD/LDD 温度走 0x0145，约 2s 一次；与告警共用 dispatcher */
        sg_api_tm_v2_temp_poll();

        /* 升级魔数有效时 bus_busy=true：跳过握手/配置，UART 让给升级 */
        if(!sg_fw_upgrade_bus_busy()) {
            if(sg_api_link_handshake_poll()) {
                /* 精简配置：停流 → TH_CAL K/Offset → Fire_Mode → 按 0x552D 决定是否启流 */
                if(g_spad_cfg_applied == 0U) {
                    sg_spad_cfg_status_t st = sg_api_apply_spad_config(&g_spad_cfg);
                    if(st == SG_SPAD_CFG_OK) {
                        g_spad_cfg_applied = 1U;
                        write_apply_cfg_result(0U, 0U);
                    } else if(st == SG_SPAD_CFG_FAIL) {
                        g_spad_cfg_applied = 2U;
                        write_apply_cfg_result(1U, (uint8_t)sg_api_get_apply_fail_step());
                    }
                }
            }
            if(g_spad_cfg_applied == 1U) {
                (void)sg_api_spad_dirty_poll(&g_spad_cfg, &g_spad_cfg_dirty);
            }
        }
#endif
        mcu_wake_check();   
				
        cdb_excute();   //尽量往上放，在跳转到该程序的时候能够优先执行    
        i2c1_control_execute();
				
        if(run_time.time_ms_count - last_ms_tick >= 100)
        {
            adc_change_voltage();
            last_ms_tick = run_time.time_ms_count;
        }
        sync_sinal_output();
        temperature_process();
        change_config();
        pass_through_process();
        if(cob.flag_of_cob_query==1)
        {
            cob_fuction_verify();
            cob.flag_of_cob_query=0;
        }
        flash_excute();
        state_queiry();
        /* TODO(cleanup): 故障注入联调，量产保持宏=0；验证完可删宏与 ALARM 注入文件 */
        #if ENABLE_FAULT_INJECTION_TEST
        // fault_injection_test();
        #endif

        liadr_message_write();                      
        open_or_shut_repair_fuction();
        e2p_pass_through_process();
        /* 本板故障：100ms 检测 / 1000ms 清除，边沿写入 EEPROM 故障环 */
        alarm_handler_total();
        /* 性能日志：不跟告警检测绑在一起；handler 写环时会置 BUSY，本圈性能日志让路 */
        collect_per_log();
        bank_control();
        fwdgt_counter_reload();  //feed watchdog
    }
}
