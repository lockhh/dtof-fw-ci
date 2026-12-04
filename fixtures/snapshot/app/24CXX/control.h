#ifndef CONTROL_H
#define CONTROL_H
#include "gd32a50x.h"
#define WRITE 1
#define READ 0
#define NTC_HIGH_ALARM 125
#define NTC_LOW_ALARM  -45
#define NTC_HIGH_ALARM_MINIMUM_DETECT_MINTIME 3000
#define NTC_LOW_ALARM_MINIMUM_DETECT_MINTIME 3000
#define BURN_MODE_START  0x0F0F0F0F
#define TMXW 0x57584d54
#define FLASH_U8(addr)  (*(uint8_t *)(addr))
#define MODE_CHANGE ((uint32_t)0x08005010)
#define ERR_RECORD ((uint32_t)0x08005C00)
#define SLAVE_MODE_10_HZ_NEXT_TIMER 50
#define SLAVE_MODE_10_HZ_ERROR_DECTECT_TIMER 100
#define SLAVE_MODE_5_HZ_NEXT_TIMER 100
#define SLAVE_MODE_5_HZ_ERROR_DECTECT_TIMER 200
#define SIZE_OF_OTP ( *(uint32_t*)0x08005060)
#define CRC_OF_OTP  ( *(uint32_t*)0x08005064)


#ifndef ENABLE_FAULT_INJECTION_TEST
/* TODO(cleanup): 故障注入联调宏，量产保持 0；验证完可删宏/函数/注入文件 */
#define ENABLE_FAULT_INJECTION_TEST    0  // 0=关闭，1=开启
#endif

// 强光照射 - MPD背景光读数过大 阈值1
extern uint16_t MPD_BG_LIGHT_OVER_THRESHOLD;

// 镜片脱落 - MPD背景光读数过小 阈值2
extern uint16_t MPD_BG_LIGHT_UNDER_THRESHOLD;

// 人眼安全 - MPDtotal打光读数过高 阈值3
extern uint16_t MPD_TOTAL_OVER_THRESHOLD;

// 激光器异常 - MPD total打光读数过低 阈值4
extern uint16_t MPD_TOTAL_UNDER_THRESHOLD;


void otp_head_init(void);
void pass_through_process(void);
void pmic_err_detect (void);
void reset_bus_status(uint8_t address);
void sync_sinal_output(void);
void system_init(void);
void pmic_init(void);
void check_burn_mode(void);
void cob_fuction_verify(void);
void mode_change(void);
void save_err_log(void);
void flash_excute(void);
void mcu_reset(void);
void app_exit(void);
void power_down_detect(void);// record system run time
void liadr_message_write(void);
void read_product_date_to_array(void);
void i2c1_register_map_initial(void);
void i2c1_control_execute(void);
uint8_t start_stop(void);   /* 返回 sg_status_t：0=对端 0x0134 成功 */
/**
 * @brief OTA 前尽量让对端停流（0x0134=0）并同步本地出流镜像。
 *        链路未就绪/超时/BUSY 均不拦截后续 OTA，仅返回状态。
 */
uint8_t ota_pre_stop_stream(void);
uint8_t fync_change(void);  /* 返回 sg_status_t：0=对端 0x0135/0x0134 成功 */
void fync_and_delay(void);
void fync_delay_set(void);
void set_ebd(void);
void set_real_time(void);
void set_spad_ne_high_voltage(void);
void laser_light_on_off(void);/* 关/开打光 */
/* TODO(cleanup): Keil Watch 联调变量，验证完可删 */
extern volatile uint8_t  g_laser_light_last_on;
extern volatile uint8_t  g_laser_light_api_st;
extern volatile uint16_t g_laser_light_call_cnt;
extern volatile uint8_t  g_laser_light_fail_step;
void spad_n20v_k_calc(void);
float spad_n20v_voltage_calc(float temperature);

