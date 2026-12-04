
#include <string.h>
#include "mcu_power_alarm.h"
#include "ntc.h"
#include "control.h"
#include "adc.h"

//mcu板温过高严重告警
static alarm_level_e board_severe_high_temp_level = ALARM_LEVEL_NONE;

static alarm_occurred_state_e board_severe_high_temp_occur_status = ALARM_DISAPPEAR;

float board_severe_over_temp_threshold = 134.0;

float board_severe_over_temp_clear_threshold = 129.0;

static uint8_t board_severe_high_temp_alarm_cnt = 0;

static uint8_t board_severe_high_temp_alarm_clear_cnt = 0;

const uint8_t board_severe_high_temp_alarm_max_cnt = 3;

alarm_log_union_t  board_severe_high_temp_log = {0};

//mcu板温过高告警
static alarm_level_e board_high_temp_alarm_level = ALARM_LEVEL_NONE;

static alarm_occurred_state_e board_high_temp_occur_status = ALARM_DISAPPEAR;

float board_over_temp_threshold = 125.0;

float board_over_temp_clear_threshold = 120.0;

static uint8_t board_high_temp_alarm_cnt = 0;

static uint8_t board_high_temp_alarm_clear_cnt = 0;

const uint8_t board_high_temp_alarm_max_cnt = 3;

alarm_log_union_t  board_high_temp_log = {0};

//mcu板温过低告警
static alarm_level_e board_low_temp_alarm_level = ALARM_LEVEL_NONE;

static alarm_occurred_state_e board_low_temp_occur_status = ALARM_DISAPPEAR;

static uint8_t board_low_temp_alarm_cnt = 0;

static uint8_t board_low_temp_alarm_clear_cnt = 0;

const uint8_t board_low_temp_alarm_max_cnt = 3;

float board_low_temp_threshold = -45.0;

float board_low_temp_clear_threshold = -40.0;

alarm_log_union_t  board_low_temp_log = {0};

#define NUM_OF_ADC_LOG_NUMBER  20
/* Fault 34~53 共 20 项，每 2 个 FaultCode 对应 adc.h 一路告警通道 0~9 */
typedef char adc_fault_ch_map_ok[
    ((((FaultOfMcuVoltageDvdd111Severe - FaultOfMcuVoltage5V5General + 1) / 2) == NUM_OF_ADC_ALARM_CHANNEL) &&
     (NUM_OF_ADC_LOG_NUMBER == (NUM_OF_ADC_ALARM_CHANNEL * 2)) &&
     (((FaultOfMcuVoltage5V5General - FaultOfMcuVoltage5V5General) / 2) == SEN_5V5_CHANNEL) &&
     (((FaultOfMcuVoltageLdd5V1General - FaultOfMcuVoltage5V5General) / 2) == LDD_5V_CHANNEL) &&
     (((FaultOfMcuVoltageSenN20V1General - FaultOfMcuVoltage5V5General) / 2) == SEN_N20V_CHANNEL) &&
     (((FaultOfMcuVoltageSen1V81General - FaultOfMcuVoltage5V5General) / 2) == SEN_1V8_CHANNEL) &&
     (((FaultOfMcuVoltageSen3V31General - FaultOfMcuVoltage5V5General) / 2) == SEN_3V3_CHANNEL) &&
     (((FaultOfMcuVoltageVccLdGeneral - FaultOfMcuVoltage5V5General) / 2) == VCC_LD_CHANNEL) &&
     (((FaultOfMcuVoltageAvdd11PllGeneral - FaultOfMcuVoltage5V5General) / 2) == AVDD11_PLL_CHANNEL) &&
     (((FaultOfMcuVoltage12VGeneral - FaultOfMcuVoltage5V5General) / 2) == SEN_VBAT_12V_CHANNEL) &&
     (((FaultOfMcuVoltageAvdd111General - FaultOfMcuVoltage5V5General) / 2) == AVDD11_CHANNEL) &&
     (((FaultOfMcuVoltageDvdd111General - FaultOfMcuVoltage5V5General) / 2) == DVD11_CHANNEL)) ? 1 : -1];

//adc告警日志
alarm_log_union_t  mcu_adc_alarm_log[NUM_OF_ADC_LOG_NUMBER] = {0};

static uint8_t adc_alarm_clear_cnt[NUM_OF_ADC_LOG_NUMBER] = {0};

const uint8_t adc_alarm_clear_threshold_cnt = 3;


//mcu芯片温度过高严重告警
static alarm_level_e chip_severe_high_temp_level = ALARM_LEVEL_NONE;

static alarm_occurred_state_e chip_severe_high_temp_occur_status = ALARM_DISAPPEAR;

float chip_severe_over_temp_threshold = 134.0;

float chip_severe_over_temp_clear_threshold = 129.0;

static uint8_t chip_severe_high_temp_alarm_cnt = 0;

static uint8_t chip_severe_high_temp_alarm_clear_cnt = 0;

