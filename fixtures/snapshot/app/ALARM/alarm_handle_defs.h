#ifndef ALARM_HANDLE_DEFS_H
#define ALARM_HANDLE_DEFS_H

#include <stdint.h>
#include <stddef.h>

//故障码
extern const uint16_t FAULT_OF_MCU_SEVERE_HIGH_TEMP;
extern const uint16_t FAULT_OF_MCU_HIGH_TEMP;           
extern const uint16_t FAULT_OF_MCU_LOW_TEMP;            
extern const uint16_t FAULT_OF_MCU_FLASH_ERASE_ERR;     
extern const uint16_t FAULT_OF_MCU_FLASH_WRITE_ERR;     
extern const uint16_t FAULT_OF_MCU_SPAD_READ_ERR;       
extern const uint16_t FAULT_OF_MCU_SPAD_WRITE_ERR;      
extern const uint16_t FAULT_OF_MCU_LDD_READ_ERR;        
extern const uint16_t FAULT_OF_MCU_LDD_WRITE_ERR;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_5V5_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_5V5_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_LDD_5V_1_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_LDD_5V_1_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGESEN_N20V_1_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGESEN_N20V_1_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_SEN_1V8_1_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_SEN_1V8_1_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_SEN_3V3_1_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_SEN_3V3_1_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_VCC_LD_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_VCC_LD_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_AVDD11_PLL_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_AVDD11_PLL_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_12V_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_12V_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_AVDD11_1_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_AVDD11_1_SEVERE;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_DVDD11_1_GENERAL;
extern const uint16_t FAULT_OF_MCU_VOLTAGE_DVDD11_1_SEVERE;
extern const uint16_t FAULT_OF_MCU_PMIC_READ_ERR;       
extern const uint16_t FAULT_OF_MCU_FSYNC_ERR;           
extern const uint16_t FAULT_OF_MCU_I2C_ERR;             
extern const uint16_t FAULT_OF_MCU_NMI_ERR;             
extern const uint16_t FAULT_OF_MCU_FILE_CHECK_ERR;      
extern const uint16_t FAULT_OF_MCU_MODULE_DATA_CHECK_ERR; 
extern const uint16_t FAULT_OF_MCU_MODULE_RUN_ERR;     
extern const uint16_t FAULT_OF_MCU_MODULE_INIT_ERR;
extern const uint16_t FAULT_OF_MCU_CHIP_SEVERE_HIGH_TEMP;
extern const uint16_t FAULT_OF_MCU_CHIP_HIGH_TEMP;
extern const uint16_t FAULT_OF_MCU_CHIP_LOW_TEMP;

extern const uint16_t FAULT_OF_PMIC_BUCK1;             
extern const uint16_t FAULT_OF_PMIC_BUCK2;             
extern const uint16_t FAULT_OF_PMIC_BUCK3;             
extern const uint16_t FAULT_OF_PMIC_BUCK4;             
extern const uint16_t FAULT_OF_PMIC_RTC;               
extern const uint16_t FAULT_OF_PMIC_LDO2;              
extern const uint16_t FAULT_OF_PMIC_LDO3;              
extern const uint16_t FAULT_OF_PMIC_LDO4;              
extern const uint16_t FAULT_OF_PMIC_LDO5;              
extern const uint16_t FAULT_OF_PMIC_OVER_TEMP;         
extern const uint16_t FAULT_OF_PMIC_CHIP_TEMP;         

//bit位编号
extern const uint8_t BIT0_ID;
extern const uint8_t BIT1_ID;
extern const uint8_t BIT2_ID;
extern const uint8_t BIT3_ID;
extern const uint8_t BIT4_ID;
extern const uint8_t BIT5_ID;
extern const uint8_t BIT6_ID;
extern const uint8_t BIT7_ID;

//bit位值
extern const uint8_t BIT_VAL0;
extern const uint8_t BIT_VAL1;

