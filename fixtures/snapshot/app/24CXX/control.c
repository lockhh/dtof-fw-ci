#include "stdio.h"
#include "gd32a50x.h"
#include "gd32a50x_gpio.h"
#include "systick.h"
#include "adc.h"
#include "i2c.h"
#include "mpq_7920.h"
#include "timer.h"
#include "control.h"
#include "mpq_7920.h"
#include "gpio.h"
#include "bootloader.h"
#include "exti.h"
#include "bl24c256.h"
#include "cdb.h"
#include "log.h"
#include "life_cnt.h"
#include <string.h>
#include <math.h>   // round 函数需要
#include "alarm_handle_defs.h"
#include "mcu_interrupt_alarm.h"
#if ENABLE_FAULT_INJECTION_TEST
#include "alarm_injection_test.h"
#endif
#include "sg_api_sync.h"  /* TODO(cleanup): I2C 启停流/打火/打光仍走 sync；改异步后删 */
#include "board_hw_config.h"

/* Keil Watch：关/开打光 API 联调 */
/* TODO(cleanup): 纯 Watch 计数/状态，业务未读；验证完可删三变量及 laser_light 内赋值 */
volatile uint8_t  g_laser_light_last_on;   /* 最近一次写入 0/1 */
volatile uint8_t  g_laser_light_api_st;    /* 回 0x1000：成功0；失败 (step<<4)|sg_status */
volatile uint16_t g_laser_light_call_cnt;  /* 每调一次 API +1 */
volatile uint8_t  g_laser_light_fail_step; /* 0=OK；1=0x0144 长PCH 2=0x0146 短PCH */
#define BOOT_JUMP_ADDR                (*(volatile uint32_t *)0x08005860)//决定跳转指令往哪边跳
#define JUMP_SPAD_LDD_INIT_THIS_TIME  (*(volatile uint32_t *)0x08005420)//决定此次是否跳过SPAD和LDD的初始化
// 强光照射 - MPD背景光读数过大 阈值1
uint16_t MPD_BG_LIGHT_OVER_THRESHOLD = 3000;
// 镜片脱落 - MPD背景光读数过小 阈值2
uint16_t MPD_BG_LIGHT_UNDER_THRESHOLD = 500;
// 人眼安全 - MPDtotal打光读数过高 阈值3
uint16_t MPD_TOTAL_OVER_THRESHOLD = 45000;
// 激光器异常 - MPD total打光读数过低 阈值4
uint16_t MPD_TOTAL_UNDER_THRESHOLD = 5000;
//MPD故障累计阈值最大值
uint8_t MPD_ALARM_MAX_CNT = 10;

