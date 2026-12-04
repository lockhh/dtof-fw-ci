#include "gpio.h"
#include "systick.h"
#include "control.h"
#include "bootloader.h"
#include "cdb.h"
#include "bl24c256.h"
#include "log.h"
void pin_init_config(void)
{
		rcu_periph_clock_enable(RCU_GPIOA);//A段管脚时钟使能
		rcu_periph_clock_enable(RCU_GPIOB);//A段管脚时钟使能
    rcu_periph_clock_enable(RCU_GPIOC);//C段管脚时钟使能
		rcu_periph_clock_enable(RCU_GPIOD);//D段管脚时钟使能
    rcu_periph_clock_enable(RCU_GPIOE);//E段管脚时钟使能
		 rcu_periph_clock_enable(RCU_GPIOF);//E段管脚时钟使能
	//I2C0：开漏空闲为高，先写 OCTL=1 再切 AF，避免总线被打低
	  gpio_bit_set(GPIOA, GPIO_PIN_10 | GPIO_PIN_11);
	  /* PA10 复用为 I2C0_SCL */
    gpio_af_set(GPIOA, GPIO_AF_3, GPIO_PIN_10);
    /* PA11 复用为 I2C0_SDA */
    gpio_af_set(GPIOA, GPIO_AF_3, GPIO_PIN_11);
    /* I2C模式设置 */
    gpio_mode_set(GPIOA, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_10 | GPIO_PIN_11);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, GPIO_PIN_10 | GPIO_PIN_11);

		
		/*  SPAD_RST_N_POR_1：表要求初始化默认输出低 */
		gpio_mode_set(GPIOE, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLDOWN, GPIO_PIN_5);
    gpio_output_options_set(GPIOE, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_5);
		
		/*  SPAD_BOOT_MODE：默认低 */
		gpio_mode_set(GPIOC, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLDOWN, GPIO_PIN_1);
    gpio_output_options_set(GPIOC, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_1);
		
		/*  MCU_WAKE_1：表要求默认输出低 */
		gpio_mode_set(GPIOA, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLDOWN, GPIO_PIN_1);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_1);
		

		/*  TX_HS_FT：PC11，输入，默认为高、低有效（DTOF05；03 的 PMIC_EN 已取消）  */
		gpio_mode_set(GPIOC, GPIO_MODE_INPUT, GPIO_PUPD_PULLUP, GPIO_PIN_11);
		
		/*  PMIC_PWRON_1：PB4，须保持高。OCTL 复位为 0，必须先写高再切输出  */
		PMIC_PWRON_SET;
		gpio_mode_set(GPIOB, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLUP, GPIO_PIN_4);
    gpio_output_options_set(GPIOB, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_4);

			/* MCU_SER_ERROR：表要求默认输出低 */
		gpio_mode_set(GPIOB, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLDOWN, GPIO_PIN_7);
    gpio_output_options_set(GPIOB, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_7);	
		
    //ADC_gpio_config
    // PA3配置为ADC0,Channel_11 检测 AVDD11_PLL
    gpio_mode_set(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_3);
    // PA4配置为ADC0,Channel_10 检测激光器高压电平 VCC_LD，每次打光前及打光后检测
    gpio_mode_set(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_4);
    // PC7配置为ADC0，Channel_8,检测激光器附近温度(NTC)
    gpio_mode_set(GPIOC, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_7);
		// PB1配置为ADC0，Channel_9,检测SEN_3V3_1
		gpio_mode_set(GPIOB, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_1);
		// PE10配置为ADC0，Channel_14,检测DVDD11_1_ADC信号
		gpio_mode_set(GPIOE, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_10);
		// PE11配置为ADC0，Channel_13,检测AVDD11_1_ADC信号
		gpio_mode_set(GPIOE, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_11);
		//PE12配置为ADC0，Channel_12,检测SEN_VBAT_12V_ADC信号
		gpio_mode_set(GPIOE, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_12);
		// PE13: ADC0_IN7, SEN_1V8_1_ADC
		gpio_mode_set(GPIOE, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_13);
		/* PB13: ADC0_IN5, N20V_DET_ADC_1（DTOF05 管脚表；旧注释误写为 CH3） */
		gpio_mode_set(GPIOB, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_13);
		/* PD9: ADC0_IN3, TX_5V_ADC（DTOF05 管脚表；旧注释误写为 CH5/LDD_5V） */
		gpio_mode_set(GPIOD, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_9);
		// PC10: ADC0_IN1, SEN_5V3_ADC
		gpio_mode_set(GPIOC, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_10);
		/* PE14 = ADC0_IN6，MPD_CURRENT_IN（硬件未接线时仍配置模拟口，留采样接口） */
		gpio_mode_set(GPIOE, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_14);
		
		gpio_mode_set(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_NONE, GPIO_PIN_0);

		/* MEAS_READY：PA7，GPIO 输入，3.3V，对接 SPAD（起流/可测握手；外触发发 fire 前可读） */
		gpio_mode_set(MEAS_READY_PORT, GPIO_MODE_INPUT, GPIO_PUPD_NONE, MEAS_READY_PIN);
		
		gpio_mode_set(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_NONE, GPIO_PIN_8);//硬件版本识别：高位 0x10
		gpio_mode_set(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_NONE, GPIO_PIN_9);//硬件版本识别：低位 0x01
		{
			uint8_t hw_ver = 0U;
			if(gpio_input_bit_get(GPIOA, GPIO_PIN_8) == SET) {
				hw_ver |= 0x10U;
			}
			if(gpio_input_bit_get(GPIOA, GPIO_PIN_9) == SET) {
				hw_ver |= 0x01U;
			}
			a_or_b.ver = hw_ver; /* 0x10=八通道；0x00=四通道废案 */
		}
	  /* reset  pin */
		MCU_WAKE_RESET;//MCU唤醒
		if((read_flash(0x08000008)==0x08000B2D)&&(read_flash(0x08000010)==0x08000B29)&&(read_flash(0x08000018)==0x08000E25))
		{
			//什么都不用做，为了兼容老版本boot
		}
		else
		{
			/* PWDNB_SER_1：PB3，表要求默认输出高。先写 OCTL 再切输出，避免上电毛刺拉低加串 */
			PWDNB_SER_SET;
			gpio_mode_set(GPIOB, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLUP, GPIO_PIN_3);
			gpio_output_options_set(GPIOB, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_3);
		}	  
		MCU_SER_ERROR_RESET;
		/* BOOT_MODE=0：从 Boot 起来再跳 APP；首次烧录同为 0 */
		SPAD_BOOT_MODE_RESET;
		SPAD_RST_RESET;
}