void state_queiry(void);
void power_off_in_hibernate(void);
uint32_t  MPD_read(void);
int key_cmp_prefix(const uint8_t *souce_key, const uint8_t *input_key, uint8_t k);//密码校验函数
void open_or_shut_repair_fuction(void);
void Set_the_number_of_official_lighting_passes(void );
void Set_the_number_of_pre_lighting_passes(void );
/* I2C 0x0824=短距/预打光、0x0827=长距/正式打光，大端；成功后镜像回寄存器 */
void iic1_shot_regs_mirror(uint16_t total_long, uint16_t total_short);
uint8_t Set_the_number_of_lighting_passes(void);
void bank_control(void);
void close_bank(void);
void open_bank(void);
void open_switch_close_control_of_N20(uint16_t code);//开切闭
void close_switch_open_control_of_N20(void);//闭开切
void N20_control_of_open_loop(void);
void change_config(void);

#if ENABLE_FAULT_INJECTION_TEST
void fault_injection_test(void);//故障注入测试函数
#endif


struct _HANDWARE_A_OR_B_
{
    uint8_t  ver;   /* PA8<<4 | PA9：0x10=八通道，0x00=四通道废案 */
} ;
extern struct _HANDWARE_A_OR_B_ a_or_b; 

struct _STAND_BY
{
    uint8_t  mcu; 
    uint8_t  pmic;
    uint8_t  spad;
    uint8_t  ldd;
    uint8_t  lidar;
} ;
extern struct _STAND_BY stand_by; 
struct _RUN_TIME
{       
    uint32_t  time_ms_count;    //本次开机时间(毫秒单位)
    uint32_t  time_minute_count;
    uint32_t  time_second_count;//本次开机时间(秒单位)
    uint32_t  total_time; //模组从第一次上电开始总的上电时间(秒单位)
    uint32_t  real_time; //域控系统时间(秒单位)
    uint32_t  last_perf_log_ms_tick;
    uint32_t  start_flow_time_ms;
    uint8_t  flag_of_record;    
} ;
extern struct _RUN_TIME run_time; 

struct _OTP_HEAD
{
    uint8_t  data[24];//OTP 初始化信息       
} ;
extern struct _OTP_HEAD otp_head; 
    
struct _PMIC
{
    uint8_t enable;//??
    uint8_t verify;//Verify if the previous I2C write was successful
    uint8_t step;
    uint8_t ok;
    uint8_t steady;
} ;
//extern struct _PMIC pmic; 
struct _STATE
{
    uint32_t  error;
    uint8_t   pmic_out_ok;
    uint8_t   pmic_over_temp;
    int16_t   ldd_temp;
    int16_t   spad_temp;
    int16_t   ntc_temp;

    uint32_t  i2c0_wait_time;
    uint8_t   ldd_read_state;
    uint8_t   spad_read_state;
    uint32_t  spad_wait_time;
    uint32_t  ldd_wait_time;
    uint32_t  pmic_wait_time;
    uint32_t  e2p_wait_time;
    uint32_t  i2c1_answer_wait_time;
    uint16_t  first_temp;
    uint16_t  secon_temp;
    uint8_t   read_err;
    uint16_t  temp_quar_timer;
    uint8_t   mcu_reset;
    uint8_t flag_of_powerdown;//????,???????
    uint8_t   fyc_5_or_10;
    uint8_t flag_of_lidar_message_write;//==2 is ok
    uint8_t data_of_lidar[65];//雷达模组信息
    uint8_t product_data[8];
    uint8_t state_queiry_flag;
    uint32_t mpd;
    uint8_t state_of_sleep;//下电休眠进程状态
    uint8_t state_of_wakeup;//下电休眠进程状态
    uint8_t sleep_execute_flag;//下电和唤醒执行标志
    uint8_t wakeup_execute_flag;//下电和唤醒执行标志
    uint8_t open_close_loop_flag;//下电和唤醒执行标志
    uint8_t SPAD_core_type;//spad芯片类型，1代表101， 0代表111，
    uint8_t count_of_open_switch_close;//记录调整次数
    uint8_t count_of_close_switch_open;//记录调整次数
    uint32_t count_of_open_control;//记录调整次数
    uint8_t state_of_close_or_open;//记录当前的开闭环状态
    uint8_t state_of_close_direction;//记录上次闭环切开换的方向，0为降温切开环，1为升温切开环
    uint8_t spad_temp_jump;//记录SPAD温度跳变
    uint8_t ldd_temp_jump;//记录ldd温度跳变
    