struct _HANDWARE_A_OR_B_ a_or_b={0}; /* 上电后由 PA8/PA9 填成 0x00/0x10 */ 
//struct _ADC_SAMPLE adc_sample={0};//存ADC采样值
//struct _PMIC pmic={0};
struct _TRIGGER trigger={0};
struct _STATE state = {0};
struct _FLAG_OF_ERROR flag_of_error={0};
struct _LIMIT limit ={100,-20};
struct _BUFFER buffer = {0};
struct _PASS_THROUGH pass_through = {0};
struct _ERR_RECORD err_record = {0};
struct _SYNC_SIGNAL sync_signal = {0};
struct _COB_TEST cob __attribute__((section("fct_result"), used)) = {0};
struct _CONTROL_FLASH control_flash= {0};
struct _FLASH_FLAG flash_flag= {0};
struct _RUN_TIME run_time= {0}; 
struct _STAND_BY stand_by= {0};
struct _PRODUCT product= {0};
struct _EXECUTE_CONTROL execute_control= {0};
struct _CONFIG_READ_BACK config_read_back= {0};//
struct _MPD mpd= {0}; 
struct _N20_voltage n20_voltage= {0};
struct FCT_ERR_RECORD fct_err_record={0};
#if ENABLE_FAULT_INJECTION_TEST
struct _FAULT_INJECTION fault_injection={0};
#endif
struct _OTP_HEAD otp_head={0,0,0,0,0x01,0x02,0x00,0x02,0x5e,0xc4,0,0,0,0,0,0,0,0,0,0,0,0,0,0};//OTP初始化头信息
error_status_internal_reg_m reg_contents = {0};
//uint32_t log_at_control=0;
static const uint8_t software_version[8] __attribute__((section(".rodata"))) = {
    0x56, 0x32, 0x2E, 0x32, 0x2E, 0x30, 0x00, 0x00   /* "V2.2.0\0\0" */
};
struct _IIC1_REGISTER_MAP iic1_register_map __attribute__((section("iic1_reg_section"), used))= {
    .base_message_register_map=
    {
    // 高八位0x00,低八位为索引值
        //value+寄存器起始地址    
        0x00, 0x04,//0x00:接口协议版本,长度：2
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,//预留
        0x00, 0x00, 0x00, 0x00,//0x08,保留
        0x00, 0x00, 0x00, 0x00,//0x0C,保留
        0x48, 0x55, 0x41, 0x57, 0x45, 0x49, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,//0x10:厂商名称：HUAWEI
        0x54, 0x4D, 0x2D, 0x46, 0x53, 0x31, 0x48, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,//0x20:模组型号：16个ascii码 (TM-FS1H)
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,//0x30:保留
        0x10, 0x00,//0x40:模组硬件版本号,长度：2  // PA8=0x10, PA9=0x01；八通道=0x10
        //FLASH_U8(0x08005050),FLASH_U8(0x08005051),FLASH_U8(0x08005052),FLASH_U8(0x08005053),
        0x32, 0x30, 0x32, 0x35, 0x31, 0x32, 0x31, 0x30, //0x42: 模组生产日期，长度8
        0x00, 0x00,0x00,0x00,0x00,0x00,//0x4a,保留
        0x01, 0x3C,//0x50:模组bootloader版本号,长度：2, //暂用1.60
        0xA2, 0x0B,//0x52:模组软件版本号,长度：2        // A209 = git v0.2.9
        0x01,//0x54:模组制造版本标志,长度：1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0x55 保留
        0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,//0x60:模组序列号：20个ascii码
        0x20, 0x20, 0x20, 0x20, 
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,//0x74 保留
        0x37, 0x30, 0x32, 0x30, 0x30, 0x31, 0x32, 0x38, 0x30, 0x41, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, //0x80:车厂定义的模组型号，长度：16 ASCII NUT(0h)填补 //奇瑞 702001280AA
        0x30, 0x2E, 0x30, 0x2E, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0x90:车厂定义的硬件版本号，长度：16 ASCII NUT(0h)填补
        0x30, 0x30, 0x2E, 0x30, 0x31, 0x2E, 0x33, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0xa0:车厂定义的app软件版本号，长度：32 ASCII NUT(0h)填补
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0xc0:车厂定义的bootloader软件版本号，长度：32 ASCII NUT(0h)填补
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0xe0:车厂定义的SN号，长度：32 ASCII NUT(0h)填补
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 
    },
    .control_register_map=
    {
        // 高八位0x80,低八位为索引值
        //value+寄存器起始地址   
        0x00,//0x00: 打流开关，长度为1
        0x00,//0x01: 数据输出模式选择：0x00代表Range模式，0x01代表echo模式，0x10代表RawData模式
        0x00,0x00,0x00,0x00,0x00,0x00, //0x02: 保留，长度6
        0x00,0x00,//0x08:Fsycn延时设置接口:Fsync信号触发到DTOF模组打流间额外增加的延时时间。0~800ms/0.1ms,长度2
        0x01,//0x0a：Fsync工作模式：0x00从5Hz、0x01从10Hz、0x10主10Hz；TODO(fire_rate_verify)临时：0x02从1Hz、0x03关TIMER19(保持外触启流)
        0x12,//0x0b: 设置帧数据EBD数据类型ID，支持：0x12、0x2A、0x31~0x37；
        0x00,0x00,//0x0c: 刻痕寄存器可选使用，用于识别配置丢失、运行异常的常规机制。默认值0。
        0x00,//0x0e:bank关闭控制位,RO,域控只有读的权力，bit0~11:bank1~12,0x00代表该bank正常使用，0x01代表该bank关闭
        0x00,0x00,0x00,0x00,//0x10,实时时间同步，该寄存器值为1970.1.1起秒数，长度为4
        0x00,//0x14,模组SPAD负高压，长度为1
        0x00,//0x15,关闭/开启打光：0关=长短PCH=0；1开=长200/短100
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  //0x16,保留，长度为10
        0x0a, // 0x20,设置模组帧率，支持值：5、10、20Hz，长度为1
        0x00,0x00,//0x21,保留固定为0,长度为2
        0x00,// 0x23 保留，长度为1
        0x00,0x2C,//0x24,预打光次数=短距 shot，大端，默认 44
        0x00,// 0x26 保留，长度为1
        0x05,0xDC,//0x27,正式打光次数=长距 shot，大端，默认 1500
    },
    .performance_register_map=
    {
        0
    },
    .error_status_register_map=
    {
        0
    },
};
//uint8_t control_old_buffer[256]={0};
//struct _IIC1_REGISTER_MAP_LENTH iic1_register_map_lenth = {
//    .base_message_register_lenth   = { [0 ... 255] = 1 },
//    .control_register_lenth        = { [0 ... 255] = 1 },
//    .performance_register_lenth    = { [0 ... 255] = 1 },
//    .error_status_register_lenth   = { [0 ... 255] = 1 },
//};
//typedef struct {
//    uint8_t reg_addr;  // 地址
//    uint8_t reg_answer_lenth; // 有效数据长度
//} i2c_reg_map_lenth;
//const i2c_reg_map_lenth base_message_reg_config[] = 
//      {
//              {0x00, 2},    // 接口协议版本
//              {0x02, 6},    // 保留
//              {0x08, 4},    // 保留
//              {0x0C, 4},    // 保留
//              {0x10, 16},   // 厂商名称
//              {0x20, 16},   // 模组型号
//              {0x30, 16},   // 保留
//              {0x40, 2},    // 模组版本号
//              {0x42, 8},    // 生产日期
//              {0x4a, 6},    // 保留
//              {0x50, 2},    // bootloader版本号
//              {0x52, 2},    // 模组软件版本号
//              {0x54, 1},    // 模组制造版本标志
//              {0x55, 11},   // 保留
//              {0x60, 20},   // 模组序列号
//              {0x74, 11},   // 保留
//              {0x80, 16},   // 车厂定义的模组型号：零部件号
//              {0x90, 16},   // 遵循车厂格式的硬件版本号
//              {0xa0, 32},   // 遵循车厂格式的APP软件版本号
//              {0xC0, 32},   // 遵循车厂格式的bootloader软件版本号
//              {0xe0, 32},   // 遵循车厂格式的SN号
//      };
//const i2c_reg_map_lenth control_reg_config[] = 
//      {
//              {0x00, 1},    // 打流开关
//              {0x01, 1},    // 数据输出模式选择
//              {0x02, 6},    // 保留
//              {0x08, 2},    // Fsycn延时设置接口
//              {0x0a, 1},    // Fsycn延时设置接口
//              {0x0b, 1},    // 设置帧数据EBD数据类型
//              {0x0c, 2},    // 刻痕寄存器
//              {0x0e, 2},    // 打流时BANK关闭寄存器
//              {0x10, 4},    // 实时时间同步
//              {0x14, 1},    // 模组SPAD负高压关闭控制
//              {0x20, 1},    // 模组帧率设置
//              {0x21, 2},    // 保留
//              {0x23, 1},    // 保留
//              {0x24, 2},    // 预打光次数设置
//              {0x26, 2},    // 保留
//              {0x27, 2},    // 正式打光次数设置               
//      };
//const i2c_reg_map_lenth error_status_reg_config[] = 
//      {
//              {0x00, 1},    // 模组正在执行寄存器写入的操作
//              {0x02, 6},    // 保留
//              {0x07, 1},    // 模组软件运行状态
//              {0x08, 1},    // 模组工作状态
//              {0x09, 1},    // 模组实际打流状态
//              {0x0a, 1},    // 模组健侧的性能值就绪标志
//              {0x0b, 2},    // 模组SPAD负高压状态
//              //{0x0c, 15},    // 预留
//              {0x1c, 1},    // 模组告警概要寄存器1(一级) 
//              {0x1d, 1},    // 模组告警概要寄存器2(一级) 
//              {0x1e, 2},    // 保留
//              {0x20, 1},    // 模组综合温度告警定义(二级)
//              {0x21, 1},    // 模组输入电源告警定义(二级告警)
//              {0x22, 1},    // 模组内部电源告警定义(二级) 
//              {0x23, 1},    // 模组TX告警定义(二级) 
//              {0x24, 1},    // 模组RX告警定义(二级) 
//              {0x25, 1},    // 模组帧触发信号(输入信号)告警定义(二级)
//              {0x26, 1},    // 模块数据/运行失效告警概要(二级)
//              {0x27, 8},    // 预留
//              {0x30, 16},    // 模组二级告警中断抑制位(MASK)：(与1020h~102fh告警区域位一一对应)
//      };
//const i2c_reg_map_lenth performance_reg_config[] = 
//      {
//              {0x00, 4},    // 模组累计运行时间
//              {0x04, 2},    // 模组温度
//              {0x06, 2},    // 模组供电电压检测
//              {0x08, 2},    // 预留
//              {0x0a, 2},    // 预留
//              {0x10, 2},    // RX器件温度
//              {0x12, 2},    // LDD温度
//              {0x14, 2},    // 预留
//              {0x18, 2},    // 预留
//              {0x1A, 2},    // 模组内电源3.3V电压
//              {0x1C, 2},    // 预留
//              {0x1E, 2},    // 模组内电源1.1V电压
//              {0x20, 2},    // 模组内驱动电压
//              {0x22, 2},    // 预留
//              {0x24, 2},    // 模组内电源1.2V电压
//      };
uint8_t open_for_repair_key[64] = {//63个开启产线介入的功能：PLEASE ASK TMXW TO OPEN THE RETURN-TO-FACTORY REPAIR FUNCTION
    0x50,0x4C,0x45,0x41,0x53,0x45,0x20,0x41,0x53,0x4B,0x20,0x54,0x4D,0x58,0x57,
    0x20,0x54,0x4F,0x20,0x4F,0x50,0x45,0x4E,0x20,0x54,0x48,0x45,0x20,0x52,0x45,
    0x54,0x55,0x52,0x4E,0x2D,0x54,0x4F,0x2D,0x46,0x41,0x43,0x54,0x4F,0x52,0x59,
    0x20,0x52,0x45,0x50,0x41,0x49,0x52,0x20,0x46,0x55,0x4E,0x43,0x54,0x49,0x4F,
    0x4E
};
uint8_t shut_for_repair_key[64] = {//63个关闭产线介入的功能：PLEASE ASK TMXW TO OPEN THE RETURN-TO-FACTORY REPAIR FUNCTION
    0x50,0x4C,0x45,0x41,0x53,0x45,0x20,0x41,0x53,0x4B,0x20,0x54,0x4D,0x58,0x57,
    0x20,0x54,0x4F,0x20,0x53,0x48,0x55,0x54,0x20,0x54,0x48,0x45,0x20,0x52,0x45,
    0x54,0x55,0x52,0x4E,0x2D,0x54,0x4F,0x2D,0x46,0x41,0x43,0x54,0x4F,0x52,0x59,
    0x20,0x52,0x45,0x50,0x41,0x49,0x52,0x20,0x46,0x55,0x4E,0x43,0x54,0x49,0x4F,0x4E
};
void system_init(void)
{
    pin_init_config();
    adc_init();
    timer6_config();
    timer1_config();
    pwm_out_10hz(); 
    i2c1_register_map_initial();
    pmic_init();
    /* 本板是 DTOF05 A 样。不要开上一代 B 样的 nmi_handler_init（PA8 兼 NMI）。
     * 死机日志只需要备份域可写。 */
    bkp_init();
    delay_1ms(1);
    /* Flash 三计数：须在写各类日志之前，保证 power_on_cnt 有效 */
    life_cnt_app_on_entry();
    iic1_register_map.error_status_register_map.SAPD_negative_voltage_status=0x40;
    exti_all_init();
    i2c1_init();
    /* I2C0(EEPROM) 在 pmic_init 已可用；写日志会 poll UART，未 init 时 poll 会空转 */
    system_log_init();
    write_op_log(0x0809, (uint32_t)1);  //记录初始化完成操作日志         
    spad_n20v_k_calc();
    err_record.spad_err=0;
    err_record.pmic_err=0;
    err_record.ldd_err=0; 
    state.sleep_execute_flag=0;
    state.wakeup_execute_flag=0;
    stand_by.mcu=1;
    stand_by.spad=0;
    stand_by.ldd=0;
    fct_err_record.flag_of_spad_exist = 0;
    fct_err_record.flag_of_ldd_exist = 0;
    fct_err_record.flag_of_pmic_exist = 0;
    uint8_t time_readback[4]={0};
    e2p_read(0x1ff0, &time_readback[0], 4);
    run_time.total_time=time_readback[0];
    run_time.total_time+=time_readback[1]<<8;
    run_time.total_time+=time_readback[2]<<16;
    run_time.total_time+=time_readback[3]<<24;

    if((FLASH_U8(0x08005500)!=0xff)&&(FLASH_U8(0x08005500)!=0x00))//判断首字节是否有效：不为0xff且不为0x00有效, 数据有效才读否则就用软件中初始化的值
    {
        read_flash_anylength(0x08005500,&iic1_register_map.base_message_register_map[0x80],16);//获取零部件号车厂定义的模组型号，长度：16 ASCII NUT(0h)填补 //奇瑞 702001280AA
    }

    if((FLASH_U8(0x08005510)!=0xff)&&(FLASH_U8(0x08005510)!=0x00))//判断首字节是否有效：不为0xff且不为0x00有效, 数据有效才读否则就用软件中初始化的值
    {
        read_flash_anylength(0x08005510,&iic1_register_map.base_message_register_map[0x90],16);//获取车厂定义的车厂定义的硬件版本号，长度：16 ASCII NUT(0h)填补
    }
    /* 原计划从 0x08005520 读车厂 APP 软件版本(32B)到 map[0xa0]；现用固件内置默认值。
     * 该 Flash 段已临时复用为 SG 升级触发区(魔数/size/结果)，勿再打开此读。 */

    if((FLASH_U8(0x08005540)!=0xff)&&(FLASH_U8(0x08005540)!=0x00))//判断首字节是否有效：不为0xff且不为0x00有效, 数据有效才读否则就用软件中初始化的值
    {
        read_flash_anylength(0x08005540,&iic1_register_map.base_message_register_map[0xc0],32);//获取车厂定义的bootloader软件软件版本号，长度：32 ASCII NUT(0h)填补
    }

    if((FLASH_U8(0x08005560)!=0xff)&&(FLASH_U8(0x08005560)!=0x00))//判断首字节是否有效：不为0xff且不为0x00有效, 数据有效才读否则利用其他信息拼接而成
    {
        read_flash_anylength(0x08005560,&iic1_register_map.base_message_register_map[0xe0],32);//获取车厂定义的SN号，长度：32 ASCII NUT(0h)填补
    }
    else
    {
        for(int i =0;i<13; i++)
        {
            if(i<=7)
            {
                iic1_register_map.base_message_register_map[0xe0+i]=FLASH_U8(0x08005050+i);//PCB生产日期
            }
            if(i==8)
            {
                iic1_register_map.base_message_register_map[0xe0+i]=0x31;
            }
            if(i>=9&&i<13)
            {
                iic1_register_map.base_message_register_map[0xe0+i]=FLASH_U8(0x08005048+i-9);
            }
        }
    }
}

