#include "gd32a50x_gpio.h"
#include "adc.h"
#include "systick.h"
#include "control.h"
#include "timer.h"
#include "alarm_handle_defs.h"
#include <string.h>
/*!
    \brief      configure the ADC peripheral
    \param[in]  none
    \param[out] none
    \retval     none
*/
//uint16_t adc_value[16];



struct _ADC_SAMPLE adc_sample={0};
struct _ADC_SAMPLE last_adc_sample={0};
/* 按 ADC 脚理论电压换算：code = round(V * 4096 / 3.3)
 * SEN_5V3:2.120→2631  TX_5V:2.000→2482  N20V:1.043→1295  SEN_1V8:1.800→2234  DVDD33:2.200→2731
 * VCC_LD:0.672→834  AVDD11_PLL:1.100→1365  VCC_12V:0.850→1055  AVDD11:1.100→1365  DVDD11:1.100→1365 */
uint16_t ADC_REF_VALUE_TABLE[16] = {2631, 2482, 1295, 2234, 2731, 834, 1365, 1055, 1365, 1365};
/* 一般 ±15%、严重 ±20%（相对 ADC_REF_VALUE_TABLE；恢复回差在检测里再收紧约 0.02） */
float ADC_GENERAL_ALARM_FACTOR_TABLE[NUM_OF_ADC_ALARM_CHANNEL] = {
    0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.15f, 0.15f
};
float ADC_CRITICAL_ALARM_FACTOR_TABLE[NUM_OF_ADC_ALARM_CHANNEL] = {
    0.20f, 0.20f, 0.20f, 0.20f, 0.20f, 0.20f, 0.20f, 0.20f, 0.20f, 0.20f
};
uint8_t first_filter_flag = ADC_SAMPLE_FIRST; //第一次滤波标志

static uint8_t adc_alarm_clear_cnt = 5;
uint16_t sen_vbat_upper_threshold = 1477; //对应16v电压
const float sen_vbat_general_occur_factor = 0.15;
const float sen_vbat_general_recovery_factor = 0.12;
uint16_t sen_vbat_lower_threshold = 831;  //对应9v电压
const float sen_vbat_severe_occur_factor = 0.20;
const float sen_vbat_severe_recovery_factor = 0.18;
float sen_n20v_gap = 1.5;
uint16_t sen_n20v_upper_threshold = 2365; //欠压严重告警
uint16_t sen_n20v_lower_threshold = 1183; //过压严重告警
/* VCC_LD 已并入默认相对阈值：ADC_REF ±15%/±20%，不再用硬编码窗 */

float adc_to_real_voltage(uint16_t adc_val)
{
    return ( ((float)adc_val * 3.3 / 4096) * 1050 / 50);
}