//定义8个变量，分别对应不同bit位为1
extern const uint8_t BIT0_VAL1;
extern const uint8_t BIT1_VAL1;
extern const uint8_t BIT2_VAL1;
extern const uint8_t BIT3_VAL1;
extern const uint8_t BIT4_VAL1;
extern const uint8_t BIT5_VAL1;
extern const uint8_t BIT6_VAL1;
extern const uint8_t BIT7_VAL1;


//0x27 0x28 0x29寄存器拼接值
extern uint16_t reg_pmic_val;
//告警日志长度
extern const uint8_t single_alarm_log_len;

//pmic pgbuck1告警累计数
extern uint8_t pgbuck1_alarm_cnt;
//pmic pgbuck2告警累计数
extern uint8_t pgbuck2_alarm_cnt;
//pmic pgbuck3告警累计数
extern uint8_t pgbuck3_alarm_cnt;
//pmic pgbuck4告警累计数
extern uint8_t pgbuck4_alarm_cnt;
//pmic otempp告警累计数
extern uint8_t otempp_alarm_cnt;
//pmic otwarning告警累计数
extern uint8_t otwarning_alarm_cnt;
//pmic pgbuck1告警清除累计数
extern uint8_t pgbuck1_alarm_clear_cnt;
//pmic pgbuck2告警清除累计数
extern uint8_t pgbuck2_alarm_clear_cnt;
//pmic pgbuck3告警清除累计数
extern uint8_t pgbuck3_alarm_clear_cnt;
//pmic pgbuck4告警清除累计数
extern uint8_t pgbuck4_alarm_clear_cnt;
//pmic otempp告警清除累计数
extern uint8_t otempp_alarm_clear_cnt;
//pmic otwarning告警清除累计数
extern uint8_t otwarning_alarm_clear_cnt;

//告警日志cdb上传起始地址
extern uint16_t alarm_log_upload_addr;
//性能日志cdb上传起始地址
extern uint16_t perf_log_upload_addr;
//操作日志cdb上传起始地址
extern uint16_t operate_log_upload_addr;
//告警日志记录起始地址
extern const uint16_t log_record_first_addr;
//告警日志记录尾地址
extern const uint16_t log_record_tail_addr;
//下一条告警日志记录地址
extern const uint16_t log_next_record_addr;
//下一条告警日志读取地址
extern const uint16_t log_next_read_addr;
//下一条告警日志记录长度
extern const uint8_t log_next_record_len;
//下一条告警日志读取长度
extern const uint8_t log_next_read_len;
//每条告警日志的长度
extern const uint8_t log_record_len;
//每条性能日志的长度
extern const uint8_t perf_log_record_len;
//性能日志下一条记录地址
extern const uint16_t perf_log_next_record_addr;
//性能日志下一条读地址
extern const uint16_t perf_log_next_read_addr;
//性能日志记录起始地址
extern const uint16_t perf_log_record_first_addr;
//性能日志记录尾地址
extern const uint16_t perf_log_record_tail_addr;
//cdb上传告警日志的长度
extern const uint8_t cdb_upload_alarm_log_len;
//cdb上传告警日志的条数
extern uint8_t valid_alarm_log_count;
//cdb上传性能日志的长度
extern const uint16_t cdb_upload_perf_log_len;
//cdb上传性能日志的条数
extern uint8_t valid_perf_log_count;
//cdb上传操作日志的长度
extern const uint16_t cdb_upload_operate_log_len;
//每条操作日志长度
extern const uint8_t operate_log_record_len;
//cdb上传操作日志的条数
extern uint8_t valid_operate_log_count;
//操作日志下一条记录地址
extern const uint16_t operate_log_next_record_addr;
//操作日志下一条读地址
extern const uint16_t operate_log_next_read_addr;
//操作日志记录起始地址
extern const uint16_t operate_log_record_first_addr;
//操作日志记录尾地址
extern const uint16_t operate_log_record_tail_addr;