void i2c1_register_map_initial(void)//i2C映射的东西都要写在这里
{
    iic1_register_map.error_status_register_map.module_work_status=0x01;
    iic1_register_map.error_status_register_map.module_software_run=0x00;
    /* 刻痕：每次进 App 写成 6；Host 再写非 6，读回 6 说明中间复位过 */
    iic1_register_map.error_status_register_map.scratch[0] = ABN_RESET_SCRATCH_BOOT;
    iic1_register_map.error_status_register_map.scratch[1] = 0U;

    /*******硬件版本号确认********/
    /* PA8=高位 0x10，PA9=低位 0x01；八通道单板=0x10，四通道废案=0x00 */
    {
        uint8_t hw_ver = 0U;
        if(gpio_input_bit_get(GPIOA, GPIO_PIN_8) == SET) {
            hw_ver |= 0x10U;
        }
        if(gpio_input_bit_get(GPIOA, GPIO_PIN_9) == SET) {
            hw_ver |= 0x01U;
        }
        iic1_register_map.base_message_register_map[0x40] = hw_ver;
        iic1_register_map.base_message_register_map[0x41] = 0x00U;
    }
    
    /*******生产日期********/
    for(int i =0;i<8;i++)
    {
        iic1_register_map.base_message_register_map[0x42+i]=FLASH_U8(0x08005050+i);//生产日期
    }
    /*******产品SN********/
    for(int i =0;i<16;i++)
    {
        iic1_register_map.base_message_register_map[0x60+i]=FLASH_U8(0x08005040+i);//
    }

    if((stand_by.mcu==1)&&(stand_by.pmic==1))
    {
        stand_by.lidar=1;
        iic1_register_map.error_status_register_map.module_measured_performance_value_ready_flag=1;
    }
    otp_head_init();
    check_burn_mode();
    /*********20260415:以上为从i2c1_register_map_initial初始化挪出来的部份*******/   
}

void pass_through_process(void)
{
    if(pass_through.flag==1)
    {
        pass_through.answer=0x0;
        pass_through.write_or_read=pass_through.buffer[1];
        if(pass_through.write_or_read==WRITE)
        {
            switch(pass_through.buffer[0])
            {
                case 0x50:
                    pass_through.answer=0xffffffff;
                    break;
                case 0x60:
                    pass_through.answer=0xffffffff;
                    break;
                case 0xd2:
                    pass_through.addr=pass_through.buffer[5];
                    pass_through.value=pass_through.buffer[9];
                    mpq7920_write_reg(MPQ_I2C_ADDRESS,pass_through.addr,(uint8_t)pass_through.value);       
                    pass_through.answer=pass_through.value;
                    break;
                case 0x30:
                    pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                        +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                    pass_through.value=(pass_through.buffer[6]<<24)+(pass_through.buffer[7]<<16)
                        +(pass_through.buffer[8]<<8)+pass_through.buffer[9];    
                    pass_through.key_verify=read_flash(0x080050b8);//产线介入密码校验
                    if(pass_through.addr==0x080050b8)
                    {
                        if(flash_write_4_byte(pass_through.addr,pass_through.value))
                        {
                            pass_through.answer=pass_through.value;
                        }
                        else 
                        {
                            pass_through.answer=0x00;
                        }
                        break;
                    }
                    if(pass_through.key_verify==0x57584d54)//TMXW
                    {
                        if(flash_write_4_byte(pass_through.addr,pass_through.value))
                        {
                            pass_through.answer=pass_through.value;
                        }
                        else 
                        {
                            pass_through.answer=0x00;
                        }
                    }
                    break;
                case 0xa0://reserved
                    pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                        +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                    pass_through.value=(pass_through.buffer[6]<<24)+(pass_through.buffer[7]<<16)
                        +(pass_through.buffer[8]<<8)+pass_through.buffer[9];

                    if(e2p_write_any_lenth((uint16_t)pass_through.addr,&pass_through.buffer[6],4)==true)
                    {
                        pass_through.answer=pass_through.value;
                    }
                    else
                    {
                        if(pass_through.answer==0x0)
                        {
                            pass_through.answer=0xffffffff;
                        }
                        else
                        {
                            pass_through.answer=0;
                        }
                    }
                    break;
                case 0x31://restart 
                    pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                        +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                    pass_through.value=(pass_through.buffer[6]<<24)+(pass_through.buffer[7]<<16)
                        +(pass_through.buffer[8]<<8)+pass_through.buffer[9];    
                    if((pass_through.addr==0xaabbccdd)&&(pass_through.value==0xddccbbaa))
                    {
                        nvic_system_reset();
                    }
                    break;
                case 0x32://boot restart
                    pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                        +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                    pass_through.value=(pass_through.buffer[6]<<24)+(pass_through.buffer[7]<<16)
                        +(pass_through.buffer[8]<<8)+pass_through.buffer[9];    
                    if((pass_through.addr==0xaabbccdd)&&(pass_through.value==0xddccbbaa))
                    {
                        nvic_system_reset();
                    }
                    break;
                case 0x33://reserved
                    break;
                default:
                    break;          
                }
                    }
                    if(pass_through.write_or_read==READ)
                    {
                        switch(pass_through.buffer[0])
                    {
                case 0x50:
                    pass_through.answer=0xffffffff;
                    break;
                case 0x60:
                    pass_through.answer=0xffffffff;
                    break;
                case 0xd2:
                    pass_through.addr=pass_through.buffer[5];   
                    uint8_t pmic_read_re=0;
                    if(pmic_read_a_byte(pass_through.addr,&pmic_read_re))
                    {
                        pass_through.answer=pmic_read_re;
                    }
                    else
                    {
                        pass_through.answer=0xffffffff;
                    }
                    break;
                case 0x30:
                    pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                        +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                    pass_through.answer=read_flash(pass_through.addr);
                    break;
                case 0xa0://reserved
                    pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                        +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                    uint8_t read_temp_buf[4]={0};
                    if(e2p_read((uint16_t)pass_through.addr,&read_temp_buf[0],4)==1)
                    {
                        pass_through.answer=(read_temp_buf[0]<<24)+(read_temp_buf[1]<<16)+(read_temp_buf[2]<<8)+(read_temp_buf[3]<<0);
                    }
                    else
                    {
                        pass_through.answer=0xffffffff;
                    }   
                    break;
                default:
                    break;          
            }
        }   
    }
    pass_through.flag=0;
}
void app_exit(void)
{
    /* 5. 直接跳转到 0x08000EE5（app_to_boot_wait 入口）*/
    void (*boot_entry)(void) = (void (*)(void))0x08000eac;
    boot_entry();               // 永不返回
}
void pmic_err_detect (void)
{
    uint8_t read_temp_low =0;       
    uint8_t read_temp_high =0;
    uint8_t read_pmic_0x27 = 0;
    uint8_t read_pmic_0x28 = 0;
    uint8_t read_pmic_0x29 = 0;
    if(pmic_read_a_byte(0x027,&read_pmic_0x27)&&pmic_read_a_byte(0x29,&read_pmic_0x29)&&pmic_read_a_byte(0x28,&read_pmic_0x28))
    {
        read_temp_low = ~(read_pmic_0x27);
        fct_err_record.err_buff[0x3D]=read_pmic_0x27;
        delay_1ms(1);
        read_temp_high =0;
        
        read_temp_high = (~read_pmic_0x29)&0x04;
        fct_err_record.err_buff[0x3F]=read_pmic_0x29;

        err_record.pmic_err=(read_temp_high<<6)+read_temp_low;
        
        read_temp_high =0;
        read_temp_high = read_pmic_0x28&0xf0;
        err_record.pmic_err+=(read_temp_high<<8);
        fct_err_record.err_buff[0x3E]=read_pmic_0x28;
        if((read_pmic_0x27&0xf)!=0x0f || (read_pmic_0x29&0x04) !=0x04)
        {
            if(fct_err_record.flag_of_pmic_exist==0)
            {
                fct_err_record.flag_of_pmic_exist=1;
                write_fct_warning_log_to_e2p();
            }
        }
    }
    else
    {
        fct_err_record.flag_of_pmic_exist=0;
    }
    if(read_temp_low&0x01)
    {
        err_record.pmic_err_buck1_count+=1;
        err_record.pmic_err_buck1_time=run_time.total_time;
    }
    if(read_temp_low&0x02)
    {
        err_record.pmic_err_buck2_count+=1;
        err_record.pmic_err_buck2_time=run_time.total_time;
    }
    if(read_temp_low&0x04)
    {
        err_record.pmic_err_buck3_count+=1;
        err_record.pmic_err_buck3_time=run_time.total_time;
    }
    if(read_temp_low&0x08)
    {
        err_record.pmic_err_buck4_count+=1;
        err_record.pmic_err_buck4_time=run_time.total_time;
    }
    if(read_temp_low&0x10)
    {
        err_record.pmic_err_rtc_count+=1;
        err_record.pmic_err_rtc_time=run_time.total_time;
    }
    //if(read_temp_low&0x20)
    //{
    //  err_record.pmic_err_ldo2_count+=1;
    //}
    //if(read_temp_low&0x40)
    //{
    //  err_record.pmic_err_ldo3_count+=1;
    //}
    //if(read_temp_low&0x80)
    //{
    //  err_record.pmic_err_ldo4_count+=1;
    //}
    if(err_record.pmic_err&0x0100)
    {
        err_record.pmic_err_ldo5_count+=1;
        err_record.pmic_err_ldo5_time=run_time.total_time;
    }
    if(err_record.pmic_err&0x4000)
    {
        err_record.pmic_err_over_temp_count+=1;
        err_record.pmic_err_over_temp_time=run_time.total_time;
    }
    if(err_record.pmic_err&0x8000)
    {
        err_record.pmic_err_pre_temp_count+=1;
        err_record.pmic_err_pre_temp_time=run_time.total_time;
    }
    
}
void reset_bus_status(uint8_t address)
{
    i2c0_bus_hard_reset();
    i2c_deinit(I2C0); //清状态机
    rcu_periph_clock_enable(RCU_I2C0);//使能IIC0时钟
    i2c_stretch_scl_low_enable(I2C0);
    i2c_timing_config(I2C0, 0x00, SCL_D, 0);
    i2c_master_clock_config(I2C0,SCL_H, SCL_L);
    i2c_address_config(I2C0, Master_addr, I2C_ADDFORMAT_7BITS);
    /* I2C从站地址 */
    i2c_master_addressing(I2C0, address, I2C_ADDFORMAT_7BITS);   
    /* I2C 使能 */
    i2c_enable(I2C0);            
}