const uint8_t chip_severe_high_temp_alarm_max_cnt = 3;

alarm_log_union_t  chip_severe_high_temp_log = {0};

//mcu芯片温度过高一般告警
static alarm_level_e chip_high_temp_alarm_level = ALARM_LEVEL_NONE;

static alarm_occurred_state_e chip_high_temp_occur_status = ALARM_DISAPPEAR;

float chip_over_temp_threshold = 125.0;

float chip_over_temp_clear_threshold = 120.0;

static uint8_t chip_high_temp_alarm_cnt = 0;

static uint8_t chip_high_temp_alarm_clear_cnt = 0;

const uint8_t chip_high_temp_alarm_max_cnt = 3;

alarm_log_union_t  chip_high_temp_log = {0};

//mcu芯片温度过低告警
static alarm_level_e chip_low_temp_alarm_level = ALARM_LEVEL_NONE;

static alarm_occurred_state_e chip_low_temp_occur_status = ALARM_DISAPPEAR;

static uint8_t chip_low_temp_alarm_cnt = 0;

static uint8_t chip_low_temp_alarm_clear_cnt = 0;

const uint8_t chip_low_temp_alarm_max_cnt = 3;

float chip_low_temp_threshold = -45.0;

float chip_low_temp_clear_threshold = -40.0;

alarm_log_union_t  chip_low_temp_log = {0};


//根据fault_index计算adc_index
uint8_t cal_adc_index(uint8_t fault_index);


void board_severe_high_temp_monitor(uint8_t fault_index)
{
    if(board_severe_high_temp_occur_status == ALARM_DISAPPEAR)
    {
        float board_temp = get_temp()/100;

        if(board_temp > board_severe_over_temp_threshold)
        {
            board_severe_high_temp_alarm_cnt ++;

            if(board_severe_high_temp_alarm_cnt >=  board_severe_high_temp_alarm_max_cnt)
            {
                board_severe_high_temp_alarm_cnt = 0;

                board_severe_high_temp_level = ALARM_LEVEL_SERIOUS;

                board_severe_high_temp_occur_status = ALARM_OCCURRED;

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT7_ID);

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                set_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT7_ID);

                fault_set(FaultOfMcuSevereHighTemp);

                memset(&board_severe_high_temp_log, 0, sizeof(board_severe_high_temp_log));

                board_severe_high_temp_log.head.alarm_id = FAULT_OF_MCU_SEVERE_HIGH_TEMP;

                board_severe_high_temp_log.head.alarm_level = board_severe_high_temp_level;

                board_severe_high_temp_log.head.alarm_occur_state = board_severe_high_temp_occur_status;

                board_severe_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(board_temp + 80));

                board_severe_high_temp_log.head.run_time_total = run_time.real_time;

                board_severe_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                board_severe_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                //alarm_container_insert(board_severe_high_temp_log);

                write_alarmlog_to_eeprom(&board_severe_high_temp_log, single_alarm_log_len);

                //停流
                stop_flow();

                uint8_t reg_1030_byte0_val = iic1_register_map.error_status_register_map.secondary_alarm_mask_register[0] & BIT6_VAL1;

                pull_up_err_pin();

                if(reg_1030_byte0_val == BIT_VAL0)
                {
                    //拉高ERR_PIN
                    //pull_up_err_pin();
                }
                else
                {
                    //do nothing
                }
            }
            else
            {
                //do nothing
            }
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}


void board_severe_high_temp_alarm_clear(uint8_t fault_index)
{
    if(board_severe_high_temp_occur_status == ALARM_OCCURRED)
    {
        float board_temp = get_temp()/100;

        if(board_temp < board_severe_over_temp_clear_threshold)
        {
            board_severe_high_temp_alarm_clear_cnt ++;

            if(board_severe_high_temp_alarm_clear_cnt >=  board_severe_high_temp_alarm_max_cnt)
            {
                board_severe_high_temp_alarm_clear_cnt = 0;

                board_severe_high_temp_level = ALARM_LEVEL_SERIOUS;

                board_severe_high_temp_occur_status = ALARM_DISAPPEAR;

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT7_ID);

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                clear_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT7_ID);

                fault_clear(FaultOfMcuSevereHighTemp);

                memset(&board_severe_high_temp_log, 0, sizeof(board_severe_high_temp_log));

                board_severe_high_temp_log.head.alarm_id = FAULT_OF_MCU_SEVERE_HIGH_TEMP;

                board_severe_high_temp_log.head.alarm_level = board_severe_high_temp_level;

                board_severe_high_temp_log.head.alarm_occur_state = board_severe_high_temp_occur_status;

                board_severe_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(board_temp + 80));

                board_severe_high_temp_log.head.run_time_total = run_time.real_time;

                board_severe_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                board_severe_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(board_severe_high_temp_log);

                //启流
                start_flow();
                //拉低err pin
                pull_down_err_pin();


            }
            else
            {
                //do nothing
            }
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}




