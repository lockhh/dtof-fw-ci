#include "timer.h"
#include "bootloader.h"
#include "cdb.h"
static int32_t cnt = 0;
/***********************************************************************/
/*                          1us 定时中断                               */
/***********************************************************************/
void timer0_config(void)
{
   
    timer_parameter_struct timer_initpara;
    timer_oc_parameter_struct timer_ocinitpara;

    /* enable TIMER clock */
    rcu_periph_clock_enable(RCU_TIMER0);

    timer_deinit(TIMER0);
    /* initialize TIMER init parameter struct */
    timer_struct_para_init(&timer_initpara);
    /* TIMER configuration */
	/* 
		定时周期 = 系统主频  / 预分频系数 / 周期值 / 采样分频
		例如：100MHz (100000000) / 10 / 10/ 1 = 1MHz = 1us
	*/
    timer_initpara.prescaler         = 9;
    timer_initpara.alignedmode       = TIMER_COUNTER_EDGE;
    timer_initpara.counterdirection  = TIMER_COUNTER_UP;
    timer_initpara.period            = 9;//重装载寄存器周期的值
    timer_initpara.clockdivision     = TIMER_CKDIV_DIV1;

    timer_init(TIMER1, &timer_initpara);

   
    /* TIMER enable */
    timer_enable(TIMER0);
		nvic_irq_enable(TIMER0_BRK_UP_TRG_CMT_IRQn, 1, 4);	
		timer_interrupt_enable(TIMER1,TIMER_INT_UP);
}
/***********************************************************************/
/*                          1ms 定时中断                               */
/***********************************************************************/
void timer1_config(void)
{
   
    timer_parameter_struct timer_initpara;
    timer_oc_parameter_struct timer_ocinitpara;

    /* enable TIMER clock */
    rcu_periph_clock_enable(RCU_TIMER1);

    timer_deinit(TIMER1);
    /* initialize TIMER init parameter struct */
    timer_struct_para_init(&timer_initpara);
    /* TIMER configuration */
	/* 
		定时周期 = 系统主频  / 预分频系数 / 周期值 / 采样分频
		例如：100MHz (100000000) / 5000 / 20/ 1 = 1KHz = 1ms
	*/
    timer_initpara.prescaler         = 4999;
    timer_initpara.alignedmode       = TIMER_COUNTER_EDGE;
    timer_initpara.counterdirection  = TIMER_COUNTER_UP;
    timer_initpara.period            = 19;//重装载寄存器周期的值
    timer_initpara.clockdivision     = TIMER_CKDIV_DIV1;

    timer_init(TIMER1, &timer_initpara);

   
    /* TIMER enable */
    timer_enable(TIMER1);
		nvic_irq_enable(TIMER1_IRQn, 2, 4);	
		timer_interrupt_enable(TIMER1,TIMER_INT_UP);
}
void TIMER0_BRK_UP_TRG_CMT_IRQHandler(void)
{

    if(timer_interrupt_flag_get(TIMER0, TIMER_INT_FLAG_UP)!=RESET)       
	{   
		timer_interrupt_flag_clear(TIMER0, TIMER_INT_FLAG_UP);

    }
	
}
void TIMER1_IRQHandler(void)
{

    if(timer_interrupt_flag_get(TIMER1, TIMER_INT_FLAG_UP)!=RESET)       
	{   
		timer_interrupt_flag_clear(TIMER1, TIMER_INT_FLAG_UP);
		cnt++;
		st.jump++;
	//	pmic.count++;
    }
	if(cnt>1000000)
			{
			//	led_process();
				cnt=0;
			}
	if(cdb_control.cdb_sleep_mask_timer>0)
	{
		cdb_control.cdb_sleep_mask_timer--;
		if(cdb_control.cdb_sleep_mask_timer==0)//超时后自动退出屏蔽
		{
			cdb_control.cdb_sleep_mask=0;
		}
	}
	if(st.jump>1000000)
			{
			//	led_process();
				st.jump=0;
			}
}
void pwm_out_10hz(void )
		{
				/* configure trigsel output pin */
			rcu_periph_clock_enable(RCU_GPIOC);
			//rcu_periph_clock_enable(RCU_SYSCFG);
			gpio_mode_set(GPIOC, GPIO_MODE_AF, GPIO_PUPD_NONE, GPIO_PIN_15);
			gpio_output_options_set(GPIOC, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_15);
			gpio_af_set(GPIOC, GPIO_AF_2, GPIO_PIN_15);

			timer_oc_parameter_struct timer_ocintpara;
			timer_parameter_struct timer_initpara;

			rcu_periph_clock_enable(RCU_TIMER19);

			timer_deinit(TIMER19);

			/* TIMER configuration */
			timer_initpara.prescaler         = 999;
			timer_initpara.alignedmode       = TIMER_COUNTER_EDGE;
			timer_initpara.counterdirection  = TIMER_COUNTER_UP;
			timer_initpara.period            = 9999;
			timer_initpara.clockdivision     = TIMER_CKDIV_DIV1;
			timer_initpara.repetitioncounter = 0;
			timer_init(TIMER19,&timer_initpara);

			/* configurate CH1 in PWM mode0 */
			timer_channel_output_struct_para_init(&timer_ocintpara);
			timer_ocintpara.outputstate  = TIMER_CCX_ENABLE;
			timer_ocintpara.outputnstate = TIMER_CCXN_ENABLE;
			timer_ocintpara.ocpolarity   = TIMER_OC_POLARITY_HIGH;
			timer_ocintpara.ocnpolarity  = TIMER_OCN_POLARITY_HIGH;
			timer_ocintpara.ocidlestate  = TIMER_OC_IDLE_STATE_LOW;
			timer_ocintpara.ocnidlestate = TIMER_OCN_IDLE_STATE_LOW;

			timer_channel_output_config(TIMER19, TIMER_CH_1, &timer_ocintpara);

			timer_channel_output_pulse_value_config(TIMER19, TIMER_CH_1, 5000);
			timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_PWM0);
			timer_channel_output_shadow_config(TIMER19, TIMER_CH_1, TIMER_OC_SHADOW_DISABLE);

			/* auto-reload preload enable */
			timer_auto_reload_shadow_enable(TIMER19);
			/* auto-reload preload enable */
			 timer_primary_output_config(TIMER19, ENABLE);
			timer_enable(TIMER19);
		}