void pmic_init(void)
{
    mpq7920_i2c_config( );
    PMIC_PWRON_SET;
    delay_1ms(10);//这个怎么也影响开机啊？？？？？，PMIC上电1.5ms 
    stand_by.pmic=1;
}
void sync_sinal_output(void)
{
    if(sync_signal.flag_of_burn_start==1)
    {
        if(sync_signal.flag_of_burn_mode==0)//从模式
        {
            fync_and_delay();
        }   
//      if((sync_signal.flag_of_burn_mode==1)&&(sync_signal.delay_time!=0)&&(sync_signal.flag_out==1))//主模式
//      {
//          //i2c_write_reg(SPAD_I2C_ADDRESS,  0x3080, 0x00);
//          timer_disable(TIMER19); 
//          timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_LOW);
//          delay_01ms(sync_signal.delay_time);     // 设置帧同步延时

//          /* 用 Force-high 立即拉高 */
//          timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_HIGH);
//          __NOP(); __NOP();// 给 IO 一点翻转时间
//          /* ---- 恢复 PWM0 并启动 ---- */
//          timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_PWM0);           // 后面就是正常 PWM
//          timer_enable(TIMER19);
//          //i2c_write_reg(SPAD_I2C_ADDRESS,  0x3080, 0x01);
//          sync_signal.flag_out=0;
//      }
    }
}
void check_burn_mode(void)
{
    uint32_t flag = read_flash(0x080050b0);
    if(flag==BURN_MODE_START)
    {
        sync_signal.flag_of_burn_start=1;//测试用
        sync_signal.flag_of_burn_mode=1;
        timer_enable(TIMER19);
    }
}
void cob_fuction_verify(void)
{
    uint8_t spad_start=0;
    uint8_t spad_mipi=0;
    uint8_t spad_err_mask_h=0;
    uint8_t spad_err_mask_l=0;
    uint8_t ldd_standby=0;
    uint8_t ldd_start=0;
    uint8_t ldd_mask_h=0;
    uint8_t ldd_mask_l=0;
    if(cob.flag_of_read_spad_ldd==1)
    {
        cob.flag_of_read_spad_ldd=0;
    }
    
    pmic_err_detect();
    //uint8_t buffer[100]={0};
    cob.cob_result_buffer[0]=sync_signal.flag_of_burn_mode;
    cob.cob_result_buffer[1]=read_flash(0x08005010);//打光模式配置
    cob.cob_result_buffer[2]=SCL_H;
    cob.cob_result_buffer[3]=SCL_L;
    cob.cob_result_buffer[4]=SCL_D;
    cob.cob_result_buffer[5]=ADD_DELAY;
    cob.cob_result_buffer[6]=NTC_HIGH_ALARM_MINIMUM_DETECT_MINTIME>>8;
    cob.cob_result_buffer[7]=(uint8_t)NTC_HIGH_ALARM_MINIMUM_DETECT_MINTIME;
    cob.cob_result_buffer[8]=NTC_LOW_ALARM_MINIMUM_DETECT_MINTIME>>8;
    cob.cob_result_buffer[9]=(uint8_t)NTC_LOW_ALARM_MINIMUM_DETECT_MINTIME;
    cob.cob_result_buffer[10]=NTC_HIGH_ALARM;
    cob.cob_result_buffer[11]=NTC_LOW_ALARM+50;
    cob.cob_result_buffer[12]=0;//reserved
    cob.cob_result_buffer[13]=err_record.spad_err>>8;
    cob.cob_result_buffer[14]=err_record.spad_err;
    cob.cob_result_buffer[15]=err_record.ldd_err>>8;
    cob.cob_result_buffer[16]=err_record.ldd_err;
    cob.cob_result_buffer[17]=err_record.mcu_err>>8;
    cob.cob_result_buffer[18]=err_record.mcu_err;
    cob.cob_result_buffer[19]=10;//帧速率
    cob.cob_result_buffer[20]=VERSION;//废弃
    uint32_t start_address = read_flash(0x08005400);
    cob.cob_result_buffer[21]=start_address>>24;
    cob.cob_result_buffer[22]=start_address>>16;
    cob.cob_result_buffer[23]=start_address>>8;
    cob.cob_result_buffer[24]=start_address;
    
    //母板——SN
    uint32_t four_byte_to_catch=read_flash(0x0800508c);
    cob.cob_result_buffer[25] = four_byte_to_catch;
    cob.cob_result_buffer[26] = four_byte_to_catch>>8;
    cob.cob_result_buffer[27] = four_byte_to_catch>>16;
    cob.cob_result_buffer[28] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005090);
    cob.cob_result_buffer[29] = four_byte_to_catch;
    cob.cob_result_buffer[30] = four_byte_to_catch>>8;
    cob.cob_result_buffer[31] = four_byte_to_catch>>16;
    cob.cob_result_buffer[32] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005094);
    cob.cob_result_buffer[33] = four_byte_to_catch;
    cob.cob_result_buffer[34] = four_byte_to_catch>>8;
    cob.cob_result_buffer[35] = four_byte_to_catch>>16;
    cob.cob_result_buffer[36] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005098);
    cob.cob_result_buffer[37] = four_byte_to_catch;
    cob.cob_result_buffer[38] = four_byte_to_catch>>8;
    cob.cob_result_buffer[39] = four_byte_to_catch>>16;
    cob.cob_result_buffer[40] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x0800509C);
    cob.cob_result_buffer[41] = four_byte_to_catch;
    cob.cob_result_buffer[42] = four_byte_to_catch>>8;
    cob.cob_result_buffer[43] = four_byte_to_catch>>16;
    cob.cob_result_buffer[44] = four_byte_to_catch>>24;
    four_byte_to_catch=read_flash(0x080050a0);
    cob.cob_result_buffer[45] = four_byte_to_catch;
    cob.cob_result_buffer[46] = four_byte_to_catch>>8;
    cob.cob_result_buffer[47] = four_byte_to_catch>>16;
    cob.cob_result_buffer[48] = four_byte_to_catch>>24;
    
    //身份识别码
    uint32_t high_4_bytes=0;
    uint32_t low_4_bytes=0;
    high_4_bytes = read_flash(0x08005000);
    low_4_bytes = read_flash(0x08005004);
    cob.cob_result_buffer[49] = high_4_bytes>>24;   // '2'
    cob.cob_result_buffer[50] = high_4_bytes>>16;   // '5'
    cob.cob_result_buffer[51] = high_4_bytes>>8;   // '0'
    cob.cob_result_buffer[52] = high_4_bytes;   // '8'
    cob.cob_result_buffer[53] = low_4_bytes>>24;   // '2'
    cob.cob_result_buffer[54] = low_4_bytes>>16;   // '5'
    cob.cob_result_buffer[55] = low_4_bytes>>8;   // '0'
    cob.cob_result_buffer[56] = low_4_bytes;   // '8'

    //软件版本号
    cob.cob_result_buffer[57] =software_version[0]; 
    cob.cob_result_buffer[58] =software_version[1]; 
    cob.cob_result_buffer[59] =software_version[2]; 
    cob.cob_result_buffer[60] =software_version[3]; 
    cob.cob_result_buffer[61] =software_version[4]; 
    cob.cob_result_buffer[62] =software_version[5]; 
    cob.cob_result_buffer[63] =software_version[6]; 
    cob.cob_result_buffer[64] =software_version[7]; 
    
    //
    cob.cob_result_buffer[65] = Master_addr;//IIC 0 address
    cob.cob_result_buffer[66] = Slave_addr_IIC1_first;//IIC 1 address
    cob.cob_result_buffer[67] = 0;//自检周期
    
    cob.cob_result_buffer[68] = spad_start;//启流
    cob.cob_result_buffer[69] = spad_mipi;//spad mipi 读0xa47c是否为0x00
    //pmic
    cob.cob_result_buffer[70] = 0;   // ldo1
    pmic_read_a_byte(0x14,&cob.cob_result_buffer[71]); // ldo2
    pmic_read_a_byte(0x17,&cob.cob_result_buffer[72]);   // ldo3
    pmic_read_a_byte(0x1A,&cob.cob_result_buffer[73]);   // ldo4
    pmic_read_a_byte(0x1D,&cob.cob_result_buffer[74]);   // ldo5
    pmic_read_a_byte(0x03,&cob.cob_result_buffer[75]);   // buck1
    pmic_read_a_byte(0x07,&cob.cob_result_buffer[76]);       // buck2
    pmic_read_a_byte(0x0B,&cob.cob_result_buffer[77]);        // buck3
    pmic_read_a_byte(0x0F,&cob.cob_result_buffer[78]);       // buck4
    pmic_read_a_byte(0x13,&cob.cob_result_buffer[79]);    // rtc    
    pmic_read_a_byte(0x22,&cob.cob_result_buffer[80]);   // power_enable    
    cob.cob_result_buffer[81] = err_record.pmic_err>>8;
    cob.cob_result_buffer[82] = err_record.pmic_err;
    
    //boot stay time
    uint32_t stay_time_for_ota=0;
    stay_time_for_ota = read_flash(0x080050b4);
    cob.cob_result_buffer[83] = stay_time_for_ota>>24; 
    cob.cob_result_buffer[84] = stay_time_for_ota>>16; 
    cob.cob_result_buffer[85] = stay_time_for_ota>>8;  
    cob.cob_result_buffer[86] = stay_time_for_ota;   //
    
    cob.cob_result_buffer[87] = spad_err_mask_h;//SPAD 故障屏蔽高八位
    cob.cob_result_buffer[88] = spad_err_mask_l;//SPAD 故障屏蔽低八位
    cob.cob_result_buffer[89] = ldd_mask_h;//ldd 故障屏蔽高八位
    cob.cob_result_buffer[90] = ldd_mask_l;//ldd 故障屏蔽低八位
    cob.cob_result_buffer[91] = ldd_standby;//ldd 就绪
    //pcba_sn
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x0800506C);
    cob.cob_result_buffer[92] = four_byte_to_catch;
    cob.cob_result_buffer[93] = four_byte_to_catch>>8;
    cob.cob_result_buffer[94] = four_byte_to_catch>>16;
    cob.cob_result_buffer[95] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005070);
    cob.cob_result_buffer[96] = four_byte_to_catch;
    cob.cob_result_buffer[97] = four_byte_to_catch>>8;
    cob.cob_result_buffer[98] = four_byte_to_catch>>16;
    cob.cob_result_buffer[99] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005074);
    cob.cob_result_buffer[100] = four_byte_to_catch;
    cob.cob_result_buffer[101] = four_byte_to_catch>>8;
    cob.cob_result_buffer[102] = four_byte_to_catch>>16;
    cob.cob_result_buffer[103] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005078);
    cob.cob_result_buffer[104] = four_byte_to_catch;
    cob.cob_result_buffer[105] = four_byte_to_catch>>8;
    cob.cob_result_buffer[106] = four_byte_to_catch>>16;
    cob.cob_result_buffer[107] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x0800507c);
    cob.cob_result_buffer[108] = four_byte_to_catch;
    cob.cob_result_buffer[109] = four_byte_to_catch>>8;
    cob.cob_result_buffer[110] = four_byte_to_catch>>16;
    cob.cob_result_buffer[111] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005080);
    cob.cob_result_buffer[112] = four_byte_to_catch;
    cob.cob_result_buffer[113] = four_byte_to_catch>>8;
    cob.cob_result_buffer[114] = four_byte_to_catch>>16;
    cob.cob_result_buffer[115] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005084);
    cob.cob_result_buffer[116] = four_byte_to_catch;
    cob.cob_result_buffer[117] = four_byte_to_catch>>8;
    cob.cob_result_buffer[118] = four_byte_to_catch>>16;
    cob.cob_result_buffer[119] = four_byte_to_catch>>24;
    four_byte_to_catch=0;
    four_byte_to_catch=read_flash(0x08005088);
    cob.cob_result_buffer[120] = four_byte_to_catch;
    cob.cob_result_buffer[121] = four_byte_to_catch>>8;
    cob.cob_result_buffer[122] = four_byte_to_catch>>16;
    cob.cob_result_buffer[123] = four_byte_to_catch>>24;
    //adc采样
    cob.cob_result_buffer[124] = adc_sample.adc_value[0]>>8;
    cob.cob_result_buffer[125] = adc_sample.adc_value[0];
    cob.cob_result_buffer[126] = adc_sample.adc_value[1]>>8;
    cob.cob_result_buffer[127] = adc_sample.adc_value[1];
    cob.cob_result_buffer[128] = adc_sample.adc_value[2]>>8;
    cob.cob_result_buffer[129] = adc_sample.adc_value[2];
    cob.cob_result_buffer[130] = adc_sample.adc_value[3]>>8;
    cob.cob_result_buffer[131] = adc_sample.adc_value[3];
    cob.cob_result_buffer[132] = adc_sample.adc_value[4]>>8;
    cob.cob_result_buffer[133] = adc_sample.adc_value[4];
    cob.cob_result_buffer[134] = adc_sample.adc_value[5]>>8;
    cob.cob_result_buffer[135] = adc_sample.adc_value[5];
    cob.cob_result_buffer[136] = adc_sample.adc_value[6]>>8;
    cob.cob_result_buffer[137] = adc_sample.adc_value[6];
    cob.cob_result_buffer[138] = adc_sample.adc_value[7]>>8;
    cob.cob_result_buffer[139] = adc_sample.adc_value[7];
    cob.cob_result_buffer[140] = adc_sample.adc_value[8]>>8;
    cob.cob_result_buffer[141] = adc_sample.adc_value[8];
    cob.cob_result_buffer[142] = adc_sample.adc_value[9]>>8;
    cob.cob_result_buffer[143] = adc_sample.adc_value[9];
}
void flash_excute(void)
{
    if(flash_flag.flag_of_flash_erase==1)
    {
        flash_flag.flag_of_page_or_byte=pass_through.buffer[1];
        flash_flag.flag_of_success_of_erase=0;
        switch(flash_flag.flag_of_page_or_byte)
        {
            case 0x01:
                pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                    +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                if(flash_page_erase(pass_through.addr)==1)
                {
                    flash_flag.flag_of_success_of_erase=1;
                }
                else
                {
                    flash_flag.flag_of_success_of_erase=0;
                }
                
                
                flash_flag.flag_of_flash_erase=0;
                break;
            case 0x02:
                pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                    +(pass_through.buffer[4]<<8)+pass_through.buffer[5];    
                if(flash_write_a_byte(pass_through.addr,0xff)==1)
                {
                    flash_flag.flag_of_success_of_erase=1;
                }
                else
                {
                    flash_flag.flag_of_success_of_erase=0;
                }
                flash_flag.flag_of_flash_erase=0;
                break;
            case 0x03://写0
                pass_through.addr=(pass_through.buffer[2]<<24)+(pass_through.buffer[3]<<16)
                    +(pass_through.buffer[4]<<8)+pass_through.buffer[5];
                uint8_t read_buf[1024]={0};
                uint32_t exe_addr =flash_page_head(pass_through.addr);          
                if(program_flash_1k(exe_addr,read_buf)==FMC_READY)
                {
                    flash_flag.flag_of_success_of_erase=1;
                }
                else
                {
                    flash_flag.flag_of_success_of_erase=0;
                }
                
                flash_flag.flag_of_flash_erase=0;
                break;
                        default:
                break;  
        }
    }
}
void mcu_reset(void)
{
    if(state.mcu_reset==1)
    {
        NVIC_SystemReset(); 
    }
    state.mcu_reset=0;
}
void devive_ID_ver(void)
{
    uint32_t ideftification = read_flash(0x08005800);
    if(ideftification==TMXW)
    {
        
    }
}
void liadr_message_write(void)
{     
    if(state.flag_of_lidar_message_write==1)
    {
        uint8_t read_buf[1024]={0};
        uint32_t calc_page_start_head=flash_page_head(0x08005020);
        flash_read_1k_and_erase_uint8(0x08005020,read_buf);
        for(uint8_t i =0;i<64;i++)
        {
            read_buf[(0x08005020-calc_page_start_head)+i]=state.data_of_lidar[i+1];//值传递
        }
        if(program_flash_1k(calc_page_start_head,read_buf)==FMC_READY)
        {
            state.flag_of_lidar_message_write=2;
            return;
        }
        else
        {
            state.flag_of_lidar_message_write=0;
            return;
        }
    }
}
void i2c1_control_execute(void)
{
    if(execute_control.start_stop_flag==1)
    {
        uint8_t st = start_stop();
        /* BUSY：apply/dirty/升级占用，保留 flag 下圈再试；0x1000 保持 0x80 */
        if(st != (uint8_t)SG_ERR_BUSY) {
            write_op_log(0x0800, (uint32_t)iic1_register_map.control_register_map[0x00]);
            iic1_register_map.error_status_register_map.module_execute_status = st;
            execute_control.start_stop_flag=0;
        }
    }
    if(execute_control.fync_delay_set_flag==1)
    {
        //fync_delay_set();
        //模组停流操作已经在中断中执行，在这里不执行启流只执行记录
        write_op_log(0x0808, (uint32_t)sync_signal.delay_time);
        iic1_register_map.error_status_register_map.module_execute_status=0x00;
        execute_control.fync_delay_set_flag=0;
    }
    if(execute_control.fync_change_flag==1)
    {
        uint8_t st = fync_change();
        if(st != (uint8_t)SG_ERR_BUSY) {
            iic1_register_map.error_status_register_map.module_execute_status = st;
            execute_control.fync_change_flag=0;
        }
    }
    if(execute_control.set_ebd_flag==1)
    {
        set_ebd();
        iic1_register_map.error_status_register_map.module_execute_status=0x00;
        execute_control.set_ebd_flag=0;
    }
//  if(execute_control.bank_control_flag==1)
//              {
//  bank_control();
//  execute_control.bank_control_flag=0;
//              }

    if(execute_control.set_real_time_flag==1)
    {
        set_real_time();
        iic1_register_map.error_status_register_map.module_execute_status=0x00;
        execute_control.set_real_time_flag=0;
    }
    if(execute_control.set_spad_ne_high_voltage_flag==1)
    {
        set_spad_ne_high_voltage();
        iic1_register_map.error_status_register_map.module_execute_status=0x00;
        execute_control.set_spad_ne_high_voltage_flag=0;
    }
    if((execute_control.set_the_number_of_official_lighting_passes_flag==1) ||
       (execute_control.set_the_number_of_pre_lighting_passes_flag==1))
    {
        uint8_t st = Set_the_number_of_lighting_passes();
        /* BUSY：LADA 被占用，保留 flag 下圈重试 */
        if(st != (uint8_t)SG_ERR_BUSY) {
            write_op_log(0x0824, (uint32_t)(
                ((uint16_t)iic1_register_map.control_register_map[0x24] << 8) |
                iic1_register_map.control_register_map[0x25]));
            write_op_log(0x0827, (uint32_t)(
                ((uint16_t)iic1_register_map.control_register_map[0x27] << 8) |
                iic1_register_map.control_register_map[0x28]));
            iic1_register_map.error_status_register_map.module_execute_status = st;
            execute_control.set_the_number_of_official_lighting_passes_flag=0;
            execute_control.set_the_number_of_pre_lighting_passes_flag=0;
        }
    }
    if(execute_control.set_the_shield_of_sleep == 1)
    {
        write_op_log(0x2012, (cdb_control.cdb_sleep_mask_timer | ((uint32_t)cdb_control.cdb_sleep_mask) << 31));
        execute_control.set_the_shield_of_sleep = 0;
    }
    if(execute_control.laser_light_on_off_flag == 1)
    {
        laser_light_on_off();
        /* BUSY：LADA 被占用，保留 flag 下圈重试；其它结果清 flag 并回写执行状态 */
        if(g_laser_light_api_st != (uint8_t)SG_ERR_BUSY) {
            write_op_log(0x0815, (uint32_t)iic1_register_map.control_register_map[0x15]);
            /* 0=成功；BUSY 已在上面留下重试。失败：低4位 sg_status，高4位关光失败步 */
            iic1_register_map.error_status_register_map.module_execute_status =
                g_laser_light_api_st;
            execute_control.laser_light_on_off_flag = 0;
        }
    }
}
uint8_t start_stop(void)
{
    sg_status_t st;
    uint8_t want = iic1_register_map.control_register_map[0x00];

    if(want == 0U)
    {
        /* 停流：等对端 0x0934；失败不改本地出流状态 */
        st = sg_api_set_internal_trig(0U);
        if(st != SG_OK) {
            return (uint8_t)st;
        }
        /*
         * 从模式靠 TIMER19→PC15 外触发打火。主模式虽不用脚，停流时一并强制拉低，
         * 避免切主从后脚残留高电平导致「0x0134 已确认但电流不掉」。
         */
        ext_trig_pwm_stop();
        iic1_register_map.error_status_register_map.module_actual_flashing_status=MODULE_STATE_READY;
        sync_signal.flag_of_burn_start=0;
        sync_signal.fsync_div_cnt=0;
        return (uint8_t)SG_OK;
    }
    if(want == 1U)
    {
        /* 启流：等对端 0x0934；失败不改本地出流状态 */
        st = sg_api_set_internal_trig(1U);
        if(st != SG_OK) {
            return (uint8_t)st;
        }
        iic1_register_map.error_status_register_map.module_actual_flashing_status=MODULE_STATE_STREAM_ON;
        sync_signal.flag_of_burn_start=1;
        sync_signal.fsync_div_cnt=0;
        /* 外触发才开 PC15；内触发不依赖 TIMER19 */
        if(sync_signal.flag_of_burn_mode == 0) {
            ext_trig_pwm_start();
        }
        return (uint8_t)SG_OK;
    }
    return (uint8_t)SG_ERR_PARAM;
}