void board_high_temp_monitor(uint8_t fault_index)
{
    if(board_high_temp_occur_status == ALARM_DISAPPEAR)
    {
        float board_temp = get_temp()/100;

        if(board_temp > board_over_temp_threshold)
        {
            board_high_temp_alarm_cnt ++;

            if(board_high_temp_alarm_cnt >= board_high_temp_alarm_max_cnt)
            {
                board_high_temp_alarm_cnt = 0;

                board_high_temp_alarm_level = ALARM_LEVEL_GENERAL;

                board_high_temp_occur_status = ALARM_OCCURRED;

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                set_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT6_ID);

                fault_set(FaultOfMcuHighTemp);

                memset(&board_high_temp_log, 0, sizeof(board_high_temp_log));

                board_high_temp_log.head.alarm_id = FAULT_OF_MCU_HIGH_TEMP;

                board_high_temp_log.head.alarm_level = board_high_temp_alarm_level;

                board_high_temp_log.head.alarm_occur_state = board_high_temp_occur_status;

                board_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(board_temp + 80));

                board_high_temp_log.head.run_time_total = run_time.real_time;

                board_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                board_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                

                alarm_container_insert(board_high_temp_log);
            }
            else
            {
                //do nothing
            }  
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}

void board_high_temp_alarm_clear(uint8_t fault_index)
{
    if(board_high_temp_occur_status == ALARM_OCCURRED)
    {
        float board_temp = get_temp()/100;

        if(board_temp < board_over_temp_clear_threshold)
        {
            board_high_temp_alarm_clear_cnt ++;

            if(board_high_temp_alarm_clear_cnt >= board_high_temp_alarm_max_cnt)
            {
                board_high_temp_alarm_clear_cnt = 0;

                board_high_temp_alarm_level = ALARM_LEVEL_GENERAL;

                board_high_temp_occur_status = ALARM_DISAPPEAR;

                memset(&board_high_temp_log, 0, sizeof(board_high_temp_log));

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                clear_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT6_ID);

                fault_clear(FaultOfMcuHighTemp);

                board_high_temp_log.head.alarm_id = FAULT_OF_MCU_HIGH_TEMP;

                board_high_temp_log.head.alarm_level = board_high_temp_alarm_level;

                board_high_temp_log.head.alarm_occur_state = board_high_temp_occur_status;

                board_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(board_temp + 80));

                board_high_temp_log.head.run_time_total = run_time.real_time;

                board_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                board_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(board_high_temp_log);
            }
            else
            {
                //do nothing
            }
        }
        else
        {
            //do nothing
        }      
    }
    else
    {
        //do nothing
    }
}


void board_low_temp_monitor(uint8_t fault_index)
{
    if(board_low_temp_occur_status == ALARM_DISAPPEAR)
    {
        float board_temp = get_temp()/100;

        if(board_temp < board_low_temp_threshold)
        {
            board_low_temp_alarm_cnt ++;

            if(board_low_temp_alarm_cnt >= board_low_temp_alarm_max_cnt)
            {
                board_low_temp_alarm_cnt = 0;

                board_low_temp_alarm_level = ALARM_LEVEL_GENERAL;

                board_low_temp_occur_status = ALARM_OCCURRED;

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                set_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT5_ID);

                fault_set(FaultOfMcuLowTemp);

                board_low_temp_log.head.alarm_id = FAULT_OF_MCU_LOW_TEMP;

                board_low_temp_log.head.alarm_level = board_low_temp_alarm_level;

                board_low_temp_log.head.alarm_occur_state = board_low_temp_occur_status;

                board_low_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(board_temp + 80));

                board_low_temp_log.head.run_time_total = run_time.real_time;

                board_low_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                board_low_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(board_low_temp_log);
            }
            else
            {
                //do nothing
            }    
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}

void board_low_temp_alarm_clear(uint8_t fault_index)
{
    if(board_low_temp_occur_status == ALARM_OCCURRED)
    {
        float board_temp = get_temp()/100;

        if(board_temp > board_low_temp_clear_threshold)
        {
            board_low_temp_alarm_clear_cnt ++;

            if(board_low_temp_alarm_clear_cnt >= board_low_temp_alarm_max_cnt)
            {
                board_low_temp_alarm_clear_cnt = 0;

                board_low_temp_alarm_level = ALARM_LEVEL_GENERAL;

                board_low_temp_occur_status = ALARM_DISAPPEAR;

                memset(&board_low_temp_log, 0, sizeof(board_low_temp_log));

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                clear_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT5_ID);

                fault_clear(FaultOfMcuLowTemp);

                board_low_temp_log.head.alarm_id = FAULT_OF_MCU_LOW_TEMP;

                board_low_temp_log.head.alarm_level = board_low_temp_alarm_level;

                board_low_temp_log.head.alarm_occur_state = board_low_temp_occur_status;

                board_low_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(board_temp + 80));

                board_low_temp_log.head.run_time_total = run_time.real_time;

                board_low_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                board_low_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(board_low_temp_log);
            }
            else
            {
                //do nothing
            }  
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}


