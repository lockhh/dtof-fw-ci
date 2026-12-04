/*!
    \file    main.c
    \brief   GD32A503C_START borad test project

    \version 2025-01-03
*/
#include "stdio.h"
#include "gd32a50x.h"
#include "gd32a50x_gpio.h"
#include "systick.h"
#include "i2c.h"
#include "timer.h"
#include "gpio.h"
#include "bootloader.h"
#include "cdb.h"
#include "bl24c256.h"
#include "secure_boot.h"
#include "life_cnt.h"

/*!
    \brief      main function
    \param[in]  none
    \param[out] none
    \retval     none
*/
#define write_start  *(uint32_t*)APP_EXE_FLAG_ADDR
#define secure_boot_or_not *(uint32_t*)SECURE_VERIFY_EXE_FLAG_ADDR
/* A样试制：无包头/签名，关闭安全启动；量产具备签名流程后改为 1 */
#ifndef ENABLE_SECURE_BOOT
#define ENABLE_SECURE_BOOT  0
#endif
int cnt=0;
uint32_t JUMP_TIME=0;

int main(void)
{
    /* configure systick */
    systick_config();
		
		pin_init_config();
		// fwdgt_init(25600);
		i2c1_config();
	  timer1_config();
  	cdb_answer_refresh(0x00,0x00,0x0010);//刷新跳转状态，ECU复位指令
		
		
		delay_1ms(50);//这50ms留给OTA过程中ECU复位之后的读写刻痕
		if((uint8_t)WAIR_TIME>250)
		{
			JUMP_TIME=1000;
		}
		else
		{
			JUMP_TIME=((uint8_t)WAIR_TIME)*100;
		}

		cdb_control.cdb_boot_jump_addr=read_flash(APP_EXE_FLAG_ADDR);// 获取跳转地址
		/*
		 * Flash 三计数（与 App / 拓展 Boot 共用 0x08005640）：
		 * - 正常进 App：本处 boot_cnt++
		 * - 跳拓展 Boot(0x23000/0x28000)：本处不计，由拓展 Boot 计 boot+ota，避免同一次复位双计
		 * - 停留主 Boot 自刷(0x00000)：本处 boot+ota
		 */
		if((cdb_control.cdb_boot_jump_addr == 0x08023000UL) ||
		   (cdb_control.cdb_boot_jump_addr == 0x08028000UL)) {
			/* 交给拓展 Boot */
		} else if(cdb_control.cdb_boot_jump_addr == 0x08000000UL) {
			life_cnt_boot_on_por();
			life_cnt_boot_on_ota();
		} else {
			life_cnt_boot_on_por();
		}
		uint8_t iic1_enable_count=0;
		uint8_t start_pr_move_count=0;
		while(1)
		{
			if((cdb_control.cdb_boot_jump_addr==0x08000000)&&(ENABLE_SECURE_BOOT)&&(secure_boot_or_not==0xffff8f00)&&(start_pr_move_count==0))//当跳转目标为0x08000000(boot)起始地址时，直接打开IIC1,并拦截跳转
			{
				start_pr_move_count=1;
				cdb_control.cdb_boot_jump_addr=0x08028000;//boot端完成了刷写，直接跳转到开始地址
				st.ota_ok=OTA_NO_OK;
				flash_write_4_byte(0x08005400,0x08028000);//提前将启动地址偏至备用区域
				st.jump=4000;
			}
			cdb_excute();
			
			if((st.jump>3000)&&(iic1_enable_count==0)&&(st.ota_ok==OTA_OK))
			{			
						iic1_enable_count=1;//只开一次
						cdb_answer_refresh(0x00,0x00,0x0010);//刷新跳转状态
						st.ota_ok=OTA_NO_OK;
			}
			if((st.jump>JUMP_TIME)&&(st.ota_ok==OTA_OK))
			{
				if((ENABLE_SECURE_BOOT)&&(secure_boot_or_not==0xffff8f00))//执行安全启动
				{
					/* 
							APP2 为扩展 Boot（OTA 升级用）
					 * 仅对 APP1 做安全启动校验；失败则切换到 APP2 进行升级/修复
					 */
						
					if(cdb_control.cdb_boot_jump_addr==0x08006000)
					{
						if(secure_boot_verify(0x08006000) == false)//只在跳转商用app时进行安全启动校验
						{
							// APP1 不可信 → 跳转到（APP2）
							cdb_control.cdb_boot_jump_addr = 0x08028000;
						}	
					}
					else
					{
						if((cdb_control.cdb_boot_jump_addr!=0x08023000)&&(cdb_control.cdb_boot_jump_addr!=0x08028000))//当出现野指针时拉回来
						{
							// 跳转地址不可信→ 跳转到（APP2）
							cdb_control.cdb_boot_jump_addr = 0x08028000;
						}
					}
					//不阻拦0x08023000和0x08028000的跳转
					I2C_BOOT_JumpToApplication(cdb_control.cdb_boot_jump_addr);
					st.jump=4000;//跳转失败开IIC1
				}
				else
				{
//						uint32_t APP_ADDR;
//						APP_ADDR=read_flash(APP_EXE_FLAG_ADDR);
						/***兼容操作***/
						if((cdb_control.cdb_boot_jump_addr==0x08028000))//之前的模组中0x08028000和0x08023000为同一个含义
						{
							cdb_control.cdb_boot_jump_addr=0x08023000;//把备用版本在A样拉回扩展boot
						}
						if((cdb_control.cdb_boot_jump_addr!=0x08006000)&&(cdb_control.cdb_boot_jump_addr!=0x08023000))
						{
							cdb_control.cdb_boot_jump_addr=0x08006000;
						}
						I2C_BOOT_JumpToApplication(cdb_control.cdb_boot_jump_addr);	
						st.jump=4000;//跳转失败开IIC1
				}					
			}
			pass_through_process();
			e2p_pass_through_process();
			// fwdgt_counter_reload(); //feed watchdog
		}
}