uint8_t ota_pre_stop_stream(void)
{
    sg_status_t st = SG_ERR_PEER_ABSENT;

    /* 对端能收 LADA 时再发 0x0134=0；失败不挡后续跳转/UART 升级 */
    if(sg_api_is_link_ready()) {
        st = sg_api_set_internal_trig(0U);
    }

    /* 本地一律收流镜像，避免跳 Boot / 升 SPAD 时仍外触发 */
    ext_trig_pwm_stop();
    iic1_register_map.control_register_map[0x00] = 0U;
    iic1_register_map.error_status_register_map.module_actual_flashing_status =
        MODULE_STATE_READY;
    sync_signal.flag_of_burn_start = 0;
    sync_signal.fsync_div_cnt = 0;
    return (uint8_t)st;
}
uint8_t fync_change(void)
{
    uint8_t mode_reg = iic1_register_map.control_register_map[0x0a];
    uint8_t want_external;   /* 1=从模式外触发，0=主模式内触发 */
    uint8_t cur_external;
    uint8_t was_streaming;
    uint8_t source_changed;
    sg_fire_mode_t fire_mode;
    sg_status_t st;

    /* 0x00 从5Hz / 0x01 从10Hz / 0x10 主10Hz；TODO(fire_rate_verify): 0x02=1Hz 0x03=关fire */
    if(mode_reg == 0U) {
        want_external = 1U;
        fire_mode = SG_FIRE_MODE_EXTERNAL;
    } else if(mode_reg == 1U) {
        want_external = 1U;
        fire_mode = SG_FIRE_MODE_EXTERNAL;
    } else if(mode_reg == 0x02U) { /* TODO(fire_rate_verify) */
        want_external = 1U;
        fire_mode = SG_FIRE_MODE_EXTERNAL;
    } else if(mode_reg == 0x03U) { /* TODO(fire_rate_verify) */
        want_external = 1U;
        fire_mode = SG_FIRE_MODE_EXTERNAL;
    } else if(mode_reg == 0x10U) {
        want_external = 0U;
        fire_mode = SG_FIRE_MODE_INTERNAL;
    } else {
        return (uint8_t)SG_ERR_PARAM;
    }

    /* flag_of_burn_mode: 0=从/外，1=主/内（与 want_external 相反） */
    cur_external = (sync_signal.flag_of_burn_mode == 0U) ? 1U : 0U;
    was_streaming = (sync_signal.flag_of_burn_start != 0U) ? 1U : 0U;
    source_changed = (want_external != cur_external) ? 1U : 0U;

    /*
     * 触发来源要变：先停流(0x0134=0)+关 PC15，再改 0x0135，再按原启流状态恢复。
     * 同为外触发仅改 5/10Hz：不停流，只重配 TIMER19。
     */
    if((source_changed != 0U) && (was_streaming != 0U)) {
        st = sg_api_set_internal_trig(0U);
        if(st != SG_OK) {
            return (uint8_t)st;
        }
        ext_trig_pwm_stop();
        sync_signal.flag_of_burn_start = 0U;
        iic1_register_map.error_status_register_map.module_actual_flashing_status =
            MODULE_STATE_READY;
    }

    st = sg_api_set_fire_mode(fire_mode);
    if(st != SG_OK) {
        return (uint8_t)st;
    }

    if(mode_reg == 0U) {
        sync_signal.flag_of_burn_mode = 0U;
        sync_signal.mode = 5U;
        sync_signal.fsync_div_cnt = 0U;
        state.fyc_5_or_10 = 150;
        pwm_out_5hz();
        write_op_log(0x080a, (uint32_t)0);
    } else if(mode_reg == 1U) {
        sync_signal.flag_of_burn_mode = 0U;
        sync_signal.mode = 10U;
        sync_signal.fsync_div_cnt = 0U;
        state.fyc_5_or_10 = 150;
        pwm_out_10hz();
        write_op_log(0x080a, (uint32_t)1);
    } else if(mode_reg == 0x02U) { /* TODO(fire_rate_verify): 1Hz */
        sync_signal.flag_of_burn_mode = 0U;
        sync_signal.mode = 1U;
        sync_signal.fsync_div_cnt = 0U;
        state.fyc_5_or_10 = 150;
        pwm_out_1hz();
        write_op_log(0x080a, (uint32_t)0x02);
    } else if(mode_reg == 0x03U) { /* TODO(fire_rate_verify): 关 TIMER19，mode=0 防 FSYNC 拉齐再开 */
        sync_signal.flag_of_burn_mode = 0U;
        sync_signal.mode = 0U;
        sync_signal.fsync_div_cnt = 0U;
        state.fyc_5_or_10 = 150;
        ext_trig_pwm_stop();
        write_op_log(0x080a, (uint32_t)0x03);
    } else {
        sync_signal.flag_of_burn_mode = 1U;
        sync_signal.mode = 10U;
        sync_signal.fsync_div_cnt = 0U;
        state.fyc_5_or_10 = 150;
        /* 主模式不用 PC15，切过来必须把外触发脚拉死 */
        ext_trig_pwm_stop();
        write_op_log(0x080a, (uint32_t)0x10);
    }

    /* TODO(fire_rate_verify): 0x03 关 fire 后直接返回，勿再 timer_enable */
    if(mode_reg == 0x03U) {
        return (uint8_t)SG_OK;
    }

    if(source_changed != 0U) {
        if(was_streaming != 0U) {
            st = sg_api_set_internal_trig(1U);
            if(st != SG_OK) {
                return (uint8_t)st;
            }
            sync_signal.flag_of_burn_start = 1U;
            iic1_register_map.error_status_register_map.module_actual_flashing_status =
                MODULE_STATE_STREAM_ON;
            iic1_register_map.control_register_map[0x00] = 1U;
            if(want_external != 0U) {
                /* pwm_out_* 已配好 AF，这里启动即可 */
                timer_enable(TIMER19);
            }
        } else if(want_external != 0U) {
            /* 切到从模式且当前未启流：配完 5/10Hz 后脚必须拉低，勿留 AF 高/悬空 */
            ext_trig_pwm_stop();
        }
    } else if((want_external != 0U) && (was_streaming != 0U)) {
        /* 外触发内部切 5↔10↔1Hz：PWM 已重配，保持输出 */
        timer_enable(TIMER19);
    } else if((want_external != 0U) && (was_streaming == 0U)) {
        ext_trig_pwm_stop();
    }
    return (uint8_t)SG_OK;
}
void fync_and_delay(void)//执行跟随，附加延时
{
    if(sync_signal.flag_of_start==1)
    {
        timer_disable(TIMER19); 
    
        timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_LOW);
        timer_counter_value_config(TIMER19,0);
        delay_01ms(sync_signal.delay_time);     // 设置帧同步延时

        /* 用 Force-high 立即拉高 */
        timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_HIGH);
        __NOP(); __NOP();// 给 IO 一点翻转时间
        /* ---- 恢复 PWM0 并启动 ---- */
        timer_channel_output_mode_config(TIMER19, TIMER_CH_1, TIMER_OC_MODE_PWM0);           // 后面就是正常 PWM
        timer_enable(TIMER19);