/* 与 adc.h adc_channel_e 0~9 对齐：5V5, LDD_5V, N20V, 1V8, 3V3, 40V, LCU, 12V, AVDD11, DVDD11 */
uint8_t cal_adc_index(uint8_t fault_index)
{
    uint8_t adc_index;

    if (fault_index < FaultOfMcuVoltage5V5General || fault_index > FaultOfMcuVoltageDvdd111Severe)
    {
        return 0xFF;
    }

    adc_index = (uint8_t)((fault_index - FaultOfMcuVoltage5V5General) / 2);
    if(adc_index >= NUM_OF_ADC_ALARM_CHANNEL)
    {
        return 0xFF;
    }
    return adc_index;
}

void adc_general_alarm_monitor(uint8_t fault_index)
{
    uint8_t adc_index = cal_adc_index(fault_index);
    uint8_t log_index = fault_index - FaultOfMcuVoltage5V5General;

    if((adc_index >= NUM_OF_ADC_ALARM_CHANNEL) || (log_index >= NUM_OF_ADC_LOG_NUMBER)) {
        return;
    }

    if(adc_sample.adc_value_general_abnormal_counter[adc_index] >=  ADC_ALARM_OCCUR_COUNTER_THRESHOLD
        && fault_check(fault_index) == BIT_VAL0)
    {
        memset(&(mcu_adc_alarm_log[log_index]), 0, sizeof(alarm_log_union_t));

        mcu_adc_alarm_log[log_index].head.run_time_total = run_time.real_time;

        mcu_adc_alarm_log[log_index].head.alarm_id = FAULT_OF_MCU_VOLTAGE_5V5_GENERAL + (fault_index - FaultOfMcuVoltage5V5General);
        
        mcu_adc_alarm_log[log_index].head.alarm_level = ALARM_LEVEL_GENERAL;

        mcu_adc_alarm_log[log_index].head.alarm_occur_state = ALARM_OCCURRED;

        if(adc_index == SEN_VBAT_12V_CHANNEL) //输入12V电压
        {
            set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT4_ID);

            if(adc_sample.adc_value[adc_index] < sen_vbat_lower_threshold) //输入电压低一般告警
            {
                mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_LOW_GENERAL;

                set_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT5_ID);

            }
            else if(adc_sample.adc_value[adc_index] > sen_vbat_upper_threshold) //输入电压高一般告警
            {
                mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_HIGH_GENERAL;

                set_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT6_ID);
            }

            mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_input_power_alarm_register;
        }
        else //内部电压
        {
            set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT3_ID);

            if(adc_index == SEN_N20V_CHANNEL)
            {
                float spad_temp = (float)state.spad_temp;
                float ref_vol = spad_n20v_voltage_calc(spad_temp);
                float diff_vol =  adc_to_real_voltage(adc_sample.adc_value[adc_index]) - ref_vol;

                if(diff_vol > sen_n20v_gap)  //欠压一般告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_LOW_GENERAL;
                    
                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT5_ID);

                }
                else if(diff_vol < -sen_n20v_gap) //过压一般告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_HIGH_GENERAL;

                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT6_ID);
                }
            }
            else /* 含 VCC_LD：相对 ADC_REF 判高低 */
            {
                if(adc_sample.adc_value[adc_index] < adc_sample.adc_ref_value[adc_index]) //内部电压低一般告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_LOW_GENERAL;
                    
                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT5_ID);
                }
                else  //内部电压高一般告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_HIGH_GENERAL;

                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT6_ID);
                }
            }

            mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_internal_power_alarm_register;
        }

        mcu_adc_alarm_log[log_index].head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

        mcu_adc_alarm_log[log_index].mcu_adc.alarm_voltage = adc_sample.adc_value[adc_index];

        mcu_adc_alarm_log[log_index].mcu_adc.alarm_threshold = adc_sample.adc_ref_value[adc_index];

        float board_temp = get_temp()/100;

        mcu_adc_alarm_log[log_index].mcu_adc.board_temp = (uint8_t)((int16_t)(board_temp + 80));

        fault_set(fault_index);

        alarm_container_insert(mcu_adc_alarm_log[log_index]);

        adc_sample.adc_value_general_abnormal_counter[adc_index] = 0;
    }
    else
    {
        //do nothing
    }
}