//pmic寄存器配置结构体
typedef struct 
{
    uint8_t pgbuck1_alarm           : 1;  //pgbuck1故障
    uint8_t pgbuck2_alarm           : 1;  //pgbuck2故障
    uint8_t pgbuck3_alarm           : 1;  //pgbuck3故障
    uint8_t pgbuck4_alarm           : 1;  //pgbuck4故障
    uint8_t otempp_alarm            : 1;  //otempp故障
    uint8_t otwarning_alarm         : 1;  //otwarning故障
    uint8_t reserved                : 2;  //预留位 
}pmic_err_info_t;

//pmic寄存器
extern pmic_err_info_t pmic_alarm_register;


//E2P写入状态枚举
typedef enum : uint8_t
{
    E2P_WRITE_IDLE    = 0,  // 空闲：未开始写入/写入完成
    E2P_WRITE_BUSY    = 1   // 正忙：正在执行写入操作
} E2P_WriteStatusTypeDef;

//E2P是否写入忙状态
extern E2P_WriteStatusTypeDef e2p_write_status;

/* 初始化状态枚举 */
typedef enum {
    INIT_SUCCESS = 0U,  /* 初始化成功 */
    INIT_FAILED  = 1U   /* 初始化失败 */
} InitStatusTypeDef;

typedef enum
{
    INIT_ERR_NONE       = 0U,    // 无器件初始化失败（全部正常）
    INIT_ERR_SPAD       = 1U,    // 仅SPAD初始化失败
    INIT_ERR_LDD        = 2U,    // 仅LDD初始化失败
    INIT_ERR_SPAD_LDD   = 3U     // SPAD、LDD均初始化失败
}InitErrorStatusTypeDef;

//spad初始化是否成功
extern InitStatusTypeDef spad_init_status;
//ldd初始化是否成功
extern InitStatusTypeDef ldd_init_status;

//告警级别
typedef enum : uint8_t{
    ALARM_LEVEL_NONE = 0,
    ALARM_LEVEL_GENERAL, 
    ALARM_LEVEL_SERIOUS        
} alarm_level_e;

//告警发生标志
typedef enum : uint8_t{
    ALARM_DISAPPEAR = 0,
    ALARM_OCCURRED
}alarm_occurred_state_e;

//mcu adc告警故障类别
typedef enum : uint8_t{
    ALARM_TYPE_NONE = 0,
    ALARM_TYPE_VOLTAGE_LOW_GENERAL,
    ALARM_TYPE_VOLTAGE_LOW_SERIOUS,
    ALARM_TYPE_VOLTAGE_HIGH_GENERAL,
    ALARM_TYPE_VOLTAGE_HIGH_SERIOUS
}mcu_adc_alarm_type_e;


// 取消字节对齐，按1字节紧凑排列
#pragma pack(push, 1) 

//所有告警的公共部分 即告警结构体的头
typedef struct {
    uint32_t run_time_total;    //realtime(s)      
    uint16_t alarm_id;          //故障id           
    alarm_level_e  alarm_level; //故障级别           
    alarm_occurred_state_e  alarm_occur_state;  //故障产生或消失 
    uint8_t  primary_reg_value; // 一级寄存器值  
    uint8_t  secondary_reg_value; // 二级寄存器值
} alarm_common_head_t;

//中断及读写异常结构体
typedef struct{
    alarm_common_head_t head;
	uint8_t error_cnt;           //出错累计次数
    uint8_t reserve_param[5];    // 预留位
}interrupt_alarm_log_t;

//pmic异常结构体
typedef struct{
    alarm_common_head_t head;
    uint16_t pmic_reg_val;        //0x27 0x28 0x29寄存器值拼接结果
    uint8_t reserved[4];         //预留位
}pmic_alarm_log_t;

//mcu温度告警日志结构体
typedef struct{
    alarm_common_head_t head;
	uint8_t error_cnt;
    uint8_t current_temp;       //当前板温值
    uint8_t  reserve_param[4];   // 预留位
}mcu_temp_alarm_log_t;