//      i2c_write_reg(SPAD_I2C_ADDRESS,  0x3080, 0x01);               
        sync_signal.flag_of_start=0;
    }
}
void fync_delay_set(void)//设置跟随延时
{
    sync_signal.delay_time=((iic1_register_map.control_register_map[0x08]<<8) +
    (iic1_register_map.control_register_map[0x09]));
}
void set_ebd(void)//设置EBD
{
    write_op_log(0x080B, (uint32_t)iic1_register_map.control_register_map[0x0B]);
}
void set_real_time(void)//设置实时时间
{
    run_time.real_time=(iic1_register_map.control_register_map[0x10]<<24) +
        (iic1_register_map.control_register_map[0x11]<<16)+
        (iic1_register_map.control_register_map[0x12]<<8) +
        (iic1_register_map.control_register_map[0x13]<<0);
    write_op_log(0x0813, run_time.real_time);
}
void set_spad_ne_high_voltage(void)//模组sensor负高压上下电控制寄存器
{
    if(iic1_register_map.control_register_map[0x14]==0)
    {
        iic1_register_map.error_status_register_map.SAPD_negative_voltage_status=0xc0;
    }
    if(iic1_register_map.control_register_map[0x14]==1)
    {
        iic1_register_map.error_status_register_map.SAPD_negative_voltage_status=0x80;
    }
    write_op_log(0x0814, iic1_register_map.control_register_map[0x14]);
}
void laser_light_on_off(void)//关：0x0144/0x0146=0；开：长PCH=200、短PCH=100
{
    uint8_t on = iic1_register_map.control_register_map[0x15];
    sg_status_t st;
    uint8_t step = 0U;
    uint16_t pch_long;
    uint16_t pch_short;

    if(on > 1U) {
        on = 1U;
    }
    /* TODO(cleanup): Watch 联调赋值，随 g_laser_light_* 一起删 */
    g_laser_light_last_on = on;
    g_laser_light_call_cnt++;
    g_laser_light_fail_step = 0U;

    if(on == 0U) {
        pch_long = 0U;
        pch_short = 0U;
    } else {
        pch_long = 200U;
        pch_short = 100U;
    }

    /* 长/短距 PCH 控光，不再发 0x010B / 0x0118 */
    step = 1U;
    st = sg_api_set_laser_pch_period_long(pch_long, NULL);
    if(st == SG_OK) {
        delay_1ms(20);
        step = 2U;
        st = sg_api_set_laser_pch_period_short(pch_short, NULL);
    }
    if(st == SG_OK) {
        g_laser_light_fail_step = 0U;
        g_laser_light_api_st = 0U;
    } else if(st == SG_ERR_BUSY) {
        /* 留给下圈重试；0x1000 保持 0x80 */
        g_laser_light_fail_step = step;
        g_laser_light_api_st = (uint8_t)SG_ERR_BUSY;
    } else {
        g_laser_light_fail_step = step;
        g_laser_light_api_st = (uint8_t)(((step & 0x0FU) << 4) | ((uint8_t)st & 0x0FU));
    }
}
void set_mode(void)//模组帧率设置 
{
    sync_signal.mode=iic1_register_map.control_register_map[0x20];
    write_op_log(0x0820, iic1_register_map.control_register_map[0x20]);
    if(sync_signal.mode==20)
    {

    }
}
void state_queiry(void)
{
    if(state.state_queiry_flag==1)
    {
        state.mcu_temp=(int16_t)mcu_temp();
        iic1_register_map.performance_register_map.mcu_junction_temperature = state.mcu_temp;
        delay_1ms(1);
        state.state_queiry_flag=0;
    }
}
void iic1_shot_regs_mirror(uint16_t total_long, uint16_t total_short)
{
    /* 0x0824 预/短距；0x0827 正式/长距；大端 */
    iic1_register_map.control_register_map[0x24] = (uint8_t)((total_short >> 8) & 0xFFU);
    iic1_register_map.control_register_map[0x25] = (uint8_t)(total_short & 0xFFU);
    iic1_register_map.control_register_map[0x27] = (uint8_t)((total_long >> 8) & 0xFFU);
    iic1_register_map.control_register_map[0x28] = (uint8_t)(total_long & 0xFFU);
}