void adc_general_alarm_clear(uint8_t fault_index)
{
    uint8_t adc_index = cal_adc_index(fault_index);
    uint8_t log_index = fault_index - FaultOfMcuVoltage5V5General;

    if((adc_index >= NUM_OF_ADC_ALARM_CHANNEL) || (log_index >= NUM_OF_ADC_LOG_NUMBER)) {
        return;
    }

    if(adc_sample.adc_value_general_clear_counter[adc_index] >= ADC_ALARM_CLEAR_COUNTER_THRESHOLD
           && mcu_adc_alarm_log[log_index].head.alarm_occur_state == ALARM_OCCURRED
           && fault_check(fault_index) != BIT_VAL0)
        {
            adc_alarm_clear_cnt[adc_index] ++;

            if(adc_alarm_clear_cnt[adc_index] >= adc_alarm_clear_threshold_cnt)
            {
                adc_alarm_clear_cnt[adc_index] = 0;

                mcu_adc_alarm_log[log_index].head.run_time_total = run_time.real_time;

                mcu_adc_alarm_log[log_index].head.alarm_id = FAULT_OF_MCU_VOLTAGE_5V5_GENERAL + (fault_index - FaultOfMcuVoltage5V5General);

                mcu_adc_alarm_log[log_index].head.alarm_occur_state = ALARM_DISAPPEAR;

                mcu_adc_alarm_log[log_index].mcu_adc.alarm_voltage = adc_sample.adc_value[adc_index];

                mcu_adc_alarm_log[log_index].mcu_adc.alarm_threshold = adc_sample.adc_ref_value[adc_index];

                float board_temp = get_temp()/100;

                mcu_adc_alarm_log[log_index].mcu_adc.board_temp = (uint8_t)((int16_t)(board_temp + 80));

                fault_clear(fault_index);

                if(adc_index == SEN_VBAT_12V_CHANNEL)
                {
                    clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT4_ID);

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_LOW_GENERAL)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT5_ID);
                    }

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_HIGH_GENERAL)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT6_ID);
                    }

                    mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_input_power_alarm_register;
                }
                else
                {
                    clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT3_ID);

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_LOW_GENERAL)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT5_ID);
                    }

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_HIGH_GENERAL)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT6_ID);
                    }

                    mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_internal_power_alarm_register;
                }

                if(mcu_adc_alarm_log[log_index].head.alarm_level == ALARM_LEVEL_SERIOUS)
                {
                    start_flow();
                }

                mcu_adc_alarm_log[log_index].head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                alarm_container_insert(mcu_adc_alarm_log[log_index]);
            }
        }
        else
        {
            //do nothing
        }
}


void adc_severe_alarm_monitor(uint8_t fault_index)
{
    uint8_t adc_index = cal_adc_index(fault_index);
    uint8_t log_index = fault_index - FaultOfMcuVoltage5V5General;

    if((adc_index >= NUM_OF_ADC_ALARM_CHANNEL) || (log_index >= NUM_OF_ADC_LOG_NUMBER)) {
        return;
    }

    if(adc_sample.adc_value_critical_abnormal_counter[adc_index] >=  ADC_ALARM_OCCUR_COUNTER_THRESHOLD
               && fault_check(fault_index) == BIT_VAL0)
    {
        memset(&(mcu_adc_alarm_log[log_index]), 0, sizeof(alarm_log_union_t));

        mcu_adc_alarm_log[log_index].head.run_time_total = run_time.real_time;

        mcu_adc_alarm_log[log_index].head.alarm_id = FAULT_OF_MCU_VOLTAGE_5V5_GENERAL + (fault_index - FaultOfMcuVoltage5V5General);

        mcu_adc_alarm_log[log_index].head.alarm_level = ALARM_LEVEL_SERIOUS;

        mcu_adc_alarm_log[log_index].head.alarm_occur_state = ALARM_OCCURRED;

        if(adc_index == SEN_VBAT_12V_CHANNEL)
        {
            set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT4_ID);

            if(adc_sample.adc_value[adc_index] < sen_vbat_lower_threshold) //输入电压低严重告警
            {
                mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_LOW_SERIOUS;

                set_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT4_ID);
            }
            else if(adc_sample.adc_value[adc_index] > sen_vbat_upper_threshold)  //输入电压高严重告警
            {
                mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_HIGH_SERIOUS;

                set_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT7_ID);
            }

            mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_input_power_alarm_register;
        }
        else
        {
            set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT3_ID);

            if(adc_index == SEN_N20V_CHANNEL) //SEN_N20V
            {
                if(adc_sample.adc_value[adc_index] > sen_n20v_upper_threshold) //欠压严重告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_LOW_SERIOUS;

                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT4_ID);
                }
                else if(adc_sample.adc_value[adc_index] < sen_n20v_lower_threshold) //过压严重告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_HIGH_SERIOUS;

                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT7_ID);
                }
            }
            else /* 含 VCC_LD：相对 ADC_REF 判高低 */
            {
                if(adc_sample.adc_value[adc_index] < adc_sample.adc_ref_value[adc_index]) //内部电压低严重告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_LOW_SERIOUS;

                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT4_ID);
                }
                else  //内部电压高严重告警
                {
                    mcu_adc_alarm_log[log_index].mcu_adc.alarm_type = ALARM_TYPE_VOLTAGE_HIGH_SERIOUS;

                    set_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1022_cnt, BIT7_ID);   
                }
            }

            mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_internal_power_alarm_register;
        }

        set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT7_ID);

        mcu_adc_alarm_log[log_index].head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

        mcu_adc_alarm_log[log_index].mcu_adc.alarm_voltage = adc_sample.adc_value[adc_index];

        mcu_adc_alarm_log[log_index].mcu_adc.alarm_threshold = adc_sample.adc_ref_value[adc_index];

        float board_temp = get_temp()/100;

        mcu_adc_alarm_log[log_index].mcu_adc.board_temp = (uint8_t)((int16_t)(board_temp + 80));

        fault_set(fault_index);

        //alarm_container_insert(mcu_adc_alarm_log[log_index]);

        write_alarmlog_to_eeprom(&(mcu_adc_alarm_log[log_index]), single_alarm_log_len);

        adc_sample.adc_value_critical_abnormal_counter[adc_index] = 0;

        //停流
        stop_flow();

        if(adc_index == SEN_VBAT_12V_CHANNEL)
        {
            uint8_t reg_1030_byte1_bit7_val = iic1_register_map.error_status_register_map.secondary_alarm_mask_register[1] & BIT7_VAL1;

            pull_up_err_pin();

            if(reg_1030_byte1_bit7_val == BIT_VAL0)
            {
                //拉高ERR_PIN
                //pull_up_err_pin();
            }
        }
        else
        {
            uint8_t reg_1030_byte2_bit7_val = iic1_register_map.error_status_register_map.secondary_alarm_mask_register[2] & BIT7_VAL1;

            pull_up_err_pin();

            if(reg_1030_byte2_bit7_val == BIT_VAL0)
            {
                //拉高ERR_PIN
                //pull_up_err_pin();
            }
        }
    }
    else
    {
        //do nothing
    }
}