//mcu初始化日志结构体
typedef struct{
    alarm_common_head_t head;
		uint8_t init_fail_device;   //1:spad 2:ldd 3:spad和ldd
    uint8_t  reserve_param[5];   // 预留位
}mcu_init_alarm_log_t;

/* nmi error type */
typedef enum : uint8_t{
    NMI_ERR_NONE = 0U,                      //无NMI故障
    NMI_ERR_SRAM_ECCM = (1U << 0),         //SRAM多比特不可纠正ECC错误
    NMI_ERR_FLASH_ECC = (1U << 1),         //FLASH ECC错误
    NMI_ERR_HXTAL_CLOCK = (1U << 2),       //HXTAL CLOCK错误
    NMI_ERR_TYPE_COUNT
}nmi_error_type_e;

typedef struct{
    alarm_occurred_state_e  alarm_occur_state;  //nmi故障是否产生标志
    nmi_error_type_e error_type;  //nmi故障类型
    uint8_t count; //nmi故障累计次数
    uint32_t alarm_time;
}nmi_err_t;


//nmi故障结构体
typedef struct{
    alarm_common_head_t head;
    uint8_t error_count;        // 故障累计发生次数
    nmi_error_type_e error_type;  // 故障类型
    uint8_t reserved[4];         //预留位 
}nmi_alarm_log_t;

//mcu adc故障结构体
typedef struct{
    alarm_common_head_t head;
    mcu_adc_alarm_type_e alarm_type; //故障类型
    uint16_t alarm_voltage;  //故障电压值
    uint16_t alarm_threshold;  //告警电压阈值
    uint8_t board_temp;
}mcu_adc_alarm_log_t;

typedef union {
    alarm_common_head_t     head;           // 直接访问公共头部（排序用）
    interrupt_alarm_log_t   interrupt;
    nmi_alarm_log_t         nmi;
    mcu_temp_alarm_log_t    mcu_temp;
    mcu_init_alarm_log_t    mcu_init;
    pmic_alarm_log_t        pmic;
    mcu_adc_alarm_log_t     mcu_adc;
    uint8_t                 raw[16];        // 原始16字节数据
} alarm_log_union_t;

// 恢复默认对齐
#pragma pack(pop) 

//函数返回结果
typedef enum : uint8_t
{
    FUNC_STATUS_SUCCESS = 0,  // 函数调用成功
    FUNC_STATUS_FAILED  = 1   // 函数调用失败
} func_status_e;