uint8_t Set_the_number_of_lighting_passes(void)
{
    uint16_t total_short;
    uint16_t total_long;
    sg_status_t st;

    total_short = (uint16_t)(((uint16_t)iic1_register_map.control_register_map[0x24] << 8) |
                             iic1_register_map.control_register_map[0x25]);
    total_long  = (uint16_t)(((uint16_t)iic1_register_map.control_register_map[0x27] << 8) |
                             iic1_register_map.control_register_map[0x28]);
    if((total_long > 8191U) || (total_short > 8191U)) {
        return (uint8_t)SG_ERR_PARAM;
    }

    st = sg_api_set_total_num_shot(g_spad_cfg.channel, total_long, total_short);
    if(st == SG_OK) {
        g_spad_cfg.total_long_shot = total_long;
        g_spad_cfg.total_short_shot = total_short;
        iic1_shot_regs_mirror(total_long, total_short);
    }
    return (uint8_t)st;
}

void Set_the_number_of_official_lighting_passes(void )
{
    (void)Set_the_number_of_lighting_passes();
}

void Set_the_number_of_pre_lighting_passes(void )
{
    (void)Set_the_number_of_lighting_passes();
}

uint32_t  MPD_read(void)
{
    return state.mpd;
}

void power_off_in_hibernate(void)
{
    fct_err_record.err_buff[0x34]=run_time.time_ms_count>>24;
    fct_err_record.err_buff[0x35]=run_time.time_ms_count>>16;
    fct_err_record.err_buff[0x36]=run_time.time_ms_count>>8;
    fct_err_record.err_buff[0x37]=run_time.time_ms_count>>0;

    delay_01ms(10);

    if(gpio_input_bit_get(GPIOA,GPIO_PIN_0)==RESET)
    {
        state.sleep_execute_flag=0;
        return;
    }
    PWDNB_SER_RESET;
    if(gpio_input_bit_get(GPIOA,GPIO_PIN_0)==RESET)
    {
        nvic_system_reset();
    }
    perf_log_save_write_pointer();
    MCU_WAKE_RESET;
    state.sleep_execute_flag=0;
}
void close_bank(void)
{
}

void open_bank(void)
{
}

void bank_control(void)
{
}