void adc_severe_alarm_clear(uint8_t fault_index)
{
    uint8_t adc_index = cal_adc_index(fault_index);
    uint8_t log_index = fault_index - FaultOfMcuVoltage5V5General;

    if((adc_index >= NUM_OF_ADC_ALARM_CHANNEL) || (log_index >= NUM_OF_ADC_LOG_NUMBER)) {
        return;
    }

    if(adc_sample.adc_value_critical_clear_counter[adc_index] >= ADC_ALARM_CLEAR_COUNTER_THRESHOLD
           && mcu_adc_alarm_log[log_index].head.alarm_occur_state == ALARM_OCCURRED
           && fault_check(fault_index) != BIT_VAL0)
        {
            adc_alarm_clear_cnt[adc_index] ++;

            if(adc_alarm_clear_cnt[adc_index] >= adc_alarm_clear_threshold_cnt)
            {
                adc_alarm_clear_cnt[adc_index] = 0;

                mcu_adc_alarm_log[log_index].head.run_time_total = run_time.real_time;

                mcu_adc_alarm_log[log_index].head.alarm_id = FAULT_OF_MCU_VOLTAGE_5V5_GENERAL + (fault_index - FaultOfMcuVoltage5V5General);

                mcu_adc_alarm_log[log_index].head.alarm_occur_state = ALARM_DISAPPEAR;

                mcu_adc_alarm_log[log_index].mcu_adc.alarm_voltage = adc_sample.adc_value[adc_index];

                mcu_adc_alarm_log[log_index].mcu_adc.alarm_threshold = adc_sample.adc_ref_value[adc_index];

                float board_temp = get_temp()/100;

                mcu_adc_alarm_log[log_index].mcu_adc.board_temp = (uint8_t)((int16_t)(board_temp + 80));

                fault_clear(fault_index);

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT7_ID);

                if(adc_index == SEN_VBAT_12V_CHANNEL)
                {
                    clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT4_ID);

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_LOW_SERIOUS)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT4_ID);
                    }

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_HIGH_SERIOUS)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_input_power_alarm_register), &alarm_register_0x1021_cnt, BIT7_ID);
                    }

                    mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_input_power_alarm_register;
                }
                else
                {
                    clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT3_ID);

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_LOW_SERIOUS)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1021_cnt, BIT4_ID);
                    }

                    if(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_HIGH_SERIOUS)
                    {
                        clear_uint8_bit_count(&(reg_contents.module_secondary_internal_power_alarm_register), &alarm_register_0x1021_cnt, BIT7_ID);
                    }

                    mcu_adc_alarm_log[log_index].head.secondary_reg_value = reg_contents.module_secondary_internal_power_alarm_register;
                }

                if(mcu_adc_alarm_log[log_index].head.alarm_level == ALARM_LEVEL_SERIOUS
                  && ((mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_HIGH_SERIOUS)||(mcu_adc_alarm_log[log_index].mcu_adc.alarm_type == ALARM_TYPE_VOLTAGE_LOW_SERIOUS)))
                {
                    start_flow();
                }

                mcu_adc_alarm_log[log_index].head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                alarm_container_insert(mcu_adc_alarm_log[log_index]);
            }
        }
        else
        {
            //do nothing
        }
}