void adc_rcu_config(void)
{
    /* enable GPIO clock */
    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_GPIOB);
    rcu_periph_clock_enable(RCU_GPIOC);
    rcu_periph_clock_enable(RCU_GPIOD);
    rcu_periph_clock_enable(RCU_GPIOE);
    /* enable ADC0 clock */
    rcu_periph_clock_enable(RCU_ADC0);
    /* enable DMA0 clock */
    rcu_periph_clock_enable(RCU_DMA0);
    rcu_periph_clock_enable(RCU_DMAMUX);
    /* config ADC clock */
    rcu_adc_clock_config(RCU_CKADC_CKAHB_DIV10);
}
void dma_config(void)
{
    /* ADC_DMA_channel configuration */
    dma_parameter_struct dma_data_parameter;

    /* ADC DMA_channel configuration */
    dma_deinit(DMA0, DMA_CH0);

    /* initialize DMA single data mode */
    dma_data_parameter.periph_addr  = (uint32_t)(&ADC_RDATA(ADC0));
    dma_data_parameter.periph_inc   = DMA_PERIPH_INCREASE_DISABLE;
    dma_data_parameter.memory_addr  = (uint32_t)(&adc_sample.adc_original_value[0]);
    dma_data_parameter.memory_inc   = DMA_MEMORY_INCREASE_ENABLE;
    dma_data_parameter.periph_width = DMA_PERIPHERAL_WIDTH_16BIT;
    dma_data_parameter.memory_width = DMA_MEMORY_WIDTH_16BIT;
    dma_data_parameter.direction    = DMA_PERIPHERAL_TO_MEMORY;
    dma_data_parameter.number       = NUM_OF_ADC_REGULAR_CHANNEL;
    dma_data_parameter.priority     = DMA_PRIORITY_HIGH;
    dma_data_parameter.request      = DMA_REQUEST_ADC;
    dma_init(DMA0, DMA_CH0, &dma_data_parameter);

    dma_circulation_enable(DMA0, DMA_CH0);

    /* enable DMA channel */
    dma_channel_enable(DMA0, DMA_CH0);
}
void adc_config(void)
{
    rcu_periph_clock_enable(RCU_SYSCFG);
    syscfg_adc_ch_remap_config(ADC0_IN8_REMAP,ENABLE);
    
    /* ADC mode config */
    adc_mode_config(ADC_MODE_FREE);
    /* ADC data alignment config */
    adc_data_alignment_config(ADC0, ADC_DATAALIGN_RIGHT);
    /* ADC continuous function disable */
    adc_special_function_config(ADC0, ADC_CONTINUOUS_MODE, ENABLE);
    adc_special_function_config(ADC0, ADC_SCAN_MODE, ENABLE);

    /* ADC channel length config：10 电压 + NTC(CH8) + MPD(PE14/IN6) */
    adc_channel_length_config(ADC0, ADC_REGULAR_CHANNEL, NUM_OF_ADC_REGULAR_CHANNEL);
    /* ADC regular channel config */

    adc_regular_channel_config(ADC0, 0, ADC_CHANNEL_1, ADC_SAMPLETIME_479POINT5);  /* [0] PC10 SEN_5V3 IN1 */
    adc_regular_channel_config(ADC0, 1, ADC_CHANNEL_3, ADC_SAMPLETIME_479POINT5);  /* [1] PD9  TX_5V   IN3 */
    adc_regular_channel_config(ADC0, 2, ADC_CHANNEL_5, ADC_SAMPLETIME_479POINT5);  /* [2] PB13 N20V    IN5 */
    adc_regular_channel_config(ADC0, 3, ADC_CHANNEL_7, ADC_SAMPLETIME_479POINT5);  /* [3] PE13 SEN_1V8 IN7 */
    adc_regular_channel_config(ADC0, 4, ADC_CHANNEL_9, ADC_SAMPLETIME_479POINT5);  /* [4] PB1  DVDD33  IN9 */
    adc_regular_channel_config(ADC0, 5, ADC_CHANNEL_10, ADC_SAMPLETIME_479POINT5); /* [5] PA4  VCC_LD  IN10 */
    adc_regular_channel_config(ADC0, 6, ADC_CHANNEL_11, ADC_SAMPLETIME_479POINT5); /* [6] PA3  AVDD11_PLL IN11 */
    adc_regular_channel_config(ADC0, 7, ADC_CHANNEL_12, ADC_SAMPLETIME_479POINT5); /* [7] PE12 VCC_12V IN12 */
    adc_regular_channel_config(ADC0, 8, ADC_CHANNEL_13, ADC_SAMPLETIME_479POINT5); /* [8] PE11 AVDD11  IN13 */
    adc_regular_channel_config(ADC0, 9, ADC_CHANNEL_14, ADC_SAMPLETIME_479POINT5); /* [9] PE10 DVDD11  IN14 */
    adc_regular_channel_config(ADC0, 10, ADC_CHANNEL_8, ADC_SAMPLETIME_479POINT5); /* [10] PC7 TX_TEMP IN8 */
    /* [11] MPD_CURRENT_IN @ PE14 = ADC0_IN6 */
    adc_regular_channel_config(ADC0, 11, ADC_CHANNEL_6, ADC_SAMPLETIME_479POINT5);
    /* [12] MCU 结温：片内 TS 走规则组 DMA，避免注入转换与连续扫描抢 ADC */
    adc_regular_channel_config(ADC0, 12, ADC_CHANNEL_16, ADC_SAMPLETIME_479POINT5);

    
    /* config ADC trigger */
    adc_external_trigger_source_config(ADC0, ADC_REGULAR_CHANNEL, ADC0_1_EXTTRIG_REGULAR_NONE);
    adc_external_trigger_config(ADC0, ADC_REGULAR_CHANNEL, ENABLE);
    /* ADC resolusion 12B */
    adc_resolution_config(ADC0, ADC_RESOLUTION_12B);
    
    /* ADC DMA function enable */
    adc_dma_mode_enable(ADC0);
    adc_tempsensor_enable();
    /* enable ADC interface */
    adc_enable(ADC0);
    delay_1ms(1);
    /* ADC calibration and reset calibration */
    adc_calibration_enable(ADC0);
    
    /* ADC software trigger enable */
    adc_software_trigger_enable(ADC0, ADC_REGULAR_CHANNEL);
    
}
void ntc_adc_config(void)
{
    rcu_periph_clock_enable(RCU_SYSCFG);
    syscfg_adc_ch_remap_config(ADC0_IN8_REMAP,ENABLE);
    /* ADC mode config */
    adc_mode_config(ADC_MODE_FREE);
    /* ADC data alignment config */
    adc_data_alignment_config(ADC0, ADC_DATAALIGN_RIGHT);
    /* ADC continuous function enable */
//  adc_special_function_config(ADC0, ADC_CONTINUOUS_MODE, DISABLE);
//  adc_special_function_config(ADC0, ADC_SCAN_MODE, DISABLE);

    /* ADC channel length config */
//  adc_channel_length_config(ADC0, ADC_REGULAR_CHANNEL, 1);
    /* ADC regular channel config */
    adc_regular_channel_config(ADC0, 10, 8, ADC_SAMPLETIME_479POINT5);
    /* ADC trigger config */
    adc_external_trigger_source_config(ADC0, ADC_REGULAR_CHANNEL, ADC0_1_EXTTRIG_REGULAR_NONE); 
    adc_external_trigger_config(ADC0, ADC_REGULAR_CHANNEL, ENABLE);
    /* ADC resolusion 12B */
    adc_resolution_config(ADC0, ADC_RESOLUTION_12B);
    
    /* enable ADC interface */
    adc_enable(ADC0);
    delay_1ms(1);
    /* ADC calibration and reset calibration */
    adc_calibration_enable(ADC0);
}