    uint16_t state_exti_ldd_count;
    uint16_t state_exti_spad_count;//判断异常复位
    uint8_t err_buff[8];//故障上传：emc
    uint8_t adc_up[4];//ADC上传：emc
    uint8_t state_mcu;
    int16_t mcu_temp;
} ;
extern struct _STATE state; 
struct _EXECUTE_CONTROL 
{
    uint8_t start_stop_flag;//启流和停止
    uint8_t fync_delay_set_flag;//设置帧同步延时
    uint8_t fync_change_flag;//帧率设置
    uint8_t set_ebd_flag;//设置ebd
    uint8_t bank_control_flag;//bank控制
    uint8_t bank_control_start;//bank计时开始
    uint32_t bank_control_count;//bank控制执行毫秒级延时，每次pwm输出后置0
    uint8_t set_real_time_flag;//设置实际时间
    uint8_t set_spad_ne_high_voltage_flag;//设置负高压
    uint8_t set_the_number_of_official_lighting_passes_flag;//设置正式打光次数
    uint8_t set_the_number_of_pre_lighting_passes_flag;//设置预打光次数
    uint8_t set_the_shield_of_sleep;//启用或禁止休眠屏蔽
    uint8_t laser_light_on_off_flag;//关闭/开启打光(0x0815：关PCH=0；开长200/短100)
};
extern struct _EXECUTE_CONTROL execute_control;
struct _BUFFER
{
    uint8_t   spad_read[2];
    uint8_t   ldd_read[2];
    
} ;
extern struct _BUFFER buffer; 
struct _TRIGGER
{
    uint8_t  trigger_for_mcu_initial;//?????,mcu???????pmic?ldd\spad???
    uint8_t change_config_flag;
    uint8_t err_detect_flag;
} ;
extern struct _TRIGGER trigger;
struct _LIMIT
{
    int8_t max_temp;
    int8_t min_temp;    
};
extern struct _LIMIT limit;
struct _FLAG_OF_ERROR
{
    uint8_t over_temperature;
    uint8_t low_temperature;
    uint32_t over_timer;
    uint32_t low_timer;
    uint8_t lcu_error;
};
extern struct _FLAG_OF_ERROR flag_of_error;
struct _CONTROL_FLASH 
{
    uint8_t buf[1024];
    //uint16_t err_read_buf[512];
};
extern struct _CONTROL_FLASH control_flash;
#pragma pack(push,1)
struct _CONFIG_READ_BACK 
{
    uint32_t spad_config[600];//spad 配置
    uint16_t ldd_config[300];//spad 配置
    uint16_t offset_of_spad_verify_read_back;
    uint16_t offset_of_spad_read_back;
    uint16_t offset_of_ldd_read_back;
    uint8_t offset_of_spad_verify_read_back_flag;
    uint8_t offset_of_spad_read_back_flag;
    uint8_t offset_of_ldd_read_back_flag;
};
extern struct _CONFIG_READ_BACK config_read_back;
//struct _ADC_SAMPLE 
//  {
//      
//      uint16_t adc_value[20];
//  };
//extern struct _ADC_SAMPLE adc_sample;
#pragma pack(pop)
struct _DEVICE_OPEN_MODE_CHANGE 
{
    uint8_t flag;
    uint8_t answer;
};
struct _PASS_THROUGH 
{
    uint32_t addr;
    uint32_t value;
    uint32_t answer;
    uint8_t flag;
    uint8_t buffer[12];
    uint8_t write_or_read;
    uint32_t key_verify;//修改flash的密钥
};
extern struct _PASS_THROUGH pass_through;
struct _PRODUCT 
{
    uint8_t repair_flag;//开启返修功能是否执行校验
    uint8_t repair_key_buffer[64];//接收密码数组
    uint8_t repair_key_verify_result;//校验结果
};
extern struct _PRODUCT product;
struct _FLASH_FLAG 
{
    uint32_t addr_erase;
    uint8_t flag_of_page_or_byte;
    uint8_t flag_of_flash_erase;
    uint8_t flag_of_success_of_erase;
    //uint8_t flag_of_byte_erase;
};
extern struct _FLASH_FLAG flash_flag;
struct _ERR_RECORD 
{
    uint16_t spad_err;
    uint16_t ldd_err;
    uint16_t pmic_err;
    uint16_t mcu_err;
    uint16_t spad_err_interupt_count;
    uint16_t spad_err_to_temp_high_low_count;
    uint16_t spad_err_fsync_count;
    uint16_t spad_err_fps_count;
    uint16_t spad_err_bank_interval_count;
    uint16_t spad_err_ldd_ctrl_count;
    uint16_t spad_err_hist_count;
    uint16_t spad_err_csi_tx_count;
    uint16_t spad_err_spi_count;
    uint16_t ldd_err_voltage_count;
    uint16_t ldd_err_lens_off_count;
    uint16_t ldd_err_abnormal_light_count;
    uint16_t ldd_err_ter_over_temp_count;
    uint16_t ldd_err_over_temp_enable_count;
    uint16_t ldd_err_low_temp_enable_count;
    uint16_t ldd_err_lvds_hr_count;
    uint16_t ldd_err_vcsel_count;
    uint16_t mcu_err_low_temp_count;
    uint16_t mcu_err_high_temp_count;
    uint16_t mcu_err_flash_erase_count;
    uint16_t mcu_err_flash_write_count;
    uint16_t mcu_err_spad_iic_read_count;
    uint16_t mcu_err_spad_iic_write_count;
    uint16_t mcu_err_ldd_iic_read_count;
    uint16_t mcu_err_ldd_iic_write_count;
    uint16_t mcu_err_pmic_iic_read_count;
    uint16_t mcu_err_pmic_iic_write_count;
    uint16_t mcu_err_mpd_count;
    uint16_t mcu_err_iic_interrupt_count;
    uint16_t mcu_err_nmi_interrupt_count;
    uint16_t pmic_err_buck1_count;
    uint16_t pmic_err_buck2_count;
    uint16_t pmic_err_buck3_count;
    uint16_t pmic_err_buck4_count;
    uint16_t pmic_err_rtc_count;
    uint16_t pmic_err_ldo2_count;
    uint16_t pmic_err_ldo3_count;
    uint16_t pmic_err_ldo4_count;
    uint16_t pmic_err_ldo5_count;
    uint16_t pmic_err_over_temp_count;
    uint16_t pmic_err_pre_temp_count;
    uint16_t ldd_err_1V8_count;
    uint16_t ldd_err_3V3_count;
    uint16_t ldd_err_5V_count;
    uint16_t ldd_err_ITO_count;
    uint16_t ldd_err_LVDD_HIGH_count;
    uint16_t ldd_err_LVDD_LOW_count;
    uint16_t hard_fault_err_count;
    