void chip_severe_high_temp_monitor(uint8_t fault_index)
{
    if(chip_severe_high_temp_occur_status == ALARM_DISAPPEAR)
    {
        float mcu_chip_temp = mcu_temp();

        if(mcu_chip_temp > chip_severe_over_temp_threshold)
        {
            chip_severe_high_temp_alarm_cnt ++;

            if(chip_severe_high_temp_alarm_cnt >=  chip_severe_high_temp_alarm_max_cnt)
            {
                chip_severe_high_temp_alarm_cnt = 0;

                chip_severe_high_temp_level = ALARM_LEVEL_SERIOUS;

                chip_severe_high_temp_occur_status = ALARM_OCCURRED;

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT7_ID);

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                set_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT7_ID);

                fault_set(FaultOfMcuChipSevereHighTemp);

                memset(&chip_severe_high_temp_log, 0, sizeof(chip_severe_high_temp_log));

                chip_severe_high_temp_log.head.alarm_id = FAULT_OF_MCU_CHIP_SEVERE_HIGH_TEMP;

                chip_severe_high_temp_log.head.alarm_level = chip_severe_high_temp_level;

                chip_severe_high_temp_log.head.alarm_occur_state = chip_severe_high_temp_occur_status;

                chip_severe_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(mcu_chip_temp + 80));

                chip_severe_high_temp_log.head.run_time_total = run_time.real_time;

                chip_severe_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                chip_severe_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                //alarm_container_insert(chip_severe_high_temp_log);

                write_alarmlog_to_eeprom(&chip_severe_high_temp_log, single_alarm_log_len);

                //停流
                stop_flow();

                uint8_t reg_1030_byte0_val = iic1_register_map.error_status_register_map.secondary_alarm_mask_register[0] & BIT6_VAL1;

                pull_up_err_pin();

                if(reg_1030_byte0_val == BIT_VAL0)
                {
                    //拉高ERR_PIN
                    //pull_up_err_pin();
                }
                else
                {
                    //do nothing
                }
            }
            else
            {
                //do nothing
            }
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}


void chip_severe_high_temp_alarm_clear(uint8_t fault_index)
{
    if(chip_severe_high_temp_occur_status == ALARM_OCCURRED)
    {
        float mcu_chip_temp = mcu_temp();

        if(mcu_chip_temp < chip_severe_over_temp_clear_threshold)
        {
            chip_severe_high_temp_alarm_clear_cnt ++;

            if(chip_severe_high_temp_alarm_clear_cnt >=  board_severe_high_temp_alarm_max_cnt)
            {
                chip_severe_high_temp_alarm_clear_cnt = 0;

                chip_severe_high_temp_level = ALARM_LEVEL_SERIOUS;

                chip_severe_high_temp_occur_status = ALARM_DISAPPEAR;

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT7_ID);

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                clear_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT7_ID);

                fault_clear(FaultOfMcuChipSevereHighTemp);

                memset(&chip_severe_high_temp_log, 0, sizeof(chip_severe_high_temp_log));

                chip_severe_high_temp_log.head.alarm_id = FAULT_OF_MCU_CHIP_SEVERE_HIGH_TEMP;

                chip_severe_high_temp_log.head.alarm_level = chip_severe_high_temp_level;

                chip_severe_high_temp_log.head.alarm_occur_state = chip_severe_high_temp_occur_status;

                chip_severe_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(mcu_chip_temp + 80));

                chip_severe_high_temp_log.head.run_time_total = run_time.real_time;

                chip_severe_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                chip_severe_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(chip_severe_high_temp_log);

                //拉低err pin
                pull_down_err_pin();

                //启流
                start_flow();
            }
            else
            {
                //do nothing
            }
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}


void chip_high_temp_monitor(uint8_t fault_index)
{
    if(chip_high_temp_occur_status == ALARM_DISAPPEAR)
    {
        float mcu_chip_temp = mcu_temp();

        if(mcu_chip_temp > chip_over_temp_threshold)
        {
            chip_high_temp_alarm_cnt ++;

            if(chip_high_temp_alarm_cnt >= chip_high_temp_alarm_max_cnt)
            {
                chip_high_temp_alarm_cnt = 0;

                chip_high_temp_alarm_level = ALARM_LEVEL_GENERAL;

                chip_high_temp_occur_status = ALARM_OCCURRED;

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                set_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT6_ID);

                fault_set(FaultOfMcuChipHighTemp);

                memset(&chip_high_temp_log, 0, sizeof(chip_high_temp_log));

                chip_high_temp_log.head.alarm_id = FAULT_OF_MCU_CHIP_HIGH_TEMP;

                chip_high_temp_log.head.alarm_level = chip_high_temp_alarm_level;

                chip_high_temp_log.head.alarm_occur_state = chip_high_temp_occur_status;

                chip_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(mcu_chip_temp + 80));

                chip_high_temp_log.head.run_time_total = run_time.real_time;

                chip_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                chip_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(chip_high_temp_log);
            }
            else
            {
                //do nothing
            }  
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}