typedef enum : uint8_t 
{
    // MCU 相关故障（索引 0~24 留空，保持显式编号不变）
    FaultOfMcuSevereHighTemp = 25,      //MCU板温 严重高温故障
    FaultOfMcuHighTemp = 26,            // MCU板温 一般高温故障    
    FaultOfMcuLowTemp = 27,             // MCU板温 低温故障    
    FaultOfMcuFlashEraseErr = 28,       // MCU Flash 擦除错误 
    FaultOfMcuFlashWriteErr = 29,       // MCU Flash 写入错误 
    FaultOfMcuSpadReadErr = 30,         // MCU 读取 SPAD 错误 
    FaultOfMcuSpadWriteErr = 31,        // MCU 写入 SPAD 错误 
    FaultOfMcuLddReadErr = 32,          // MCU 读取 LDD 错误  
    FaultOfMcuLddWriteErr = 33,         // MCU 写入 LDD 错误
    FaultOfMcuVoltage5V5General = 34,          // MCU 5.5V 电压一般故障
    FaultOfMcuVoltage5V5Severe = 35,          // MCU 5.5V 电压严重故障
    FaultOfMcuVoltageLdd5V1General = 36,       // MCU 检测 LDD 5V_1 电压一般故障
    FaultOfMcuVoltageLdd5V1Severe = 37,       // MCU 检测 LDD 5V_1 电压严重故障
    FaultOfMcuVoltageSenN20V1General = 38,     // MCU 检测 -20V_1 电压一般故障
    FaultOfMcuVoltageSenN20V1Severe = 39,     // MCU 检测 -20V_1 电压严重故障
    FaultOfMcuVoltageSen1V81General = 40,      // MCU 检测 1.8V_1 电压一般故障 
    FaultOfMcuVoltageSen1V81Severe = 41,      // MCU 检测 1.8V_1 电压严重故障 
    FaultOfMcuVoltageSen3V31General = 42,      // MCU 检测 3.3V_1 电压一般故障 
    FaultOfMcuVoltageSen3V31Severe = 43,      // MCU 检测 3.3V_1 电压严重故障 
    FaultOfMcuVoltageVccLdGeneral = 44,       // MCU 检测 VCC_LD 电压一般故障
    FaultOfMcuVoltageVccLdSevere = 45,       // MCU 检测 VCC_LD 电压严重故障
    FaultOfMcuVoltageAvdd11PllGeneral = 46,  // MCU 检测 AVDD11_PLL 电压一般故障
    FaultOfMcuVoltageAvdd11PllSevere = 47,   // MCU 检测 AVDD11_PLL 电压严重故障
    FaultOfMcuVoltage12VGeneral = 48,          // MCU 12V 电压一般故障
    FaultOfMcuVoltage12VSevere = 49,          // MCU 12V 电压严重故障
    FaultOfMcuVoltageAvdd111General = 50,      // MCU 检测 AVDD11_1 电压一般故障 
    FaultOfMcuVoltageAvdd111Severe = 51,      // MCU 检测 AVDD11_1 电压严重故障 
    FaultOfMcuVoltageDvdd111General = 52,      // MCU 检测 DVDD11_1 电压故障
    FaultOfMcuVoltageDvdd111Severe = 53,      // MCU 检测 DVDD11_1 电压故障
    FaultOfMcuPmicReadErr = 54,         // MCU 读取 PMIC 错误           
    FaultOfMcuFsyncErr = 55,            // MCU 帧同步错误               
    FaultOfMcuI2cErr = 56,              // MCU I2C 通信错误   
    FaultOfMcuNmiErr = 57,              // MCU 不可屏蔽中断错误  
    FaultOfMcuFileCheckErr = 58,        // MCU 文件校验错误      
    FaultOfMcuModuleDataCheckErr = 59,  // MCU 模块数据校验错误 
    FaultOfMcuModuleRunErr = 60,        // MCU 模块运行错误      
    FaultOfMcuModuleInitErr = 61,       // MCU 模块初始化错误
    FaultOfMcuChipSevereHighTemp = 62,  //MCU芯片温度严重告警
    FaultOfMcuChipHighTemp = 63,        //MCU芯片温度一般告警
    FaultOfMcuChipLowTemp = 64,         //MCU芯片温度过低告警  

    // PMIC（电源管理芯片）相关故障
    FaultOfPmicBuck1 = 65,              // PMIC BUCK1 故障  
    FaultOfPmicBuck2 = 66,              // PMIC BUCK2 故障  
    FaultOfPmicBuck3 = 67,              // PMIC BUCK3 故障  
    FaultOfPmicBuck4 = 68,              // PMIC BUCK4 故障  
    FaultOfPmicRtc = 69,                // PMIC RTC 故障    
    FaultOfPmicLdo2 = 70,               // PMIC LDO2 故障   
    FaultOfPmicLdo3 = 71,               // PMIC LDO3 故障   
    FaultOfPmicLdo4 = 72,               // PMIC LDO4 故障   
    FaultOfPmicLdo5 = 73,               // PMIC LDO5 故障   
    FaultOfPmicOverTemp = 74,           // PMIC 过温故障     
    FaultOfPmicChipTemp = 75,            // PMIC 芯片温度故障  
	FaultMax = 76
} FaultCode;

// 128位 故障状态变量 = 2个64位组合
typedef union {
    uint64_t w[2];       // w[0] = bit0~63，w[1] = bit64~127
    struct {
        uint64_t low;    // 低64位  bit0~63
        uint64_t high;   // 高64位  bit64~127
    };
} fault_status_t;