    uint32_t spad_err_interupt_time;
    uint32_t spad_err_to_temp_high_low_time;
    uint32_t spad_err_fsync_time;
    uint32_t spad_err_fps_time;
    uint32_t spad_err_bank_interval_time;
    uint32_t spad_err_ldd_ctrl_time;
    uint32_t spad_err_hist_time;
    uint32_t spad_err_csi_tx_time;
    uint32_t spad_err_spi_time;
    uint32_t ldd_err_voltage_time;
    uint32_t ldd_err_lens_off_time;
    uint32_t ldd_err_abnormal_light_time;
    uint32_t ldd_err_ter_over_temp_time;
    uint32_t ldd_err_over_temp_enable_time;
    uint32_t ldd_err_low_temp_enable_time;
    uint32_t ldd_err_lvds_hr_time;
    uint32_t ldd_err_vcsel_time;
    uint32_t mcu_err_low_temp_time;
    uint32_t mcu_err_high_temp_time;
    uint32_t mcu_err_flash_erase_time;
    uint32_t mcu_err_flash_write_time;
    uint32_t mcu_err_spad_iic_read_time;
    uint32_t mcu_err_spad_iic_write_time;
    uint32_t mcu_err_ldd_iic_read_time;
    uint32_t mcu_err_ldd_iic_write_time;
    uint32_t mcu_err_pmic_iic_read_time;
    uint32_t mcu_err_pmic_iic_write_time;
    uint32_t mcu_err_mpd_time;
    uint32_t mcu_err_iic_interrupt_time;
    uint32_t mcu_err_nmi_interrupt_time;
    uint32_t pmic_err_buck1_time;
    uint32_t pmic_err_buck2_time;
    uint32_t pmic_err_buck3_time;
    uint32_t pmic_err_buck4_time;
    uint32_t pmic_err_rtc_time;
    uint32_t pmic_err_ldo2_time;
    uint32_t pmic_err_ldo3_time;
    uint32_t pmic_err_ldo4_time;
    uint32_t pmic_err_ldo5_time;
    uint32_t pmic_err_over_temp_time;
    uint32_t pmic_err_pre_temp_time;
    uint32_t ldd_err_1V8_time;
    uint32_t ldd_err_3V3_time;
    uint32_t ldd_err_5V_time;
    uint32_t ldd_err_ITO_time;
    uint32_t ldd_err_LVDD_HIGH_time;
    uint32_t ldd_err_LVDD_LOW_time;
    uint32_t hard_fault_err_time;
    uint32_t err_verify[10];//emc验证失锁，存3060，403C,4040寄存器的读值
};
extern struct _ERR_RECORD err_record;
struct _DEVICE_OPEN_TIME
{
    uint8_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
};
extern struct _DEVICE_OPEN_TIME device_open_time;
struct _SYNC_SIGNAL
{
    uint16_t flag_of_start;//跟随标志位用于更新参数
    uint8_t flag_of_burn_mode;//主模式控制
    uint8_t flag_of_burn_start;//起流控制
    uint16_t control_next_timer;//控制下次上升沿是否跟随
    uint16_t err_count;//判断帧同步信号异常
    uint16_t delay_time;//控制延时
    uint8_t flag_of_err;//帧同步信号异常标志
    uint8_t flag_of_execute;//跟随执行位，该位为1时正在执行跟随
    uint8_t mode;//5Hz,10Hz；TODO(fire_rate_verify): 1=1Hz，0=关fire
    uint8_t flag_arti;
    uint8_t flag_out;
    uint16_t delay_count;//定时执行跟随当它溢出时执行跟随
    uint8_t fsync_div_cnt; /* 从模式：PC12 累计次数，满 FSYNC_ALIGN_DIV 再拉齐 TIMER19 */
};
#define FSYNC_ALIGN_DIV  10U  /* PC12 每 10 次上升沿拉齐一次 TIMER19 */
extern struct _SYNC_SIGNAL sync_signal;
struct _COB_TEST
{
    uint8_t cob_result_buffer[150];
    int8_t flag_of_cob_query;
    int8_t flag_of_read_spad_ldd;
};
extern struct _COB_TEST cob;
/* I2C 0x1040：当前态故障详情（字段语义对齐 EEPROM 32B 日志体，供域控实时读） */
#define ALARM_DETAIL_FLAG_MCU_ACTIVE  (1U << 0)
#define ALARM_DETAIL_FLAG_SG_ACTIVE   (1U << 1)
#define ALARM_DETAIL_FLAG_VALID       (1U << 2)
/* I2C 0x1050 刻痕：每次启动写 6；Host 写非 6，再读到 6 即复位过 */
#define ABN_RESET_SCRATCH_BOOT        (6U)