// ADC?????
void adc_init(void) 
{
    adc_rcu_config();
    dma_config();
    adc_config();
//  ntc_adc_config();
    memset(&adc_sample, 0, sizeof(struct _ADC_SAMPLE));
    memcpy(&adc_sample.adc_ref_value[0], ADC_REF_VALUE_TABLE, NUM_OF_ADC_ALARM_CHANNEL*sizeof(uint16_t));
    memcpy(&adc_sample.adc_value_general_alarm_factor[0], ADC_GENERAL_ALARM_FACTOR_TABLE, NUM_OF_ADC_ALARM_CHANNEL*sizeof(float));
    memcpy(&adc_sample.adc_value_critical_alarm_factor[0], ADC_CRITICAL_ALARM_FACTOR_TABLE, NUM_OF_ADC_ALARM_CHANNEL*sizeof(float));
}
void mcu_temp_adc_config(void)
{
    /* ADC mode config */
    adc_mode_config(ADC_MODE_FREE);
    /* ADC data alignment config */
    adc_data_alignment_config(ADC0, ADC_DATAALIGN_RIGHT);
    /* ADC continuous function disable */
    adc_special_function_config(ADC0, ADC_CONTINUOUS_MODE, DISABLE);
    adc_special_function_config(ADC0, ADC_SCAN_MODE, ENABLE);

    /* ADC channel length config */
    adc_channel_length_config(ADC0, ADC_INSERTED_CHANNEL, 1);
    /* ADC regular channel config */
    adc_inserted_channel_config(ADC0, 0, ADC_CHANNEL_16, ADC_SAMPLETIME_479POINT5);
    //adc_inserted_channel_config(ADC0, 1, ADC_CHANNEL_17, ADC_SAMPLETIME_55POINT5);
    
    /* config ADC trigger */
    adc_external_trigger_source_config(ADC0, ADC_INSERTED_CHANNEL, ADC0_1_EXTTRIG_INSERTED_NONE);
    adc_external_trigger_config(ADC0, ADC_INSERTED_CHANNEL, ENABLE);
    
    /* enable channel17(Vrefint), channel16(temperature sensor)  */
    // adc_vrefint_enable();
    adc_tempsensor_enable();

    /* enable ADC interface */
    adc_enable(ADC0);
    delay_1ms(1);
    /* ADC calibration and reset calibration */
    adc_calibration_enable(ADC0);
}
/* 注入通道读：带超时，避免 EOIC 不到时卡死主循环（结温已改走规则 DMA，此函数仅留调试） */
uint16_t adc_read(uint32_t adc, uint8_t channel)
{
    uint32_t guard = 0U;

    adc_flag_clear(adc, ADC_FLAG_EOIC);
    adc_software_trigger_enable(adc, ADC_INSERTED_CHANNEL);
    while(!adc_flag_get(adc, ADC_FLAG_EOIC)) {
        if(++guard > 200000U) {
            return 0U;
        }
    }
    adc_flag_clear(adc, ADC_FLAG_EOIC);
    return adc_inserted_data_read(adc, channel);
}
float mcu_temp(void)
{
    /* 与 NTC 相同：读 DMA 规则扫描 [12]=CH16。码过低是注入抢 ADC 的旧症状，丢掉以免 0x1116 跳 -269/-221 */
    static float s_last_c = 0.0f;
    uint16_t code = adc_sample.adc_original_value[MCU_TEMP_CHANNEL];
    uint16_t value = 0x6df; /* 约 35℃ 经验参考码 */
    float t;

    if((code < 800U) || (code > 3000U)) {
        return s_last_c;
    }
    t = ((float)(code - value) * 1000.0f * 3.3f / 4095.0f / 4.58f) + 35.0f;
    s_last_c = t;
    return t;
}
void adc_change_voltage(void)
{
    for(int i = 0; i < NUM_OF_ADC_ALARM_CHANNEL; ++ i)
    {
        if(first_filter_flag == ADC_SAMPLE_FIRST)
        {
            adc_sample.adc_value[i] = adc_sample.adc_original_value[i];
        }
        else
        {
            adc_sample.adc_value[i] = (ADC_VALUE_CURRENT_FILTER_FACTOR * adc_sample.adc_original_value[i] + ADC_VALUE_HISTORY_FILTER_FACTOR * last_adc_sample.adc_value[i] + 5) / 10;
        }
        if(first_filter_flag == ADC_SAMPLE_FIRST && i == NUM_OF_ADC_ALARM_CHANNEL - 1)
        {
            first_filter_flag = ADC_SAMPLE_NOT_FIRST;
        }
    }

    adc_sample.adc_value[NTC_TEMP_CHANNEL] = adc_sample.adc_original_value[NTC_TEMP_CHANNEL]; /* NTC，不滤波 */
    adc_sample.adc_value[MPD_CURRENT_CHANNEL] = adc_sample.adc_original_value[MPD_CURRENT_CHANNEL]; /* MPD 电流，接口预留 */

    /* 性能区上报 12-bit ADC 码（0~4095），电压换算由上位机：code/4096.0*3.3 */
    iic1_register_map.performance_register_map.module_sen_5v5=adc_sample.adc_value[0];
    iic1_register_map.performance_register_map.module_ldd_5v=adc_sample.adc_value[1];
    iic1_register_map.performance_register_map.module_n20v=adc_sample.adc_value[2];
    iic1_register_map.performance_register_map.module_1V8=adc_sample.adc_value[3];
    iic1_register_map.performance_register_map.module_internal_3V3_power_supply_voltage=adc_sample.adc_value[4];
    iic1_register_map.performance_register_map.module_internal_driver_voltage=adc_sample.adc_value[5];
    iic1_register_map.performance_register_map.module_internal_1V2_power_supply_voltage=adc_sample.adc_value[6];
    iic1_register_map.performance_register_map.module_power_supply_voltage_detection=adc_sample.adc_value[7];
    iic1_register_map.performance_register_map.module_internal_1V1_power_supply_voltage=adc_sample.adc_value[8];
    iic1_register_map.performance_register_map.module_1V1=adc_sample.adc_value[9];
    /* MPD 电流检测脚：与电压路相同，上报 12-bit ADC 码，供 I2C 0x1122 读取 */
    iic1_register_map.performance_register_map.module_mpd_current =
        adc_sample.adc_value[MPD_CURRENT_CHANNEL];
    //sen_vbat: 974     sen_5_5: 2697   sen_3_3: 2759   ldd_5: 2443     avdd1_1: 1454   dvdd1_1: 1242   sen_1_8: 2279   lcu: 1468   ldd: 988    n20v: 2443
    //sen_5_5: 2697   ldd_5: 2443     n20v: 2443      sen_1_8: 2279  sen_3_3: 2759  ldd: 988 lcu: 1468 sen_vbat: 974 avdd1_1: 1454 dvdd1_1: 1242
    for(int32_t i = 0; i < NUM_OF_ADC_ALARM_CHANNEL; i++) //only detected the 10 adc alarm
    {
        uint8_t adc_general_fault_index = i*2 + FaultOfMcuVoltage5V5General;
        uint8_t adc_critical_fault_index = i*2 + FaultOfMcuVoltage5V5General + 1;

        if(i == SEN_VBAT_12V_CHANNEL) //sen_vbat
        {
            uint16_t high_general_occur_threshold = (uint16_t)(sen_vbat_upper_threshold * (1 + sen_vbat_general_occur_factor)) - 47;
            uint16_t high_severe_occur_threshold =  (uint16_t)(sen_vbat_upper_threshold * (1 + sen_vbat_severe_occur_factor)) - 47;
            uint16_t low_general_occur_threshold = (uint16_t)(sen_vbat_lower_threshold * (1 - sen_vbat_general_occur_factor)) - 47;
            uint16_t low_severe_occur_threshold =  (uint16_t)(sen_vbat_lower_threshold * (1 - sen_vbat_severe_occur_factor))- 47;
            uint16_t high_general_recovery_threshold = (uint16_t)(sen_vbat_upper_threshold * (1 + sen_vbat_general_recovery_factor)) - 47;
            uint16_t high_severe_recovery_threshold =  (uint16_t)(sen_vbat_upper_threshold * (1 + sen_vbat_severe_recovery_factor)) - 47;
            uint16_t low_general_recovery_threshold = (uint16_t)(sen_vbat_lower_threshold * (1 - sen_vbat_general_recovery_factor)) - 47;
            uint16_t low_severe_recovery_threshold =  (uint16_t)(sen_vbat_lower_threshold * (1 - sen_vbat_severe_recovery_factor))- 47;

            if((adc_sample.adc_value[i] > high_severe_occur_threshold)|| (adc_sample.adc_value[i] < low_severe_occur_threshold))                                                                                     
            {
                if((fault_check(adc_critical_fault_index) == BIT_VAL0))
                {
                    adc_sample.adc_value_critical_abnormal_counter[i]++;
                }
                else
                {
                     adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                }

                if((fault_check(adc_general_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_general_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_general_clear_counter[i] = 0;
                }

                adc_sample.adc_value_general_abnormal_counter[i] = 0;
                adc_sample.adc_value_critical_clear_counter[i] = 0;
            }
            else if((adc_sample.adc_value[i] > high_general_occur_threshold || adc_sample.adc_value[i] < low_general_occur_threshold))
            {
                if((fault_check(adc_general_fault_index) == BIT_VAL0))
                {
                    adc_sample.adc_value_general_abnormal_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_general_abnormal_counter[i] = 0;
                }

                if((fault_check(adc_critical_fault_index) == BIT_VAL1))
                {
                    if((adc_sample.adc_value[i] <= high_severe_recovery_threshold) || (adc_sample.adc_value[i] >= low_severe_recovery_threshold)) 
                    {
                        adc_sample.adc_value_critical_clear_counter[i]++;
                    }
                }
                else
                {
                    adc_sample.adc_value_critical_clear_counter[i] = 0;
                }

                adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                adc_sample.adc_value_general_clear_counter[i] = 0;
            }
            else
            {
                if((fault_check(adc_critical_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_critical_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_critical_clear_counter[i] = 0;
                }

                if((fault_check(adc_general_fault_index) == BIT_VAL1))
                {
                    if((adc_sample.adc_value[i] <= high_general_recovery_threshold) || (adc_sample.adc_value[i] >= low_general_recovery_threshold))
                    {
                        adc_sample.adc_value_general_clear_counter[i]++;
                    }
                }
                else
                {
                    adc_sample.adc_value_general_clear_counter[i] = 0;
                }

                adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                adc_sample.adc_value_general_abnormal_counter[i] = 0;
            }
        }
        else if(i == SEN_N20V_CHANNEL) //SEN_N20V
        {
            float spad_temp = (float)state.spad_temp;
            float ref_vol = spad_n20v_voltage_calc(spad_temp);
            float diff_vol =  adc_to_real_voltage(adc_sample.adc_value[i]) - ref_vol;
            
            if(adc_sample.adc_value[i] > sen_n20v_upper_threshold || adc_sample.adc_value[i] < sen_n20v_lower_threshold)
            {
                if((fault_check(adc_critical_fault_index) == BIT_VAL0))
                {
                    //adc_sample.adc_value_critical_abnormal_counter[i]++; //暂时关闭
                }
                else
                {
                    adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                }

                if((fault_check(adc_general_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_general_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_general_clear_counter[i] = 0;
                }

                adc_sample.adc_value_general_abnormal_counter[i] = 0;
                adc_sample.adc_value_critical_clear_counter[i] = 0;
            }
            else if(diff_vol > sen_n20v_gap || diff_vol < (-1 * sen_n20v_gap))
            {
                if((fault_check(adc_general_fault_index) == BIT_VAL0))
                {
                    //adc_sample.adc_value_general_abnormal_counter[i]++; //暂时关闭
                }
                else
                {
                    adc_sample.adc_value_general_abnormal_counter[i] = 0;
                }

                if((fault_check(adc_critical_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_critical_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_critical_clear_counter[i] = 0;
                }

                adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                adc_sample.adc_value_general_clear_counter[i] = 0;
            }
            else
            {
                if((fault_check(adc_critical_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_critical_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_critical_clear_counter[i] = 0;
                }

                if((fault_check(adc_general_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_general_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_general_clear_counter[i] = 0;
                }
                adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                adc_sample.adc_value_general_abnormal_counter[i] = 0;
            }
         }
        else /* 含 VCC_LD：相对 ADC_REF ±一般/严重因子 */
        {
            uint16_t new_adc = adc_sample.adc_value[i];
            uint16_t ref_adc = adc_sample.adc_ref_value[i];
            float general_alarm_factor = adc_sample.adc_value_general_alarm_factor[i];
            float critical_alarm_factor = adc_sample.adc_value_critical_alarm_factor[i];
            uint16_t general_abnormal_threshold = (uint16_t)(general_alarm_factor * ref_adc);
            uint16_t critical_abnormal_threshold = (uint16_t)(critical_alarm_factor * ref_adc);
            uint16_t general_recovery_threshold = (uint16_t)((general_alarm_factor - 0.02) * ref_adc);
             uint16_t critical_recovery_threshold = (uint16_t)((critical_alarm_factor - 0.02) * ref_adc);
            int16_t diff_adc = new_adc-ref_adc;
            if( diff_adc > critical_abnormal_threshold || diff_adc < (-1.0*critical_abnormal_threshold))
            {
                if((fault_check(adc_critical_fault_index) == BIT_VAL0))
                {
                    adc_sample.adc_value_critical_abnormal_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                }

                if((fault_check(adc_general_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_general_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_general_clear_counter[i] = 0;
                }

                adc_sample.adc_value_general_abnormal_counter[i] = 0;
                adc_sample.adc_value_critical_clear_counter[i] = 0;
            }
            else if(diff_adc > general_abnormal_threshold || diff_adc < (-1.0*general_abnormal_threshold))
            {
                if((fault_check(adc_general_fault_index) == BIT_VAL0))
                {
                    adc_sample.adc_value_general_abnormal_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_general_abnormal_counter[i] = 0;
                }

                if((fault_check(adc_critical_fault_index) == BIT_VAL1))
                {
                    if((diff_adc > 0 && diff_adc <= critical_recovery_threshold) || (diff_adc < 0 && diff_adc >= (-1.0*critical_recovery_threshold))) 
                    {
                        adc_sample.adc_value_critical_clear_counter[i]++;
                    }
                }
                else
                {
                     adc_sample.adc_value_critical_clear_counter[i] = 0;
                }
                adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                adc_sample.adc_value_general_clear_counter[i] = 0;
            }
            else
            {
                if((fault_check(adc_critical_fault_index) == BIT_VAL1))
                {
                    adc_sample.adc_value_critical_clear_counter[i]++;
                }
                else
                {
                    adc_sample.adc_value_critical_clear_counter[i] = 0;
                }

                if((fault_check(adc_general_fault_index) == BIT_VAL1))
                {
                    if((diff_adc > 0 && diff_adc <= general_recovery_threshold) || (diff_adc < 0 && diff_adc >= (-1.0*general_recovery_threshold))) 
                    {
                        adc_sample.adc_value_general_clear_counter[i]++;
                    }
                }
                else
                {
                    adc_sample.adc_value_general_clear_counter[i] = 0;
                }
                adc_sample.adc_value_critical_abnormal_counter[i] = 0;
                adc_sample.adc_value_general_abnormal_counter[i] = 0;
            }
        }
    }
    memcpy(&last_adc_sample, &adc_sample, sizeof(adc_sample));
}