// 全局故障变量
extern fault_status_t fault_status_all;

/**
 * @brief 模组工作状态枚举
 * @note 对应寄存器地址 0x1008
 */
typedef enum : uint8_t
{
    MODULE_STATE_READY          = 0x00,      // 打流正常关闭
    MODULE_STATE_STREAM_ON      = 0x01,      // 打流正常开启
    MODULE_STATE_FAULT          = 0x02,      // 模组内检测到异常自主关闭
} ModuleWorkState_t;

//用于记录每个uint8_t寄存器中 每个bit的设置次数
typedef struct {
    uint8_t bit_count[8];  // 每个元素对应一个bit(0~7)的计数
} bit_count_t;

extern bit_count_t alarm_register_0x101C_cnt;
extern bit_count_t alarm_register_0x101D_cnt;
extern bit_count_t alarm_register_0x1020_cnt;
extern bit_count_t alarm_register_0x1021_cnt;
extern bit_count_t alarm_register_0x1022_cnt;
extern bit_count_t alarm_register_0x1023_cnt;
extern bit_count_t alarm_register_0x1024_cnt;
extern bit_count_t alarm_register_0x1025_cnt;
extern bit_count_t alarm_register_0x1026_cnt;



/* 将 16B 本板告警转成 32B 环记录写入 EEPROM 0x2040（不再写旧 16B 槽） */
uint8_t write_alarmlog_to_eeprom(void *alarm_st, uint8_t struct_size);

//停流
void stop_flow();

//启流
void start_flow();

//将uint8_t类型变量的指定bit位置为1，其他bit位不变, 并添加累计数
void set_uint8_bit_count(uint8_t *p_data, bit_count_t *p_count, uint8_t bit_num);

//将uint8_t类型变量的指定bit位置为0，其他bit位不变， 并添加累计数
void clear_uint8_bit_count(uint8_t *p_data, bit_count_t *p_count, uint8_t bit_num);


//拉高ERR_PIN
void pull_up_err_pin(void);

//拉低ERR_PIN
void pull_down_err_pin(void);


//标记故障发生（对应bit位置1）
void fault_set(uint8_t fault_id);

//清除故障状态（对应bit位清0）
void fault_clear(uint8_t fault_id);

//查询某故障是否发生
int fault_check(uint8_t fault_id);

//判断fault_status_all中指定bit区间内是否全为0（无故障）
uint8_t is_fault_range_all_zero(uint8_t start_bit, uint8_t end_bit);

//告警日志头初始化
uint8_t alarm_log_init(void);



//告警容器定义
#define ALARM_CONTAINER_MAX_SIZE  10

// 静态数组容器：排序规则 -> 告警级别从高到低
typedef struct {
    alarm_log_union_t logs[ALARM_CONTAINER_MAX_SIZE];
    uint8_t count;  // 当前有效日志数量
} alarm_container_t;

// 全局静态容器（初始化全0）
extern alarm_container_t s_alarm_container;

//插入一条告警日志到容器，自动按级别从高到低排序
uint8_t alarm_container_insert(alarm_log_union_t log);

//取出并移除一条最高优先级告警
uint8_t alarm_container_get_highest(alarm_log_union_t *out_log);

// 获取当前容器日志数量
uint8_t alarm_container_get_count(void);

// 清空容器
void alarm_container_clear(void);

//获取E2P写入状态
E2P_WriteStatusTypeDef get_e2p_write_status(void);

//BKP模块初始化
void bkp_init(void);

//写入故障信息到BKP备份寄存器
void bkp_fault_write(nmi_err_t *nmi_fault_info);

//从BKP读取故障信息
uint8_t bkp_fault_read(nmi_err_t *nmi_fault_info);

//清除BKP寄存器
void bkp_clear_nmi_err(void);

void bkp_crash_log_write(uint8_t crash_type);
uint8_t bkp_crash_log_read(void);
void bkp_clear_crash_log(void);



#endif