#pragma pack(push,1)
/* 勿写 typedef struct __packed：在 armclang 里 __packed 会变成 struct 标签，
 * 再写一个同名会报 redefinition of '__packed'。紧凑布局靠上面的 pack(1)。 */
typedef struct
{
    uint8_t  seq;        /* 1040h：边沿序号，每次更新 +1 */
    uint8_t  source;     /* 1041h：0=MCU 1=SG */
    uint8_t  event;      /* 1042h：0=发生 1=消失 */
    uint8_t  code;       /* 1043h：本板 FaultCode / SG 0～18 */
    uint8_t  severity;   /* 1044h：1一般/WARNING 2严重/CRITICAL */
    uint8_t  ch_bitmap;  /* 1045h：通道或二级寄存器快照 */
    uint32_t snapshot;   /* 1046h：与日志同编码，小端 */
    uint32_t sg_bitmap;  /* 104Ah：SG 整图或本板协议ID|一级寄存器，小端 */
    uint16_t flags;      /* 104Eh：bit0本板活跃 bit1 SG活跃 bit2详情有效 */
} alarm_detail_reg_m;

typedef struct
{
    uint8_t module_execute_status;//模组执行状态1000h
    uint8_t pre_save[6];//1001h
    uint8_t module_software_run ;   //模组软件运行1007h
    uint8_t module_work_status   ;     //模组工作状态1008h
    uint8_t module_actual_flashing_status ; //模组实际打流状态1009h
    uint8_t module_measured_performance_value_ready_flag ; //模组检测的性能值就绪标志100Ah
    uint8_t SAPD_negative_voltage_status ; //模组内Sensor(或称为SAPD)负压状态100Bh
    uint8_t pre_save1[16];//100Ch
    uint8_t module_primary_alarm_summary_register_1 ; //模组告警概要寄存器1(一级)101Ch 
    uint8_t module_primary_alarm_summary_register_2 ; //模组告警概要寄存器2(一级)101Dh 
    uint8_t pre_save2[2];//101Eh
    uint8_t module_secondary_comprehensive_temperature_alarm_register ; //模组二级综合温度告警寄存器1020h
    uint8_t module_secondary_input_power_alarm_register ; //模组二级输入电源告警寄存器1021h
    uint8_t module_secondary_internal_power_alarm_register ; //模组二级内部电源告警寄存器1022h
    uint8_t module_secondary_TX_alarm_register ;  //模组二级TX告警寄存器1023h
    uint8_t module_secondary_RX_alarm_register ;  //模组二级RX告警寄存器1024h
    uint8_t module_secondary_frame_trigger_signal_alarm_register ; //模组二级帧触发信号告警寄存器1025h
    uint8_t module_data_operation_failure_secondary_alarm_summary_register ; //模块数据运行/失效二级告警概要寄存器1026h
    uint8_t pre_save3[9];/* 1027h～102Fh：保留（含对齐到 1030h 的 1 字节） */
    uint8_t secondary_alarm_mask_register[16] ; //二级告警屏蔽寄存器1030h，与1020h~102fh告警区域位一一对应，0代表告警触发error
    alarm_detail_reg_m alarm_detail; /* 1040h～104Fh：当前故障详情（对齐日志体） */
    uint8_t scratch[2]; /* 1050h～1051h：刻痕，启动写 6（小端）；Host 写非 6 */
    uint8_t pre_save4[174];/* 1052h～10FFh */
} error_status_reg_m;