void chip_high_temp_alarm_clear(uint8_t fault_index)
{
     if(chip_high_temp_occur_status == ALARM_OCCURRED)
    {
        float mcu_chip_temp = mcu_temp();

        if(mcu_chip_temp < chip_over_temp_clear_threshold)
        {
            chip_high_temp_alarm_clear_cnt ++;

            if(chip_high_temp_alarm_clear_cnt >= chip_high_temp_alarm_max_cnt)
            {
                chip_high_temp_alarm_clear_cnt = 0;

                chip_high_temp_alarm_level = ALARM_LEVEL_GENERAL;

                chip_high_temp_occur_status = ALARM_DISAPPEAR;

                memset(&chip_high_temp_log, 0, sizeof(chip_high_temp_log));

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                clear_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT6_ID);

                fault_clear(FaultOfMcuChipHighTemp);

                chip_high_temp_log.head.alarm_id = FAULT_OF_MCU_CHIP_HIGH_TEMP;

                chip_high_temp_log.head.alarm_level = chip_high_temp_alarm_level;

                chip_high_temp_log.head.alarm_occur_state = chip_high_temp_occur_status;

                chip_high_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(mcu_chip_temp + 80));

                chip_high_temp_log.head.run_time_total = run_time.real_time;

                chip_high_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                chip_high_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(chip_high_temp_log);
            }
            else
            {
                //do nothing
            }
        }
        else
        {
            //do nothing
        }      
    }
    else
    {
        //do nothing
    }
}


void chip_low_temp_monitor(uint8_t fault_index)
{
    if(chip_low_temp_occur_status == ALARM_DISAPPEAR)
    {
        float mcu_chip_temp = mcu_temp();

        if(mcu_chip_temp < chip_low_temp_threshold)
        {
            chip_low_temp_alarm_cnt ++;

            if(chip_low_temp_alarm_cnt >= board_low_temp_alarm_max_cnt)
            {
                chip_low_temp_alarm_cnt = 0;

                chip_low_temp_alarm_level = ALARM_LEVEL_GENERAL;

                chip_low_temp_occur_status = ALARM_OCCURRED;

                set_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                set_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT5_ID);

                fault_set(FaultOfMcuChipLowTemp);

                memset(&chip_low_temp_log, 0, sizeof(chip_low_temp_log));

                chip_low_temp_log.head.alarm_id = FAULT_OF_MCU_CHIP_LOW_TEMP;

                chip_low_temp_log.head.alarm_level = chip_low_temp_alarm_level;

                chip_low_temp_log.head.alarm_occur_state = chip_low_temp_occur_status;

                chip_low_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(mcu_chip_temp + 80));

                chip_low_temp_log.head.run_time_total = run_time.real_time;

                chip_low_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                chip_low_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(chip_low_temp_log);
            }
            else
            {
                //do nothing
            }    
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}


void chip_low_temp_alarm_clear(uint8_t fault_index)
{
    if(chip_low_temp_occur_status == ALARM_OCCURRED)
    {
        float mcu_chip_temp = mcu_temp();

        if(mcu_chip_temp > chip_low_temp_clear_threshold)
        {
            chip_low_temp_alarm_clear_cnt ++;

            if(chip_low_temp_alarm_clear_cnt >= chip_low_temp_alarm_max_cnt)
            {
                chip_low_temp_alarm_clear_cnt = 0;

                chip_low_temp_alarm_level = ALARM_LEVEL_GENERAL;

                chip_low_temp_occur_status = ALARM_DISAPPEAR;

                memset(&chip_low_temp_log, 0, sizeof(chip_low_temp_log));

                clear_uint8_bit_count(&(reg_contents.module_primary_alarm_summary_register_1), &alarm_register_0x101C_cnt, BIT6_ID);

                clear_uint8_bit_count(&(reg_contents.module_secondary_comprehensive_temperature_alarm_register), &alarm_register_0x1020_cnt, BIT5_ID);

                fault_clear(FaultOfMcuChipLowTemp);

                chip_low_temp_log.head.alarm_id = FAULT_OF_MCU_CHIP_LOW_TEMP;

                chip_low_temp_log.head.alarm_level = chip_low_temp_alarm_level;

                chip_low_temp_log.head.alarm_occur_state = chip_low_temp_occur_status;

                chip_low_temp_log.mcu_temp.current_temp = (uint8_t)((int16_t)(mcu_chip_temp + 80));

                chip_low_temp_log.head.run_time_total = run_time.real_time;

                chip_low_temp_log.head.primary_reg_value = reg_contents.module_primary_alarm_summary_register_1;

                chip_low_temp_log.head.secondary_reg_value = reg_contents.module_secondary_comprehensive_temperature_alarm_register;

                alarm_container_insert(chip_low_temp_log);
            }
            else
            {
                //do nothing
            }  
        }
        else
        {
            //do nothing
        }
    }
    else
    {
        //do nothing
    }
}