/**
 * @brief SPAD 硬件复位（PE5 / SPAD_RST_N_POR_1，低有效）
 *        拉低 >= SPAD_RST_HOLD_MS 后拉高，复位完成后保持高电平运行。
 */
void spad_hw_reset(void)
{
		SPAD_RST_RESET;
		delay_1ms(SPAD_RST_HOLD_MS);
		SPAD_RST_SET;
}

void exti_cap_cfg(void)
		{
			//PA0 MDC_MCU_WAKE_3V3_1检测到高时，MCU_WAKE_1输出低，则系统进入PWRDOWN状态
				/* enable the Wakeup key GPIO clock */
			rcu_periph_clock_enable(RCU_GPIOA);
			rcu_periph_clock_enable(RCU_SYSCFG);//SYSCFG：（系统配置控制器）
			/* configure button pin as input */
			gpio_mode_set(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_PULLDOWN, GPIO_PIN_0);
			/* enable and set key EXTI interrupt priority */
			nvic_irq_enable(EXTI0_IRQn, 2U, 0U);
			/* connect key EXTI line to key GPIO pin */
			syscfg_exti_line_config(EXTI_SOURCE_GPIOA, EXTI_SOURCE_PIN0);
			/* configure key EXTI line */
			exti_init(EXTI_0, EXTI_INTERRUPT, EXTI_TRIG_RISING);
			exti_interrupt_flag_clear(EXTI_0);
		}
void mcu_wake_check(void)
		{
			if(gpio_input_bit_get(GPIOA,GPIO_PIN_0)==SET)//判断休眠
			{
				state.sleep_execute_flag=1;//执行休眠动作,获取A0的状态防止没有捕捉到沿
				write_op_log(EXECUTE_SLEEP_REG_ADDR, SLEEP_STATUS);
			}
			else
			{
					state.sleep_execute_flag=0;
					MCU_WAKE_SET;
					return ;
			}
			if((cdb_control.cdb_sleep_mask==0)&&(state.sleep_execute_flag==1))//执行休眠动作,获取A0的状态防止没有捕捉到沿
			{
				uint8_t temp_time_arr[4]={0};
				temp_time_arr[0]=run_time.total_time;
				temp_time_arr[1]=run_time.total_time>>8;
				temp_time_arr[2]=run_time.total_time>>16;
				temp_time_arr[3]=run_time.total_time>>24;
				e2p_write(0x1ff0, &temp_time_arr[0], 4);
				power_off_in_hibernate();
			}	
			else if((state.wakeup_execute_flag==1))
			{
				MCU_WAKE_SET;
				state.wakeup_execute_flag=0;
				return;
			}
			else if(cdb_control.cdb_sleep_mask==1)
			{	
				MCU_WAKE_SET;
				return;
			}
		}