typedef struct
{
    uint8_t module_execute_status;//模组执行状态1000h
    uint8_t pre_save[6];//1001h
    uint8_t module_software_run ;   //模组软件运行1007h
    uint8_t module_work_status   ;     //模组工作状态1008h
    uint8_t module_actual_flashing_status ; //模组实际打流状态1009h
    uint8_t module_measured_performance_value_ready_flag ; //模组检测的性能值就绪标志100Ah
    uint8_t SAPD_negative_voltage_status ; //模组内Sensor(或称为SAPD)负压状态100Bh
    uint8_t pre_save1[16];//100Ch
    uint8_t module_primary_alarm_summary_register_1 ; //模组告警概要寄存器1(一级)101Ch 
    uint8_t module_primary_alarm_summary_register_2 ; //模组告警概要寄存器2(一级)101Dh 
    uint8_t pre_save2[2];//101Eh
    uint8_t module_secondary_comprehensive_temperature_alarm_register ; //模组二级综合温度告警寄存器1020h
    uint8_t module_secondary_input_power_alarm_register ; //模组二级输入电源告警寄存器1021h
    uint8_t module_secondary_internal_power_alarm_register ; //模组二级内部电源告警寄存器1022h
    uint8_t module_secondary_TX_alarm_register ;  //模组二级TX告警寄存器1023h
    uint8_t module_secondary_RX_alarm_register ;  //模组二级RX告警寄存器1024h
    uint8_t module_secondary_frame_trigger_signal_alarm_register ; //模组二级帧触发信号告警寄存器1025h
    uint8_t module_data_operation_failure_secondary_alarm_summary_register ; //模块数据运行/失效二级告警概要寄存器1026h
} error_status_internal_reg_m;
extern error_status_internal_reg_m reg_contents;