void otp_head_init(void)
{
    uint8_t otp_head[24]=
    {
        0x00,0x18,
        0x00,0x01,
        0x00,0x01,
        SIZE_OF_OTP>>24,SIZE_OF_OTP>>16,SIZE_OF_OTP>>8,SIZE_OF_OTP,
        CRC_OF_OTP>>24,CRC_OF_OTP>>16,CRC_OF_OTP>>8,CRC_OF_OTP,
        0x00,0x00,0x00,0x00,0x00,0x00,
    };
    uint32_t crc_otp_head=0;
    dtof_cal_crc32(otp_head,20,&crc_otp_head);
    otp_head[20]=crc_otp_head>>24;
    otp_head[21]=crc_otp_head>>16;  
    otp_head[22]=crc_otp_head>>8;
    otp_head[23]=crc_otp_head;
}
int key_cmp_prefix(const uint8_t *souce_key, const uint8_t *input_key, uint8_t k)
{

    for (uint8_t i = 0; i < k; ++i) 
    {
        if (souce_key[i] != input_key[i])
            return 0;
    }
    return 1;
}
void open_or_shut_repair_fuction(void)
{
    if(product.repair_flag==1)
    {
        if(key_cmp_prefix(open_for_repair_key,product.repair_key_buffer,62)==1)
        {
            if(flash_write_4_byte(0x0800500c,0xff01ff30))
            {
                product.repair_key_verify_result=1;
            }
        }
        if(key_cmp_prefix(shut_for_repair_key,product.repair_key_buffer,62)==1)
        {
            if((flash_write_4_byte(0x0800500c,0xffffffff))&&(flash_write_4_byte(0x080050b8,0xffffffff)))
            {
                product.repair_key_verify_result=1;
            }
        }
        memset(&product.repair_key_buffer,0x00, 64);//前64个置0
        product.repair_flag=0;
    }
}
void N20_control_of_open_loop(void)
{
}

void open_switch_close_control_of_N20(uint16_t code)//开切闭
{
    (void)code;
}

void close_switch_open_control_of_N20(void)//闭切开
{
}

void spad_n20v_k_calc(void)
{
    n20_voltage.n40_voltage = 21.9f;
    n20_voltage.p60_voltage = 24.4f;
    n20_voltage.p125_voltage = 26.1f;
    n20_voltage.n40_p60_k = (n20_voltage.p60_voltage - n20_voltage.n40_voltage) / (60 + 40);
    n20_voltage.p60_p125_k = (n20_voltage.p125_voltage - n20_voltage.p60_voltage) / (125 - 60);
}

void change_config(void)
{
    /* 产线页 0xAB0B 读触发：旧上位机 setNoLightModeInternal 走备用地址 0x30。
     * 供应商确认停流即可收背景光，这里直接复用 start_stop，不再换配置表。 */
    if(trigger.change_config_flag == 2U)
    {
        iic1_register_map.control_register_map[0x00] = 0U;
        (void)start_stop();
        write_op_log(0x0800, 0U);
    }
    trigger.change_config_flag = 0;
}

float spad_n20v_voltage_calc(float temperature)
{
    float volt = 0;
    if(temperature <= 60.0)
    {
        volt = n20_voltage.n40_voltage + n20_voltage.n40_p60_k * (temperature + 40);
    }
    else
    {
        volt = n20_voltage.p60_voltage + n20_voltage.p60_p125_k * (temperature - 60);
    }
    return volt;
}

#if ENABLE_FAULT_INJECTION_TEST  //根据开关自动决定是否编译函数
void fault_injection_test(void)
{
    if(fault_injection.execute_flag==1)
    {
        switch(fault_injection.id)
        {
            //每个case下根据fault_injection.level 做处理
            case SPAD_EXTER_PIN_ERR:      // 0x00
                break;
            case SPAD_HIGH_TEMP:          // 0x01
                break;
            case SPAD_LOW_TEMP:           // 0x02
                break;
            case SPAD_FSYNC_ERR:          // 0x03
                break;
            case SPAD_FRAME_RATE_ERR:     // 0x04
                break;
            case SPAD_BANK_INTERVAL_ERR:  // 0x05
                break;
            case SPAD_LDD_CTRL_ERR:       // 0x06
                break;
            case SPAD_HIST_PROC_ERR:      // 0x07
                break;
            case SPAD_CSI_TX_ERR:         // 0x08
                break;
            case SPAD_SPI_INTERRUPT:      // 0x09
                break;
            case LDD_LENS_DETACH_ERR:     // 0x0A
                break;
            case LDD_LIGHTING_ERR:        // 0x0B
                break;
            case LDD_SEVERE_HIGH_TEMP:    // 0x0C
                break;
            case LDD_HIGH_TEMP:           // 0x0D
                break;
            case LDD_LOW_TEMP:            // 0x0E
                break;
            case LDD_HIGH_IMPEDANCE:      // 0x0F
                break;
            case LDD_VCSEL_ERR:           // 0x10
                break;
            case LDD_1V8_POWER_ERR:       // 0x11
                break;
            case LDD_3V3_POWER_ERR:       // 0x12
                break;
            case LDD_5V_POWER_ERR:        // 0x13
                break;
            case LDD_ITO_POWER_ERR:       // 0x14
                break;
            case LDD_LDVDD_HIGH_VOLTAGE:  // 0x15
                break;
            case LDD_LDVDD_LOW_VOLTAGE:   // 0x16
                break;
            case LDD_MPD_ERR:             // 0x17
                break;
            case MCU_HIGH_TEMP:           // 0x18
            {
                mcu_board_high_temp_alarm_injection();
            }
                break;
            case MCU_LOW_TEMP:            // 0x19
            {
                mcu_board_low_temp_alarm_injection();
            }
                break;
            case MCU_STRONG_LIGHT:        // 0x1A
                break;
            case MCU_FLASH_ERASE_ERR:     // 0x1B
            {
                mcu_flash_erase_alarm_injection();
            }
                break;
            case MCU_FLASH_WRITE_ERR:     // 0x1C
            {
                mcu_flash_write_alarm_injection();
            }
                break;
            case MCU_SPAD_READ_ERR:       // 0x1D
            {
                mcu_spad_read_alarm_injection();
            }
                break;
            case MCU_SPAD_WRITE_ERR:      // 0x1E
            {
                mcu_spad_write_alarm_injection();
            }
                break;
            case MCU_LDD_READ_ERR:        // 0x1F
            {
                mcu_ldd_read_alarm_injection();
            }
                break;
            case MCU_LDD_WRITE_ERR:       // 0x20
            {
                mcu_ldd_write_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_5V5:         // 0x21
            {
                mcu_voltage_5v5_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_LDD_5V_1:    // 0x22
            {
                mcu_voltage_ldd_5v_1_alarm_injection();
            }
                break;
            case MCU_VOLTAGESEN_N20V_1:   // 0x23
            {
                mcu_voltage_sen_n20v_1_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_SEN_1V8_1:   // 0x24
            {
                mcu_voltage_sen_1v8_1_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_SEN_3V3_1:   // 0x25
            {
                mcu_voltage_sen_3v3_1_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_VCC_LD:     // 0x26
            {
                mcu_voltage_vcc_ld_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_AVDD11_PLL:  // 0x27
            {
                mcu_voltage_avdd11_pll_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_12V:         // 0x28
            {
                mcu_voltage_12v_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_AVDD11_1:    // 0x29
            {
                mcu_voltage_avdd11_1_alarm_injection();
            }
                break;
            case MCU_VOLTAGE_DVDD11_1:    // 0x2A
            {
                mcu_voltage_dvdd11_1_alarm_injection();
            }
                break;
            case MCU_PMIC_READ_ERR:         // 0x2B
            {
                mcu_pmic_read_alarm_injection();
            }
                break;
            case MCU_FSYNC_ERR:             // 0x2C
                break;
            case MCU_I2C_ERR:               // 0x2D
            {
                mcu_iic_ctrl_alarm_injection();
            }
                break;
            case MCU_NMI_ERR:               // 0x2E
            {
                mcu_nmi_alarm_injection();
            }
                break;
            case MCU_FILE_CHECK_ERR:        // 0x2F
                break;
            case MCU_MODULE_DATA_CHECK_ERR: // 0x30
                break;
            case MCU_MODULE_RUN_ERR:        // 0x31
                break;
            case MCU_MODULE_INIT_ERR:       // 0x32
                break;
            case MCU_CHIP_HIGH_TEMP:        //0x33
            {
                mcu_chip_severe_high_temp_injection();
            }
                break;
            case MCU_CHIP_LOW_TEMP:         //0x34
            {
                mcu_chip_low_temp_injection();
            }
                break;
            case PMIC_BUCK1:                // 0x35
                break;
            case PMIC_BUCK2:                // 0x36
                break;
            case PMIC_BUCK3:                // 0x37
                break;
            case PMIC_BUCK4:                // 0x38
                break;
            case PMIC_RTC:                  // 0x39
                break;
            case PMIC_LDO2:                 // 0x3A
                break;
            case PMIC_LDO3:                 // 0x3B
                break;
            case PMIC_LDO4:                 // 0x3C
                break;
            case PMIC_LDO5:                 // 0x3D
                break;
            case PMIC_OVER_TEMP:            // 0x3E
                break;
            case PMIC_CHIP_TEMP:            // 0x3F
                break;
            default:
                break;
        }
        fault_injection.execute_flag=0;
    }
}
#endif