typedef struct 
{
    uint32_t module_cumulative_operating_time ;//模组累计运行时间 0x1100
    uint16_t module_temperature ; //模组温度1104h 
    uint16_t module_power_supply_voltage_detection ; //模组供电电压检测1106h，12-bit ADC码 0~4095
    uint16_t module_sen_5v5;//SEN_5V5_1_ADC 12-bit ADC码 0~4095
    uint16_t module_ldd_5v;//LDD_5V_1_ADC 12-bit ADC码 0~4095
    uint16_t module_n20v;//N20V 12-bit ADC码 0~4095
    uint16_t module_1V8;//SEN_1V8_1_ADC 12-bit ADC码 0~4095
    uint16_t RX_module_temperature ; //RX器件温度1110h 
    uint16_t LDD_module_temperature ;//LDD 温度1112h 
    uint16_t module_1V1 ; // DVDD11_1_ADC 1114h，12-bit ADC码 0~4095
    int16_t  mcu_junction_temperature; /* MCU 片内结温 1116h，单位 ℃（有符号） */
    uint8_t  pre_save1[2];/* 1118h */

    uint16_t module_internal_3V3_power_supply_voltage; //模组内电源3V3电压111Ah，12-bit ADC码 0~4095
    uint8_t pre_save2[2];//111C
    uint16_t module_internal_1V1_power_supply_voltage;  //模组内电源1V1电压111Eh，12-bit ADC码 0~4095
    uint16_t module_internal_driver_voltage ;//模组内驱动电压 1120h，12-bit ADC码 0~4095
    uint16_t module_mpd_current ;//MPD_CURRENT_IN ADC[11] 1122h，12-bit ADC码 0~4095
    uint16_t module_internal_1V2_power_supply_voltage ;//模组内电源1V2电压1124h，12-bit ADC码 0~4095
    /* SPAD 对端固件版本（来自 NTF_MCU_READY / READ_FW_VERSION 0x010F → g_sg_fw_ver） */
    uint8_t spad_fw_ver_major; /* 1126h */
    uint8_t spad_fw_ver_minor; /* 1127h */
    uint8_t spad_fw_ver_patch; /* 1128h */
    uint8_t spad_fw_ver_valid; /* 1129h：1=已收到对端版本 */
    uint8_t pre_save4[214];/* 112Ah */
} performance_status_reg_m;  

struct _IIC1_REGISTER_MAP
{       
    uint8_t base_message_register_map[512];
    uint8_t control_register_map[256];
    performance_status_reg_m performance_register_map;
    error_status_reg_m error_status_register_map;   
} ;
extern struct _IIC1_REGISTER_MAP iic1_register_map; 
struct _MPD
{   
    uint32_t  total;//总读数
    uint32_t  back_ground;//背景光
    uint32_t  single;//单bank
    uint8_t   strong_light_destroy_count;//大光损伤计数器
    uint8_t   lens_detached_count;//镜头脱落计数器
    uint8_t   eye_safety_count;//人眼安全计数器
    uint8_t   vcsel_damage_count;//vcsel损坏计数器
    uint32_t  timer;
    uint8_t   flag;//MDP读标志位
} ;
extern struct _MPD mpd;
struct _N20_voltage
{   
    float  n40_voltage;
    float  p60_voltage;
    float  p125_voltage;
    float  n40_p60_k;
    float  p60_p125_k;
};
extern struct _N20_voltage n20_voltage;
#if ENABLE_FAULT_INJECTION_TEST
struct _FAULT_INJECTION
{       
    uint8_t  execute_flag;//执行标志
    uint8_t  id;//故障id
    uint8_t  level;//故障等级
} ;
extern struct _FAULT_INJECTION fault_injection;
#endif
struct FCT_ERR_RECORD 
{
    
    uint8_t err_buff[64];//故障上传：emc
    uint8_t flag_of_spad_exist;
    uint8_t flag_of_ldd_exist;
    uint8_t flag_of_pmic_exist;
};
extern struct FCT_ERR_RECORD fct_err_record;
#pragma pack(pop)
//struct _IIC1_REGISTER_MAP_LENTH
//  {       
//      uint8_t base_message_register_lenth[256];//控制应答长度
//      uint8_t control_register_lenth[256];
//      uint8_t performance_register_lenth[256];
//      uint8_t error_status_register_lenth[256];
//  } ;
//extern struct _IIC1_REGISTER_MAP_LENTH iic1_register_map_lenth; 
void pmic_state(void);
//400K
//#define SCL_H 0x1d
//#define SCL_L 0x4b
//#define SCL_D 0x0a
//200K
#define SCL_H 0x3B
#define SCL_L 0xB3
#define SCL_D 0x06
    //test
//#define SCL_H 0x1d
//#define SCL_L 0x4b
//#define SCL_D 0x06
#define ADD_DELAY 0

typedef enum 
{
    SPAD_EXTER_PIN_ERR      = 0x00,
    SPAD_HIGH_TEMP      = 0x01,
    SPAD_LOW_TEMP       = 0x02,
    SPAD_FSYNC_ERR      = 0x03,
    SPAD_FRAME_RATE_ERR     = 0x04,
    SPAD_BANK_INTERVAL_ERR  = 0x05,
    SPAD_LDD_CTRL_ERR       = 0x06,
    SPAD_HIST_PROC_ERR      = 0x07,
    SPAD_CSI_TX_ERR     = 0x08,
    SPAD_SPI_INTERRUPT      = 0x09,
    LDD_LENS_DETACH_ERR     = 0x0A,
    LDD_LIGHTING_ERR    = 0x0B,
    LDD_SEVERE_HIGH_TEMP    = 0x0C,
    LDD_HIGH_TEMP       = 0x0D,
    LDD_LOW_TEMP        = 0x0E,
    LDD_HIGH_IMPEDANCE      = 0x0F,
    LDD_VCSEL_ERR       = 0x10,
    LDD_1V8_POWER_ERR       = 0x11,
    LDD_3V3_POWER_ERR       = 0x12,
    LDD_5V_POWER_ERR    = 0x13,
    LDD_ITO_POWER_ERR       = 0x14,
    LDD_LDVDD_HIGH_VOLTAGE  = 0x15,
    LDD_LDVDD_LOW_VOLTAGE   = 0x16,
    LDD_MPD_ERR         = 0x17,
    MCU_HIGH_TEMP       = 0x18,
    MCU_LOW_TEMP        = 0x19,
    MCU_STRONG_LIGHT    = 0x1A,
    MCU_FLASH_ERASE_ERR     = 0x1B,
    MCU_FLASH_WRITE_ERR     = 0x1C,
    MCU_SPAD_READ_ERR       = 0x1D,
    MCU_SPAD_WRITE_ERR      = 0x1E,
    MCU_LDD_READ_ERR    = 0x1F,
    MCU_LDD_WRITE_ERR       = 0x20,
    MCU_VOLTAGE_5V5     = 0x21,
    MCU_VOLTAGE_LDD_5V_1    = 0x22,
    MCU_VOLTAGESEN_N20V_1   = 0x23,
    MCU_VOLTAGE_SEN_1V8_1   = 0x24,
    MCU_VOLTAGE_SEN_3V3_1   = 0x25,
    MCU_VOLTAGE_VCC_LD     = 0x26,
    MCU_VOLTAGE_AVDD11_PLL  = 0x27,
    MCU_VOLTAGE_12V     = 0x28,
    MCU_VOLTAGE_AVDD11_1    = 0x29,
    MCU_VOLTAGE_DVDD11_1    = 0x2A,
    MCU_PMIC_READ_ERR       = 0x2B,
    MCU_FSYNC_ERR       = 0x2C,
    MCU_I2C_ERR         = 0x2D,
    MCU_NMI_ERR         = 0x2E,
    MCU_FILE_CHECK_ERR      = 0x2F,
    MCU_MODULE_DATA_CHECK_ERR = 0x30,
    MCU_MODULE_RUN_ERR      = 0x31,
    MCU_MODULE_INIT_ERR     = 0x32,
    MCU_CHIP_HIGH_TEMP      = 0x33,
    MCU_CHIP_LOW_TEMP       = 0x34,
    PMIC_BUCK1          = 0x35,
    PMIC_BUCK2          = 0x36,
    PMIC_BUCK3          = 0x37,
    PMIC_BUCK4          = 0x38,
    PMIC_RTC        = 0x39,
    PMIC_LDO2           = 0x3A,
    PMIC_LDO3           = 0x3B,
    PMIC_LDO4           = 0x3C,
    PMIC_LDO5           = 0x3D,
    PMIC_OVER_TEMP      = 0x3E,
    PMIC_CHIP_TEMP      = 0x3F,
} fault_id_e;



#endif