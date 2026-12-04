#include "cdb.h"
#include "bootloader.h"
#include <string.h>
#include "control.h"
#include "bootloader.h"
#include "bl24c256.h"
#include "log.h"
#include "alarm_handle_defs.h"
#include "sg_config.h"
#include "sg_fw_upgrade.h"
#include "sg_api.h"
#include "sg_api_sync.h"
#define DATAFLASH_ENABLE_FLAG_ADDR      (*(volatile uint32_t *)0x40022068)//选项字节1的基地址，用于判断dataflash是否使能
#define BOOT_JUMP_ADDR                  (*(volatile uint32_t *)0x08005860)//决定跳转指令往哪边跳
/* 历史名 OTP：现与 SG_FW_FLASH_BASE 同为 0x08028000，作 SPAD 固件缓存 */
#define OTP_BASE_ADDR_IN_FLASH   SG_FW_FLASH_BASE_ADDR
#define OTP_BASE_ADDR_IN_DATAFLASH   0x08800000U
#define OTP_MAX_BYTES   0x25EC4U//约定数据大小155332字节，实际有效数据为60181字节

#define ALARMS_LOG_START_ADDR 0x2000U //告警日志在E2P中起始地址为 0x2000
//#define PERFORMANCE_LOG_START_ADDR 0x9000U //性能日志在E2P中起始地址为 0x9000
//#define OPERATION_LOG_START_ADDR 0xC000U //操作日志在E2P中起始地址为 0xC000
//#define CRASH_LOG_START_ADDR 0xF000U //死机日志在E2P中起始地址为 0xF000

#define ALARMS_LOG_PER_LENGTH  0x20 //单条告警日志槽 32 字节
#define ALARMS_LOG_TOTAL_LENGTH  ALARM_LOG_LENGTH /* CDB 0x21：12×32B=384 */
#define CRASH_LOG_LENGTH  0x1000U //死机日志总长度 4K

#define OTP_REAMIN_MININESIZE  8*1024//每次读8K，后续不足8K塞假值
#define OTA_TARGET  (*(uint32_t*)0x08005068)//升级目标
#define FROM_FLASH 0x01 //从flash 获取
//#define FROM_E2P_ALARMS 0x21 //从e2p 告警中获取
#define FROM_E2P_ALARMS_NEW 0x21 //从e2p 告警快照中获取
#define FROM_E2P_PERFORMANCE 0x22 //从e2p 性能中获取
#define FROM_E2P_CRASH 0x11 //从e2p 死机中获取
#define FROM_E2P_OPERATION 0x80 //从e2p 操作中获取
/* 应答缓冲 500B：状态4 + 长度2 + 逻辑地址4 + 数据 + counter2 + CRC4 */
#define CDB_UPLOAD_MAX_PAYLOAD  (500U - 16U)

struct _CDB_CONTROL cdb_control={0}; 

typedef enum {
    ST_CRC_VERIFY = 0,
    ST_CMD_ANALYSIS,
    ST_CMD_EXECUTE,
    ST_ABNORMAL,
    ST_EXIT,
} STATE_CDB;
uint32_t log_at_cdb=0;
void cdb_excute(void)
{
    cdb_control.cdb_data_handle_state_machine=ST_CRC_VERIFY;
    cdb_control.cdb_answer_execute_status=0xC0;//执行忙
    cdb_control.cdb_answer_execute_result=0x78;//执行中
    while(cdb_control.cdb_excute_flag==1)
    {
        switch(cdb_control.cdb_data_handle_state_machine)
        {
						case ST_CRC_VERIFY : 							
												 crc_verify_in_cdb_machine();
                         break;
            case ST_CMD_ANALYSIS : 
                cdb_control.cdb_cmd_length=(cdb_control.cdb_receive_buffer[2]<<8)+cdb_control.cdb_receive_buffer[3];//先解析长度
                if(cdb_control.cdb_cmd_length!=(cdb_control.cdb_cmd_chk_length-10))//协议内部长度校验，防止上面长度写错,载荷长度与全长差了10（8+2）
                {
                    cdb_control.cdb_answer_execute_result=0x13;//长度错误
                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;//协议包有长度、内容有问题
                    break;
                }
                cdb_control.cdb_cmd_id=(cdb_control.cdb_receive_buffer[0]<<8)+cdb_control.cdb_receive_buffer[1];
                for(int i =0;i<cdb_control.cdb_cmd_length;i++)//提取消息载荷
                {
                    cdb_control.cdb_payload[i]=cdb_control.cdb_receive_buffer[4+i];
                }
                cdb_control.counter=(cdb_control.cdb_receive_buffer[4+cdb_control.cdb_cmd_length]<<8)+cdb_control.cdb_receive_buffer[5+cdb_control.cdb_cmd_length];
                
								
								cdb_control.cdb_data_handle_state_machine=ST_CMD_EXECUTE;
                break;
            case ST_CMD_EXECUTE : 
                switch(cdb_control.cdb_cmd_id)
                {
                    case 0x0010://软件跳转
                    //app内实现
                        cdb_control.cdb_ota_trace |= 0x80; //添加跳转失败痕迹
                        /* APP/Boot-ex OTA 前先停对端流，避免跳转后 SPAD 仍在测 */
                        (void)ota_pre_stop_stream();
                        if((BOOT_JUMP_ADDR!=0x08000000)&&(BOOT_JUMP_ADDR!=0x08006000)&&(BOOT_JUMP_ADDR!=0x08023000)&&(BOOT_JUMP_ADDR!=0x08028000))//为了后续兼容boot+app+boot_ex的升级
                        {
                            flash_write_4_byte(0x08005400,0x08023000);
                            flash_write_4_byte(0x080050bC,cdb_control.cdb_sleep_mask_timer);    //传递休眠时间，后面用e2p                                     
                            if(read_flash(0x08005400)==0x08023000)
                            {
                                write_cdb_log(0x2000, (uint32_t)cdb_control.cdb_cmd_id,APPLICATIONADDRESS2, OTA_OP_CODE,  0);
                                nvic_system_reset();
                                break;
                                //I2C_BOOT_JumpToApplication(0x08023000);
                            }
                            cdb_control.cdb_answer_execute_result=0x81;//跳转失败
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cdb_control.cdb_cmd_id,APPLICATIONADDRESS2, OTA_OP_CODE,  0x81);
                            //I2C_BOOT_JumpToApplication(0x08023000);
                            break;
                        }
                        else
                        {
                            if(DATAFLASH_ENABLE_FLAG_ADDR==0xffff8f00)//兼容老模组，若是老固件只往0x08023000跳
                            {
                                flash_write_4_byte(0x08005400,BOOT_JUMP_ADDR);
                            }
                            else
                            {
                                flash_write_4_byte(0x08005400,0x08023000);
                            }
                            flash_write_4_byte(0x080050bC,cdb_control.cdb_sleep_mask_timer);    //传递休眠时间，后面用e2p                                     
                            if(read_flash(0x08005400)==0x08028000)//如果跳转到备份里去升级下次上电取消备份里的SPAD和LDD的初始化动作，缩短跳转时间
                            {
                                flash_write_4_byte(0x08005420,0x0f0f0f0f);//下次跳转到备份时不进行ldd/spad的初始化动作
                            }
                            if(read_flash(0x08005400)==BOOT_JUMP_ADDR)
                            {
                                write_cdb_log(0x2000, (uint32_t)cdb_control.cdb_cmd_id,APPLICATIONADDRESS2, OTA_OP_CODE,  0);
                                nvic_system_reset();
                                break;
                                //I2C_BOOT_JumpToApplication(0x08023000);
                            }
                            cdb_control.cdb_answer_execute_result=0x81;//跳转失败
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cdb_control.cdb_cmd_id,APPLICATIONADDRESS2, OTA_OP_CODE,  0x81);
                            //I2C_BOOT_JumpToApplication(0x08023000);
                            break;
                        }
                    case 0x0012://休眠屏蔽
                        if(cdb_control.cdb_payload[0]==0x01)//启用休眠屏蔽
                        {
                            cdb_control.cdb_sleep_mask=1;
                        }
                        if(cdb_control.cdb_payload[0]==0x00)//禁止休眠屏蔽
                        {
                            cdb_control.cdb_sleep_mask=0;
                        }
                        cdb_control.cdb_sleep_mask_timer=((cdb_control.cdb_payload[1]<<8)+cdb_control.cdb_payload[2])*60000;//按分钟来的，系统毫秒定时
                        execute_control.set_the_shield_of_sleep = 1;
                        if(cdb_control.cdb_sleep_mask_timer<0)
                        {
                            cdb_control.cdb_answer_execute_result=0x82;//休眠屏蔽失败
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            cdb_control.cdb_sleep_mask_timer=0;
                            write_cdb_log(0x2000, (uint32_t)(0x0012), (uint32_t)cdb_control.cdb_payload[0], OTA_OP_CODE,  0x82);
                        }
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0013://休眠屏蔽状态查询
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case CDB_CMD_SET_SINGLE_ZONE: /* 分区点亮 → SA100 0x013C */
                    {
                        uint8_t zone;
                        uint8_t col = 0U;
                        uint8_t row = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_zone = 0U;
                        cdb_control.cdb_zone_col = 0U;
                        cdb_control.cdb_zone_row = 0U;
                        if(cdb_control.cdb_cmd_length != 1U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_SINGLE_ZONE, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        zone = cdb_control.cdb_payload[0];
                        cdb_control.cdb_zone = zone;
                        cdb_control.cdb_zone_col = 0U;
                        cdb_control.cdb_zone_row = 0U;
                        if(zone > 96U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_SINGLE_ZONE, zone,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_SINGLE_ZONE, zone,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_SINGLE_ZONE, zone,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_single_zone(zone, &col, &row);
                        cdb_control.cdb_zone_col = col;
                        cdb_control.cdb_zone_row = row;
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_SINGLE_ZONE, zone,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_SINGLE_ZONE, zone,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_PWM0_DUTY: /* -20V 占空比 → SA100 0x013B */
                    {
                        uint8_t duty;
                        uint8_t high = 0U;
                        uint8_t low = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_pwm_duty = 0U;
                        cdb_control.cdb_pwm_high = 0U;
                        cdb_control.cdb_pwm_low = 0U;
                        if(cdb_control.cdb_cmd_length != 1U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PWM0_DUTY, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        duty = cdb_control.cdb_payload[0];
                        cdb_control.cdb_pwm_duty = duty;
                        if((duty < 1U) || (duty > 99U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PWM0_DUTY, duty,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PWM0_DUTY, duty,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PWM0_DUTY, duty,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_pwm0_duty(duty, &high, &low);
                        cdb_control.cdb_pwm_high = high;
                        cdb_control.cdb_pwm_low = low;
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PWM0_DUTY, duty,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        g_spad_cfg.pwm0_duty = duty;
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PWM0_DUTY, duty,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_TH_CAL_K_LONG: /* K1/K2/Switch → SA100 0x011F */
                    {
                        uint8_t k1;
                        uint8_t k2;
                        uint16_t k_switch;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_th_k1 = 0U;
                        cdb_control.cdb_th_k2 = 0U;
                        cdb_control.cdb_th_switch = 0U;
                        /* 4B：k1 k2 switchBE；2B：仅 k1 k2，switch 沿用镜像 */
                        if((cdb_control.cdb_cmd_length != 4U) &&
                           (cdb_control.cdb_cmd_length != 2U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_K_LONG, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        k1 = cdb_control.cdb_payload[0];
                        k2 = cdb_control.cdb_payload[1];
                        if(cdb_control.cdb_cmd_length == 4U) {
                            k_switch = (uint16_t)(((uint16_t)cdb_control.cdb_payload[2] << 8) |
                                                  cdb_control.cdb_payload[3]);
                        } else {
                            k_switch = g_spad_cfg.th_k1_k2_switch_long;
                        }
                        cdb_control.cdb_th_k1 = k1;
                        cdb_control.cdb_th_k2 = k2;
                        cdb_control.cdb_th_switch = k_switch;
                        if((k1 > 63U) || (k2 > 63U) || (k_switch > 4095U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_K_LONG,
                                          ((uint32_t)k1 << 8) | k2,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_K_LONG,
                                          ((uint32_t)k1 << 8) | k2,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_K_LONG,
                                          ((uint32_t)k1 << 8) | k2,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_th_cal_k_long(g_spad_cfg.th_channel, k1, k2, k_switch);
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_K_LONG,
                                          ((uint32_t)k1 << 8) | k2,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        g_spad_cfg.th_k1_long = k1;
                        g_spad_cfg.th_k2_long = k2;
                        g_spad_cfg.th_k1_k2_switch_long = k_switch;
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_K_LONG,
                                      ((uint32_t)k1 << 8) | k2,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_TH_CAL_OFFSET_LONG: /* Offset1/2 → SA100 0x0120 */
                    {
                        uint32_t offset1;
                        uint32_t offset2;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_th_offset1 = 0UL;
                        cdb_control.cdb_th_offset2 = 0UL;
                        if(cdb_control.cdb_cmd_length != 6U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_OFFSET_LONG, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        offset1 = ((uint32_t)cdb_control.cdb_payload[0] << 16) |
                                  ((uint32_t)cdb_control.cdb_payload[1] << 8) |
                                  (uint32_t)cdb_control.cdb_payload[2];
                        offset2 = ((uint32_t)cdb_control.cdb_payload[3] << 16) |
                                  ((uint32_t)cdb_control.cdb_payload[4] << 8) |
                                  (uint32_t)cdb_control.cdb_payload[5];
                        cdb_control.cdb_th_offset1 = offset1;
                        cdb_control.cdb_th_offset2 = offset2;
                        if((offset1 > 0x3FFFFFUL) || (offset2 > 0x3FFFFFUL)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_OFFSET_LONG, offset1,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_OFFSET_LONG, offset1,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_OFFSET_LONG, offset1,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_th_cal_offset_long(g_spad_cfg.th_channel, offset1, offset2);
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_OFFSET_LONG, offset1,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        g_spad_cfg.th_offset1_long = offset1;
                        g_spad_cfg.th_offset2_long = offset2;
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TH_CAL_OFFSET_LONG, offset1,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_LASER_PCH_PERIOD_SHORT: /* 短距 PCH → SA100 0x0146 */
                    {
                        uint16_t pch;
                        uint16_t echo_pch = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_pch_short = 0U;
                        /* 2B 大端；1B：仅低字节 */
                        if((cdb_control.cdb_cmd_length != 2U) &&
                           (cdb_control.cdb_cmd_length != 1U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_SHORT, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        if(cdb_control.cdb_cmd_length == 2U) {
                            pch = (uint16_t)(((uint16_t)cdb_control.cdb_payload[0] << 8) |
                                             cdb_control.cdb_payload[1]);
                        } else {
                            pch = (uint16_t)cdb_control.cdb_payload[0];
                        }
                        cdb_control.cdb_pch_short = pch;
                        if(pch > SG_LASER_PCH_PERIOD_SHORT_MAX) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_SHORT, pch,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_SHORT, pch,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_SHORT, pch,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_laser_pch_period_short(pch, &echo_pch);
                        if(st == SG_OK) {
                            cdb_control.cdb_pch_short = echo_pch;
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_SHORT, pch,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        g_spad_cfg.laser_pch_period_short = echo_pch;
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_SHORT, echo_pch,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_LASER_PCH_PERIOD_LONG: /* 长距 PCH → SA100 0x0144 */
                    {
                        uint16_t pch;
                        uint16_t echo_pch = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_pch_long = 0U;
                        /* 2B 大端；1B：仅低字节 */
                        if((cdb_control.cdb_cmd_length != 2U) &&
                           (cdb_control.cdb_cmd_length != 1U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_LONG, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        if(cdb_control.cdb_cmd_length == 2U) {
                            pch = (uint16_t)(((uint16_t)cdb_control.cdb_payload[0] << 8) |
                                             cdb_control.cdb_payload[1]);
                        } else {
                            pch = (uint16_t)cdb_control.cdb_payload[0];
                        }
                        cdb_control.cdb_pch_long = pch;
                        if(pch > SG_LASER_PCH_PERIOD_LONG_MAX) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_LONG, pch,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_LONG, pch,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_LONG, pch,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_laser_pch_period_long(pch, &echo_pch);
                        if(st == SG_OK) {
                            cdb_control.cdb_pch_long = echo_pch;
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_LONG, pch,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        g_spad_cfg.laser_pch_period_long = echo_pch;
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_LASER_PCH_PERIOD_LONG, echo_pch,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_TCSPC_START_WAIT_SHORT: /* 短距采样窗 → SA100 0x014A */
                    {
                        int16_t delta;
                        int16_t echo_delta = 0;
                        uint16_t pos_even = 0U;
                        uint16_t pos_odd = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_tcspc_delta = 0;
                        cdb_control.cdb_tcspc_pos_even = 0U;
                        cdb_control.cdb_tcspc_pos_odd = 0U;
                        if(cdb_control.cdb_cmd_length != 2U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TCSPC_START_WAIT_SHORT, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        delta = (int16_t)(((uint16_t)cdb_control.cdb_payload[0] << 8) |
                                          cdb_control.cdb_payload[1]);
                        cdb_control.cdb_tcspc_delta = delta;
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TCSPC_START_WAIT_SHORT,
                                          (uint32_t)(uint16_t)delta,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TCSPC_START_WAIT_SHORT,
                                          (uint32_t)(uint16_t)delta,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_tcspc_start_wait_short(delta, &echo_delta,
                                                               &pos_even, &pos_odd);
                        if(st == SG_OK) {
                            cdb_control.cdb_tcspc_delta = echo_delta;
                            cdb_control.cdb_tcspc_pos_even = pos_even;
                            cdb_control.cdb_tcspc_pos_odd = pos_odd;
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            } else if(st == SG_ERR_NACK) {
                                /* 对端 0x0005：平移后位置越界等 */
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TCSPC_START_WAIT_SHORT,
                                          (uint32_t)(uint16_t)delta, OTA_OP_CODE, nrc);
                            break;
                        }
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TCSPC_START_WAIT_SHORT,
                                      ((uint32_t)pos_even << 16) | pos_odd,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_WINDOW_WIDTH: /* → SA100 0x014B */
                    case CDB_CMD_SET_COM_WINDOW_WIDTH: /* → SA100 0x014C */
                    case CDB_CMD_SET_INTENSITY_RADIUS_L: /* → SA100 0x014D */
                    case CDB_CMD_SET_INTENSITY_RADIUS_R: /* → SA100 0x014E */
                    {
                        uint8_t ch;
                        uint8_t val_l;
                        uint8_t val_s;
                        uint8_t echo_ch = 0U;
                        uint8_t echo_l = 0U;
                        uint8_t echo_s = 0U;
                        uint8_t max_val;
                        sg_status_t st;
                        uint8_t nrc;
                        uint16_t cmd = cdb_control.cdb_cmd_id;
                        uint32_t log_val;

                        if((cdb_control.cdb_cmd_length != 3U) &&
                           (cdb_control.cdb_cmd_length != 2U) &&
                           (cdb_control.cdb_cmd_length != 1U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cmd, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        if(cdb_control.cdb_cmd_length == 3U) {
                            ch = cdb_control.cdb_payload[0];
                            val_l = cdb_control.cdb_payload[1];
                            val_s = cdb_control.cdb_payload[2];
                        } else if(cdb_control.cdb_cmd_length == 2U) {
                            ch = cdb_control.cdb_payload[0];
                            val_l = cdb_control.cdb_payload[1];
                            val_s = val_l; /* 旧 2B：long=short */
                        } else {
                            ch = 0U; /* 1B：广播全通道 */
                            val_l = cdb_control.cdb_payload[0];
                            val_s = val_l;
                        }
                        max_val = ((cmd == CDB_CMD_SET_INTENSITY_RADIUS_L) ||
                                   (cmd == CDB_CMD_SET_INTENSITY_RADIUS_R)) ? 31U : 63U;
                        cdb_control.cdb_sa_ch = ch;
                        if(cmd == CDB_CMD_SET_WINDOW_WIDTH) {
                            cdb_control.cdb_window_width = val_l;
                            cdb_control.cdb_window_width_s = val_s;
                        } else if(cmd == CDB_CMD_SET_COM_WINDOW_WIDTH) {
                            cdb_control.cdb_com_window_width = val_l;
                            cdb_control.cdb_com_window_width_s = val_s;
                        } else if(cmd == CDB_CMD_SET_INTENSITY_RADIUS_L) {
                            cdb_control.cdb_intensity_radius_l = val_l;
                            cdb_control.cdb_intensity_radius_l_s = val_s;
                        } else {
                            cdb_control.cdb_intensity_radius_r = val_l;
                            cdb_control.cdb_intensity_radius_r_s = val_s;
                        }
                        log_val = ((uint32_t)ch << 16) | ((uint32_t)val_l << 8) | val_s;
                        if((ch > 7U) || (val_l > max_val) || (val_s > max_val)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cmd, log_val,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cmd, log_val,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cmd, log_val,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        if(cmd == CDB_CMD_SET_WINDOW_WIDTH) {
                            st = sg_api_set_window_width(ch, val_l, val_s,
                                                         &echo_ch, &echo_l, &echo_s);
                        } else if(cmd == CDB_CMD_SET_COM_WINDOW_WIDTH) {
                            st = sg_api_set_com_window_width(ch, val_l, val_s,
                                                             &echo_ch, &echo_l, &echo_s);
                        } else if(cmd == CDB_CMD_SET_INTENSITY_RADIUS_L) {
                            st = sg_api_set_intensity_radius_l(ch, val_l, val_s,
                                                               &echo_ch, &echo_l, &echo_s);
                        } else {
                            st = sg_api_set_intensity_radius_r(ch, val_l, val_s,
                                                               &echo_ch, &echo_l, &echo_s);
                        }
                        if(st == SG_OK) {
                            cdb_control.cdb_sa_ch = echo_ch;
                            if(cmd == CDB_CMD_SET_WINDOW_WIDTH) {
                                cdb_control.cdb_window_width = echo_l;
                                cdb_control.cdb_window_width_s = echo_s;
                            } else if(cmd == CDB_CMD_SET_COM_WINDOW_WIDTH) {
                                cdb_control.cdb_com_window_width = echo_l;
                                cdb_control.cdb_com_window_width_s = echo_s;
                            } else if(cmd == CDB_CMD_SET_INTENSITY_RADIUS_L) {
                                cdb_control.cdb_intensity_radius_l = echo_l;
                                cdb_control.cdb_intensity_radius_l_s = echo_s;
                            } else {
                                cdb_control.cdb_intensity_radius_r = echo_l;
                                cdb_control.cdb_intensity_radius_r_s = echo_s;
                            }
                            if((echo_ch >= 1U) && (echo_ch <= 7U)) {
                                g_spad_cfg.th_channel = echo_ch;
                            }
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)cmd, log_val, OTA_OP_CODE, nrc);
                            break;
                        }
                        write_cdb_log(0x2000, (uint32_t)cmd,
                                      ((uint32_t)echo_ch << 16) | ((uint32_t)echo_l << 8) | echo_s,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_PCH_LASER_GAP_SHORT: /* → SA100 0x0150 */
                    {
                        uint16_t gap;
                        uint16_t echo_gap = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_pch_laser_gap_short = 0U;
                        if(cdb_control.cdb_cmd_length != 2U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_LASER_GAP_SHORT, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        gap = (uint16_t)(((uint16_t)cdb_control.cdb_payload[0] << 8) |
                                         cdb_control.cdb_payload[1]);
                        cdb_control.cdb_pch_laser_gap_short = gap;
                        if((gap < 10U) || (gap > 350U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_LASER_GAP_SHORT, gap,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_LASER_GAP_SHORT, gap,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_LASER_GAP_SHORT, gap,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_pch_laser_gap_short(gap, &echo_gap);
                        if(st == SG_OK) {
                            cdb_control.cdb_pch_laser_gap_short = echo_gap;
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_LASER_GAP_SHORT, gap,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_LASER_GAP_SHORT, echo_gap,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_PCH_WAIT_LONG: /* → SA100 0x0151，laser0 与 laser1 都成功才 OK */
                    {
                        uint16_t delay;
                        uint16_t echo_delay = 0U;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_pch_wait_delay = 0U;
                        if(cdb_control.cdb_cmd_length != 2U) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_WAIT_LONG, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        delay = (uint16_t)(((uint16_t)cdb_control.cdb_payload[0] << 8) |
                                           cdb_control.cdb_payload[1]);
                        cdb_control.cdb_pch_wait_delay = delay;
                        if((delay < SG_SHOT_PCH_GAP_MIN) || (delay > SG_SHOT_PCH_GAP_MAX)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_WAIT_LONG, delay,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_WAIT_LONG, delay,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_WAIT_LONG, delay,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_shot_pch_wait_long(delay, &echo_delay);
                        if(st == SG_OK) {
                            cdb_control.cdb_pch_wait_delay = echo_delay;
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_WAIT_LONG, delay,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_PCH_WAIT_LONG, echo_delay,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case CDB_CMD_SET_TOTAL_NUM_SHOT: /* → SA100 0x010C long/short shot */
                    {
                        uint8_t ch;
                        uint16_t total_long;
                        uint16_t total_short;
                        sg_status_t st;
                        uint8_t nrc;

                        cdb_control.cdb_shot_ch = 0U;
                        cdb_control.cdb_total_long_shot = 0U;
                        cdb_control.cdb_total_short_shot = 0U;
                        if((cdb_control.cdb_cmd_length != 5U) &&
                           (cdb_control.cdb_cmd_length != 4U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_INVALID_FORMAT_LENGTH;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TOTAL_NUM_SHOT, 0U,
                                          OTA_OP_CODE, CDB_ERR_INVALID_FORMAT_LENGTH);
                            break;
                        }
                        if(cdb_control.cdb_cmd_length == 5U) {
                            ch = cdb_control.cdb_payload[0];
                            total_long = (uint16_t)(((uint16_t)cdb_control.cdb_payload[1] << 8) |
                                                    cdb_control.cdb_payload[2]);
                            total_short = (uint16_t)(((uint16_t)cdb_control.cdb_payload[3] << 8) |
                                                     cdb_control.cdb_payload[4]);
                        } else {
                            ch = g_spad_cfg.channel;
                            total_long = (uint16_t)(((uint16_t)cdb_control.cdb_payload[0] << 8) |
                                                    cdb_control.cdb_payload[1]);
                            total_short = (uint16_t)(((uint16_t)cdb_control.cdb_payload[2] << 8) |
                                                     cdb_control.cdb_payload[3]);
                        }
                        cdb_control.cdb_shot_ch = ch;
                        cdb_control.cdb_total_long_shot = total_long;
                        cdb_control.cdb_total_short_shot = total_short;
                        if((ch > 7U) || (total_long > 8191U) || (total_short > 8191U)) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TOTAL_NUM_SHOT,
                                          ((uint32_t)total_long << 16) | total_short,
                                          OTA_OP_CODE, CDB_ERR_REQUEST_OUT_OF_RANGE);
                            break;
                        }
                        if(sg_fw_upgrade_bus_busy() || sg_api_lada_owner_busy()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TOTAL_NUM_SHOT,
                                          ((uint32_t)total_long << 16) | total_short,
                                          OTA_OP_CODE, CDB_ERR_CONDITIONS_NOT_CORRECT);
                            break;
                        }
                        if(!sg_api_is_link_ready()) {
                            cdb_control.cdb_answer_execute_result = CDB_ERR_APP_NOT_READY;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TOTAL_NUM_SHOT,
                                          ((uint32_t)total_long << 16) | total_short,
                                          OTA_OP_CODE, CDB_ERR_APP_NOT_READY);
                            break;
                        }
                        st = sg_api_set_total_num_shot(ch, total_long, total_short);
                        if(st == SG_OK) {
                            g_spad_cfg.channel = ch;
                            g_spad_cfg.total_long_shot = total_long;
                            g_spad_cfg.total_short_shot = total_short;
                            iic1_shot_regs_mirror(total_long, total_short);
                        }
                        if(st != SG_OK) {
                            nrc = CDB_ERR_UNSPECIFIED;
                            if(st == SG_ERR_PARAM) {
                                nrc = CDB_ERR_REQUEST_OUT_OF_RANGE;
                            } else if(st == SG_ERR_BUSY) {
                                nrc = CDB_ERR_CONDITIONS_NOT_CORRECT;
                            } else if((st == SG_ERR_TIMEOUT) || (st == SG_ERR_PEER_ABSENT)) {
                                nrc = CDB_ERR_TIMEOUT;
                            }
                            cdb_control.cdb_answer_execute_result = nrc;
                            cdb_control.cdb_data_handle_state_machine = ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TOTAL_NUM_SHOT,
                                          ((uint32_t)total_long << 16) | total_short,
                                          OTA_OP_CODE, nrc);
                            break;
                        }
                        write_cdb_log(0x2000, (uint32_t)CDB_CMD_SET_TOTAL_NUM_SHOT,
                                      ((uint32_t)total_long << 16) | total_short,
                                      OTA_OP_CODE, 0x00);
                        cdb_control.cdb_data_handle_state_machine = ST_EXIT;
                        break;
                    }
                    case 0x0011://ECU复位
                        if(cdb_control.cdb_payload[0]==0x01)
                        {
                            write_cdb_log(0x2000, (uint32_t)(0x0011), (uint32_t)cdb_control.cdb_payload[0], OTA_OP_CODE,  0x00);
                            nvic_system_reset();
                        }
                        break;
                    case 0x0025://请求上传
                    {
                        switch(cdb_control.cdb_payload[0])
                        {
//                          case 0x00://内部参数表文件  //目前没有这个文件暂时注释 2026 03013 by maple
//                          break;
                            case 0x01://算法标定文件
                                cdb_control.cdb_otp_total_lenth=OTP_MAX_BYTES;
                                cdb_control.cdb_otp_upload_data_address=0;
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_otp_upload_data_total_len=0;
                                cdb_control.upload_data_from_flash_or_e2p=FROM_FLASH;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息
                                if(DATAFLASH_ENABLE_FLAG_ADDR==0xffff8f00)//若dataflash已经使能
                                {
                                    cdb_control.upload_data_base_addr=OTP_BASE_ADDR_IN_DATAFLASH;//0x0026读取时候的起始物理地址    
                                }
                                else
                                {
                                    cdb_control.upload_data_base_addr=OTP_BASE_ADDR_IN_FLASH;//0x0026读取时候的起始物理地址    
                                }                       
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                write_cdb_log(0x2000, (uint32_t)(0x0025), (uint32_t)cdb_control.cdb_payload[0], OTA_OP_CODE,  0x00);
                                break;
                            case 0x02:///异常快照信息     
                                cdb_control.cdb_otp_total_lenth=ALARMS_LOG_PER_LENGTH;
                                cdb_control.cdb_otp_upload_data_address=0;
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_otp_upload_data_total_len=0;
                                cdb_control.upload_data_from_flash_or_e2p=FROM_E2P_ALARMS_NEW;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息  
                                //在这里加读指针的转换
                                cdb_control.upload_data_base_addr=ALARMS_LOG_START_ADDR;//0x0026读取时候的起始物理地址:快照中这个地址需要根据最新的地址指针
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            case 0x11://死机日志                        
                                cdb_control.cdb_otp_total_lenth=CRASH_LOG_LENGTH;
                                cdb_control.cdb_otp_upload_data_address=0;
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_otp_upload_data_total_len=0;
                                cdb_control.upload_data_from_flash_or_e2p=FROM_E2P_CRASH;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息                       
                                cdb_control.upload_data_base_addr=get_crash_log_upload_addr();//0x0026读取时候的起始物理地址
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            case 0x21://最新记录的告警                 
                                cdb_control.cdb_otp_total_lenth=ALARMS_LOG_TOTAL_LENGTH;
                                cdb_control.cdb_otp_upload_data_address=0;
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_otp_upload_data_total_len=0;
                                cdb_control.upload_data_from_flash_or_e2p=FROM_E2P_ALARMS_NEW;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息                      
                                cdb_control.upload_data_base_addr=get_alarm_log_upload_addr();//0x0026读取时候的起始物理地址
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            case 0x22://运行(性能)日志信息， ~2小时内运行日志信息ID。 
                                cdb_control.cdb_otp_total_lenth=PERFORMANCE_LOG_LENGTH;
                                cdb_control.cdb_otp_upload_data_address=0;
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_otp_upload_data_total_len=0;
                                cdb_control.upload_data_from_flash_or_e2p=FROM_E2P_PERFORMANCE;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息                         
                                cdb_control.upload_data_base_addr=get_perf_log_upload_addr();//0x0026读取时候的起始物理地址
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            case 0x80://操作日志 
                                cdb_control.cdb_otp_total_lenth=OPERATION_LOG_LENGTH;
                                cdb_control.cdb_otp_upload_data_address=0;
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_otp_upload_data_total_len=0;
                                cdb_control.upload_data_from_flash_or_e2p=FROM_E2P_OPERATION;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息                   
                                cdb_control.upload_data_base_addr=get_operate_log_upload_addr();//0x0026读取时候的起始物理地址
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
//                          case 0x84://运行日志 
//                              cdb_control.cdb_data_handle_state_machine=ST_EXIT;
//                              break;
                            default:
                                cdb_control.upload_data_base_addr=0xFFFFFFFF;//0x0026读取时候的起始物理地址设置为非法
                                cdb_control.upload_data_from_flash_or_e2p=0;//获取目前日志读取方向，不同的ID在0x0026上传不同的信息                        
                                cdb_control.cdb_answer_execute_result=0x83;//不支持的日志上传ID
                                cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                break;
                        }
                    }                                                       
                        break; 
                    
                    case 0x0026://请求上传
                    {
                        uint32_t upload_phys;
                        uint16_t upload_n;
                        uint16_t len_of_single;

                        cdb_control.cdb_otp_upload_data_address=(cdb_control.cdb_payload[0]<<24)+(cdb_control.cdb_payload[1]<<16)+
                            (cdb_control.cdb_payload[2]<<8)+(cdb_control.cdb_payload[3]<<0);
                        cdb_control.cdb_otp_upload_data_len=(cdb_control.cdb_payload[4]<<24)+(cdb_control.cdb_payload[5]<<16)+
                            (cdb_control.cdb_payload[6]<<8)+(cdb_control.cdb_payload[7]<<0);
                        if(cdb_control.cdb_otp_upload_data_len > CDB_UPLOAD_MAX_PAYLOAD)
                        {
                            cdb_control.cdb_otp_upload_data_len=0;
                            cdb_control.cdb_answer_execute_result=0x14;//响应过长，超出应答邮箱
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        cdb_control.cdb_otp_upload_data_total_len +=cdb_control.cdb_otp_upload_data_len;//记录已上传的总长度
                        upload_n=(uint16_t)cdb_control.cdb_otp_upload_data_len;
                        len_of_single=(uint16_t)(0x04U + upload_n);
                        cdb_control.cdb_answer_cacal_buffer[4]=len_of_single>>8;
                        cdb_control.cdb_answer_cacal_buffer[5]=(uint8_t)len_of_single;
                        cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_otp_upload_data_address>>24;
                        cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.cdb_otp_upload_data_address>>16;
                        cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_otp_upload_data_address>>8;
                        cdb_control.cdb_answer_cacal_buffer[9]=cdb_control.cdb_otp_upload_data_address>>0;
                        if(cdb_control.upload_data_base_addr==0xffffffff)//读取物理基地址合法性检查
                        {
                            cdb_control.cdb_otp_upload_data_len=0;
                            cdb_control.cdb_answer_execute_result=0x84;//读取物理基地址不合法，0x0025指令下发有问题
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        upload_phys=cdb_control.upload_data_base_addr+cdb_control.cdb_otp_upload_data_address;
                        switch(cdb_control.upload_data_from_flash_or_e2p)//判断从哪里读
                        {
                            case FROM_FLASH:
                            {
                                if(read_flash_anylength(upload_phys,&cdb_control.cdb_answer_cacal_buffer[10],upload_n)==0)
                                {
                                    cdb_control.cdb_otp_upload_data_len=0;
                                    cdb_control.cdb_answer_execute_result=0x79;//读取失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                                cdb_control.cdb_answer_cacal_buffer[10+upload_n]=cdb_control.counter>>8;
                                cdb_control.cdb_answer_cacal_buffer[11+upload_n]=cdb_control.counter;
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                                                
                            }
                            case FROM_E2P_ALARMS_NEW:
                            {
                                if(alarm_log_read_any_length(upload_phys,&cdb_control.cdb_answer_cacal_buffer[10],upload_n)==0)
                                {
                                    cdb_control.cdb_otp_upload_data_len=0;
                                    cdb_control.cdb_answer_execute_result=0x79;//读取失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                                cdb_control.cdb_answer_cacal_buffer[10+upload_n]=cdb_control.counter>>8;
                                cdb_control.cdb_answer_cacal_buffer[11+upload_n]=cdb_control.counter;
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            }
                            case FROM_E2P_PERFORMANCE:
                            {
                                if(performance_log_read_any_length(upload_phys,&cdb_control.cdb_answer_cacal_buffer[10],upload_n)==0)
                                {
                                    cdb_control.cdb_otp_upload_data_len=0;
                                    cdb_control.cdb_answer_execute_result=0x79;//读取失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                                cdb_control.cdb_answer_cacal_buffer[10+upload_n]=cdb_control.counter>>8;
                                cdb_control.cdb_answer_cacal_buffer[11+upload_n]=cdb_control.counter;                                                
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            }
                            case FROM_E2P_OPERATION:
                            {
                                if(operation_log_read_any_length(upload_phys,&cdb_control.cdb_answer_cacal_buffer[10],upload_n)==0)
                                {
                                    cdb_control.cdb_otp_upload_data_len=0;
                                    cdb_control.cdb_answer_execute_result=0x79;//读取失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                                cdb_control.cdb_answer_cacal_buffer[10+upload_n]=cdb_control.counter>>8;
                                cdb_control.cdb_answer_cacal_buffer[11+upload_n]=cdb_control.counter;
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            }
                            case FROM_E2P_CRASH:
                            {
                                if(crash_log_read_any_length(upload_phys,&cdb_control.cdb_answer_cacal_buffer[10],upload_n)==0)
                                {
                                    cdb_control.cdb_otp_upload_data_len=0;
                                    cdb_control.cdb_answer_execute_result=0x79;//读取失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                                cdb_control.cdb_answer_cacal_buffer[10+upload_n]=cdb_control.counter>>8;
                                cdb_control.cdb_answer_cacal_buffer[11+upload_n]=cdb_control.counter;
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            }
                            default:
                                cdb_control.cdb_otp_upload_data_len=0;
                                cdb_control.cdb_answer_execute_result=0x84;//读取指向有问题，模组不知道从哪里拿取数据，0x0025指令下发有问题
                                cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                break;
                        }
                    }
                        break; //结束case 0x0026
                    
                    case 0x0027://上传数组中止消息(0x0027) 
                    {
                        cdb_control.cdb_otp_upload_data_address=0;
                        cdb_control.cdb_otp_upload_data_len=0;
                        cdb_control.cdb_otp_upload_data_total_len=0;
                    }
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    
                    case 0x0028://上传数据完成 
                    {
                        cdb_control.cdb_otp_upload_data_address=0;
                        cdb_control.cdb_otp_upload_data_len=0;
                        cdb_control.cdb_otp_upload_data_total_len=0;
                    }   
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break; 
                    case 0x0020://启动下载消息
                        /*
                         * 默认：上位机下发裸 SPAD bin → 写 SG_FW_FLASH_BASE(0x28000)，
                         *       0x0023 成功后再置 0x5524/0x5520 触发 UART 对端升级
                         *       （AABBCCDD=APP；载荷第5字节非0则 AAAABBBB=仅Boot）。
                         * 特殊：0x08005068==0x01010101 → 刷拓展 Boot(0x23000)，不置 SPAD 魔数。
                         * 本板 MCU APP/OTP：走 Boot/拓展 Boot+包头，不在此路径。
                         */
                        cdb_control.cdb_move_pointer = 0;
                        cdb_control.cdb_wirte_error = 0;
                        cdb_control.cdb_wirte_succ = 0;
                        memset(&cdb_control.cdb_write_buffer[0], 0xff, 1800);

                        if(OTA_TARGET==0x01010101)
                        {
                            cdb_control.cdb_ota_target_addr=0x08023000;//必要时候刷boot-ex
                        }
                        else
                        {
                            cdb_control.cdb_ota_target_addr=SG_FW_FLASH_BASE_ADDR;/* SPAD 裸 bin 缓存 */
                        }
                        cdb_control.cdb_data_addr=0;
                        cdb_control.cdb_total_write_size=0;
                        cdb_control.cdb_total_size=0;
                        cdb_control.cdb_write_data_addr_offset=0;
                        cdb_control.cdb_total_size=(cdb_control.cdb_payload[0]<<24)+(cdb_control.cdb_payload[1]<<16)+
                            (cdb_control.cdb_payload[2]<<8)+(cdb_control.cdb_payload[3]<<0);//要接收的总数据量
                        if((cdb_control.cdb_total_size == 0U) ||
                           (cdb_control.cdb_total_size > SG_FW_FLASH_MAX_SIZE) ||
                           ((cdb_control.cdb_ota_target_addr == SG_FW_FLASH_BASE_ADDR) &&
                            (cdb_control.cdb_total_size > SG_BOOT_FW_MAX_SIZE)))
                        {
                            cdb_control.cdb_answer_execute_result=0x13;/* 长度无效 */
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        /* 新下载会话：必须清掉 0x0010 留下的 bit7，否则 0x0021 会一直回 0x80 */
                        cdb_control.cdb_ota_trace = 0x01U;
                        cdb_control.cdb_answer_execute_result=0x00;
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0021://下载数据
                        /* bit0=已 0x0020；bit7=曾 0x0010 跳转痕迹。
                         * SPAD 裸 bin 写 0x28000 不依赖跳转，只要求已启动下载。
                         * 刷拓展 Boot(0x23000) 仍禁止在跳转失败痕迹下继续写。 */
                        if((cdb_control.cdb_ota_trace & 0x01U) == 0U)
                        {
                            cdb_control.cdb_answer_execute_result=0x80;/* 未先发 0x0020 */
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        if((cdb_control.cdb_ota_target_addr == 0x08023000UL) &&
                           ((cdb_control.cdb_ota_trace & 0x80U) != 0U))
                        {
                            cdb_control.cdb_answer_execute_result=0x80;/* 跳转失败后不允许刷 B 区 */
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        cdb_control.cdb_data_addr=(cdb_control.cdb_payload[0]<<24)+(cdb_control.cdb_payload[1]<<16)+
                            (cdb_control.cdb_payload[2]<<8)+(cdb_control.cdb_payload[3]<<0);//要接收的总数据量
                        for(int i =0;i<(cdb_control.cdb_cmd_length-4);i++)
                        {
                            cdb_control.cdb_write_buffer[cdb_control.cdb_move_pointer]=cdb_control.cdb_payload[i+4];
                            cdb_control.cdb_move_pointer++;
                        }
                        if(cdb_control.cdb_move_pointer>=1024)//指针溢出时开始写
                        {
                            if(I2C_BOOT_ProgramDatatoFlash_page(cdb_control.cdb_ota_target_addr+cdb_control.cdb_write_data_addr_offset,cdb_control.cdb_write_buffer)==FMC_READY)
                            {
                                cdb_control.cdb_write_data_addr_offset+=1024;//增加偏移
                                cdb_control.cdb_total_write_size+=1024;//写成功的数据量之和，用于整包校验
                                memset(&cdb_control.cdb_write_buffer[0],0xff, 1024);//前1024个置0xff 
                                memcpy(&cdb_control.cdb_write_buffer[0], &cdb_control.cdb_write_buffer[1024], cdb_control.cdb_move_pointer-1024);
                                cdb_control.cdb_move_pointer=cdb_control.cdb_move_pointer-1024;     
                                cdb_control.cdb_wirte_succ++;
                                cdb_control.cdb_answer_execute_result=0x00;
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            }
                            else
                            {
                            //写失败
                                cdb_control.cdb_answer_execute_result=0x72;//一般编程故障                 
                                cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                cdb_control.cdb_wirte_error++;
                                break;
                            }
                        }
                        if((cdb_control.cdb_total_write_size+cdb_control.cdb_move_pointer)==cdb_control.cdb_total_size)//如果达到预期的数据量说明接收完毕了，整包校验
                        {
                            if(I2C_BOOT_ProgramDatatoFlash_page(cdb_control.cdb_ota_target_addr+cdb_control.cdb_write_data_addr_offset,cdb_control.cdb_write_buffer)==FMC_READY)
                            {
                                cdb_control.cdb_total_write_size+=cdb_control.cdb_move_pointer;//到这基本上写完了，下面如果接收下载完成进行整包校验
                                memset(&cdb_control.cdb_write_buffer[0],0xff, 1024); 
                                cdb_control.cdb_move_pointer=0; //这个清零很关键，要是不清零，后面继续来包了，无法检验；   
                                cdb_control.cdb_wirte_succ++;
                                cdb_control.cdb_ota_trace=0;
                                cdb_control.cdb_answer_execute_result=0x00;
                                cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                                break;
                            }
                            else
                            {
                                //写失败
                                cdb_control.cdb_answer_execute_result=0x72;//一般编程故障
                                cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                cdb_control.cdb_wirte_error++;
                                break;
                            }
                        }
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                        
                    case 0x0022://下载终止
                        cdb_control.cdb_ota_trace=0;//清除下载痕迹
                        cdb_control.cdb_data_addr=0;
                        cdb_control.cdb_total_write_size=0;
                        cdb_control.cdb_total_size=0;
                        cdb_control.cdb_write_data_addr_offset=0;//写的偏移地址清零
                        memset(&cdb_control.cdb_write_buffer[0],0xff, 1800); 
                        memset(&cdb_control.cdb_payload[0],0xff, 600);//在整包校验失败的时候会下发，后面加是否回退 
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0023://下载完成
                        if(((cdb_control.cdb_total_size==cdb_control.cdb_total_write_size)&&(cdb_control.cdb_move_pointer==0))&&(cdb_control.cdb_wirte_error==0))//写的数据量等于总数据量，且后续不会继续来包
                        {
                            uint32_t done_size = cdb_control.cdb_total_size;
                            uint32_t done_target = cdb_control.cdb_ota_target_addr;

                            /* SPAD：对已写入 0x28000 的镜像做整包 CRC，与 0x0023 载荷中的 CRC 比对，通过才置魔数 */
                            if(done_target == SG_FW_FLASH_BASE_ADDR)
                            {
                                uint32_t host_crc = 0U;
                                uint32_t flash_crc = 0U;
                                if(cdb_control.cdb_cmd_length < 4U)
                                {
                                    cdb_control.cdb_answer_execute_result=0x10;/* 缺整包CRC */
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    write_cdb_log(0x2000, (uint32_t)(0x0023), done_size, OTA_OP_CODE, 0x10);
                                    break;
                                }
                                host_crc = ((uint32_t)cdb_control.cdb_payload[0] << 24) |
                                           ((uint32_t)cdb_control.cdb_payload[1] << 16) |
                                           ((uint32_t)cdb_control.cdb_payload[2] << 8) |
                                           ((uint32_t)cdb_control.cdb_payload[3]);
                                if(dtof_cal_crc32_flash(done_target, done_size, &flash_crc) != CDB_SUCCESS)
                                {
                                    cdb_control.cdb_answer_execute_result=0x10;
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    write_cdb_log(0x2000, (uint32_t)(0x0023), done_size, OTA_OP_CODE, 0x10);
                                    break;
                                }
                                if(host_crc != flash_crc)
                                {
                                    cdb_control.cdb_answer_execute_result=0x10;/* 整包CRC不一致 */
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    write_cdb_log(0x2000, (uint32_t)(0x0023), flash_crc, OTA_OP_CODE, 0x10);
                                    break;
                                }
                                /* 0x0023 载荷：CRC32(4B) [+ mode(1B)]；
                                 * mode=0/缺省 → AABBCCDD(对端APP)；mode!=0 → AAAABBBB(对端仅Boot) */
                                {
                                    uint32_t arm_magic = SG_FW_UPG_MAGIC;
                                    if((cdb_control.cdb_cmd_length >= 5U) &&
                                       (cdb_control.cdb_payload[4] != 0U)) {
                                        arm_magic = SG_FW_UPG_MAGIC_FIRST_FLASH;
                                    }
                                    if(sg_fw_upgrade_arm_spad_image(done_size, arm_magic) != SG_OK)
                                    {
                                        cdb_control.cdb_answer_execute_result=0x10;
                                        cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                        write_cdb_log(0x2000, (uint32_t)(0x0023), done_size, OTA_OP_CODE, 0x10);
                                        break;
                                    }
                                }
                            }

                            //整包长度校验成功（SPAD 另含 Flash CRC）
                            cdb_control.cdb_data_addr=0;
                            cdb_control.cdb_total_write_size=0;
                            cdb_control.cdb_total_size=0;
                            cdb_control.cdb_write_data_addr_offset=0;   
                            cdb_control.cdb_ota_trace=0;//清除下载痕迹                
                            cdb_control.cdb_answer_execute_result=0x00;//执行成功
                            write_cdb_log(0x2000, (uint32_t)(0x0023), (uint32_t)cdb_control.cdb_payload[0], OTA_OP_CODE,  0x00);
                        }
                        else
                        {
                            cdb_control.cdb_answer_execute_result=0x10;//整包校验失败
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            write_cdb_log(0x2000, (uint32_t)(0x0023), (uint32_t)cdb_control.cdb_payload[0], OTA_OP_CODE,  0x10);
                        }
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    default:
                        cdb_control.cdb_answer_execute_result=0x02;//不支持的cmd_id
                        break;
                }
                break;
            case ST_ABNORMAL : 
//              log_at_cdb=read_flash(0x08005070);
//              flash_write_4_byte(0x08005070,log_at_cdb|0x10);
                cdb_control.cdb_ota_trace=0;//清除下载痕迹
                cdb_control.cdb_data_addr=0;
                cdb_control.cdb_total_write_size=0;
                cdb_control.cdb_total_size=0;
                cdb_control.cdb_write_data_addr_offset=0;
                cdb_control.cdb_otp_upload_data_address=0;
                cdb_control.cdb_otp_upload_data_len=0;
                cdb_control.cdb_otp_upload_data_total_len=0;
                cdb_control.cdb_cmd_chk_length=0;
                cdb_control.cdb_start_flag=0;
                cdb_control.cdb_excute_flag=0;
                cdb_control.cdb_answer_execute_status=0x40;//执行失败  2026 0703 
                cdb_answer_refresh(cdb_control.cdb_answer_execute_status,cdb_control.cdb_answer_execute_result,cdb_control.cdb_cmd_id);
                break;
            case ST_EXIT :
                cdb_control.cdb_cmd_chk_length=0;
                cdb_control.cdb_answer_execute_status=0x00;//执行成功
                cdb_control.cdb_answer_execute_result=0x00;//执行成功
                cdb_answer_refresh(cdb_control.cdb_answer_execute_status,cdb_control.cdb_answer_execute_result,cdb_control.cdb_cmd_id);
                cdb_control.cdb_start_flag=0;
                cdb_control.cdb_excute_flag=0;
                break;
        }
    }
    //cdb_control.cdb_excute_flag=0;
}
void cdb_answer_refresh(uint8_t exe_status,uint8_t exe_flag,uint16_t cmd_id)
{
//  log_at_cdb=read_flash(0x08005070);
    cdb_control.cdb_answer_cacal_buffer[0]=exe_status;
    cdb_control.cdb_answer_cacal_buffer[1]=exe_flag;
    cdb_control.cdb_answer_cacal_buffer[2]=cmd_id>>8;
    cdb_control.cdb_answer_cacal_buffer[3]=cmd_id;
    switch(cmd_id)
    {
        case 0x0010:                
        case 0x0011:
        case 0x0012:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_receive_buffer[4];
            cdb_control.cdb_answer_cacal_buffer[7]=0x00;
            cdb_control.cdb_answer_cacal_buffer[8]=0x00;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);//前1024个置0xff 
            break;
        case CDB_CMD_SET_SINGLE_ZONE:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_zone;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.cdb_zone_col;
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_zone_row;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_PWM0_DUTY:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_pwm_duty;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.cdb_pwm_high;
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_pwm_low;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_TH_CAL_K_LONG:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_th_k1;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.cdb_th_k2;
            cdb_control.cdb_answer_cacal_buffer[8]=(uint8_t)((cdb_control.cdb_th_switch >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[9]=(uint8_t)(cdb_control.cdb_th_switch & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_TH_CAL_OFFSET_LONG:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x06;
            cdb_control.cdb_answer_cacal_buffer[6]=(uint8_t)((cdb_control.cdb_th_offset1 >> 16) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)((cdb_control.cdb_th_offset1 >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=(uint8_t)(cdb_control.cdb_th_offset1 & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[9]=(uint8_t)((cdb_control.cdb_th_offset2 >> 16) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[10]=(uint8_t)((cdb_control.cdb_th_offset2 >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[11]=(uint8_t)(cdb_control.cdb_th_offset2 & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 14,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[17]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_LASER_PCH_PERIOD_SHORT:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=(uint8_t)((cdb_control.cdb_pch_short >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)(cdb_control.cdb_pch_short & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=0x00;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_LASER_PCH_PERIOD_LONG:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=(uint8_t)((cdb_control.cdb_pch_long >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)(cdb_control.cdb_pch_long & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=0x00;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_TCSPC_START_WAIT_SHORT:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x06;
            cdb_control.cdb_answer_cacal_buffer[6]=(uint8_t)(((uint16_t)cdb_control.cdb_tcspc_delta >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)((uint16_t)cdb_control.cdb_tcspc_delta & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=(uint8_t)((cdb_control.cdb_tcspc_pos_even >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[9]=(uint8_t)(cdb_control.cdb_tcspc_pos_even & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[10]=(uint8_t)((cdb_control.cdb_tcspc_pos_odd >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[11]=(uint8_t)(cdb_control.cdb_tcspc_pos_odd & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 14,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[17]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_WINDOW_WIDTH:
        case CDB_CMD_SET_COM_WINDOW_WIDTH:
        case CDB_CMD_SET_INTENSITY_RADIUS_L:
        case CDB_CMD_SET_INTENSITY_RADIUS_R:
        {
            uint8_t echo_l = cdb_control.cdb_window_width;
            uint8_t echo_s = cdb_control.cdb_window_width_s;
            if(cmd_id == CDB_CMD_SET_COM_WINDOW_WIDTH) {
                echo_l = cdb_control.cdb_com_window_width;
                echo_s = cdb_control.cdb_com_window_width_s;
            } else if(cmd_id == CDB_CMD_SET_INTENSITY_RADIUS_L) {
                echo_l = cdb_control.cdb_intensity_radius_l;
                echo_s = cdb_control.cdb_intensity_radius_l_s;
            } else if(cmd_id == CDB_CMD_SET_INTENSITY_RADIUS_R) {
                echo_l = cdb_control.cdb_intensity_radius_r;
                echo_s = cdb_control.cdb_intensity_radius_r_s;
            }
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_sa_ch;
            cdb_control.cdb_answer_cacal_buffer[7]=echo_l;
            cdb_control.cdb_answer_cacal_buffer[8]=echo_s;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        }
        case CDB_CMD_SET_PCH_LASER_GAP_SHORT:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=(uint8_t)((cdb_control.cdb_pch_laser_gap_short >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)(cdb_control.cdb_pch_laser_gap_short & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=0x00;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_PCH_WAIT_LONG:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=(uint8_t)((cdb_control.cdb_pch_wait_delay >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)(cdb_control.cdb_pch_wait_delay & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=0x00;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case CDB_CMD_SET_TOTAL_NUM_SHOT:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_shot_ch;
            cdb_control.cdb_answer_cacal_buffer[7]=(uint8_t)((cdb_control.cdb_total_long_shot >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[8]=(uint8_t)(cdb_control.cdb_total_long_shot & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[9]=(uint8_t)((cdb_control.cdb_total_short_shot >> 8) & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[10]=(uint8_t)(cdb_control.cdb_total_short_shot & 0xFFU);
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);
            break;
        case 0x0013:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x05;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_sleep_mask;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.cdb_sleep_mask_timer>>8;
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_sleep_mask_timer;
            cdb_control.cdb_answer_cacal_buffer[9]=0x00;
            cdb_control.cdb_answer_cacal_buffer[10]=0x00;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 13,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[16]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);//前1024个置0xff 
            break;
        case 0x0020:
        case 0x0021:
        case 0x0022:
        case 0x0023:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x00;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 8,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[9]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[10]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);//前1024个置0xff 
            break;
        case 0x0025:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x04;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.cdb_otp_total_lenth>>24;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.cdb_otp_total_lenth>>16;
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_otp_total_lenth>>8;
            cdb_control.cdb_answer_cacal_buffer[9]=cdb_control.cdb_otp_total_lenth>>0;
            cdb_control.cdb_answer_cacal_buffer[10]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 12,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[12]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[13]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[14]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[15]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0xff, 20);//前1024个置0xff 
            break;
        case 0x0026:
            if(exe_status != 0x00)
            {
                cdb_control.cdb_answer_cacal_buffer[4]=0x00;
                cdb_control.cdb_answer_cacal_buffer[5]=0x00;
                cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.counter>>8;
                cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.counter;
                dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 8,&cdb_control.cdb_answer_crc);
                cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_answer_crc>>24;
                cdb_control.cdb_answer_cacal_buffer[9]=cdb_control.cdb_answer_crc>>16;
                cdb_control.cdb_answer_cacal_buffer[10]=cdb_control.cdb_answer_crc>>8;
                cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.cdb_answer_crc>>0;
                memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
                memset(&cdb_control.cdb_answer_cacal_buffer[0],0xff, 20);
            }
            else
            {
                uint32_t n = cdb_control.cdb_otp_upload_data_len;
                uint32_t frame_len = 16U + n;
                dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 12U + n,&cdb_control.cdb_answer_crc);
                cdb_control.cdb_answer_cacal_buffer[12U + n]=cdb_control.cdb_answer_crc>>24;
                cdb_control.cdb_answer_cacal_buffer[13U + n]=cdb_control.cdb_answer_crc>>16;
                cdb_control.cdb_answer_cacal_buffer[14U + n]=cdb_control.cdb_answer_crc>>8;
                cdb_control.cdb_answer_cacal_buffer[15U + n]=cdb_control.cdb_answer_crc>>0;
                memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], frame_len);
                if(frame_len < 500U) {
                    memset(&cdb_control.cdb_answer_buffer[frame_len], 0, 500U - frame_len);
                }
                memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 500);
            }
            break;
        case 0x0027:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x00;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 8,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[9]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[10]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0xff, 20);//前1024个置0xff 
            break;
        case 0x0028:
            cdb_control.cdb_answer_cacal_buffer[4]=0x00;
            cdb_control.cdb_answer_cacal_buffer[5]=0x00;
            cdb_control.cdb_answer_cacal_buffer[6]=cdb_control.counter>>8;
            cdb_control.cdb_answer_cacal_buffer[7]=cdb_control.counter;
            dtof_cal_crc32(cdb_control.cdb_answer_cacal_buffer, 8,&cdb_control.cdb_answer_crc);
            cdb_control.cdb_answer_cacal_buffer[8]=cdb_control.cdb_answer_crc>>24;
            cdb_control.cdb_answer_cacal_buffer[9]=cdb_control.cdb_answer_crc>>16;
            cdb_control.cdb_answer_cacal_buffer[10]=cdb_control.cdb_answer_crc>>8;
            cdb_control.cdb_answer_cacal_buffer[11]=cdb_control.cdb_answer_crc>>0;
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0xff, 20);//前1024个置0xff 
            break;
        default:
            break;
    }
//              flash_write_4_byte(0x08005070,log_at_cdb|0x80);                                                 
}
/*************************************/
/* 2026 0701 cdb状态机中crc 校验函数 */
/* 校验失败：进入ST_ABNORMAL状态     */
/* 校验成功：进入ST_CMD_ANALYSIS状态 */
/*************************************/
void crc_verify_in_cdb_machine(void)
{
	    if(cdb_control.cdb_cmd_chk_length<4)
			{
				 cdb_control.cdb_answer_execute_result=0x04;//CRC校验失败
         cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
			}
			cdb_control.cdb_chkcode=(cdb_control.cdb_receive_buffer[cdb_control.cdb_cmd_chk_length-4]<<24) +
                    (cdb_control.cdb_receive_buffer[cdb_control.cdb_cmd_chk_length-3]<<16) +
                    (cdb_control.cdb_receive_buffer[cdb_control.cdb_cmd_chk_length-2]<<8) +
                    (cdb_control.cdb_receive_buffer[cdb_control.cdb_cmd_chk_length-1]); //获取收到crc校验码
			uint32_t compare_for_crc=0;//2026 0701 
			dtof_cal_crc32(cdb_control.cdb_receive_buffer, (cdb_control.cdb_cmd_chk_length-4),&compare_for_crc);
			if(compare_for_crc==cdb_control.cdb_chkcode)
			{
					cdb_control.cdb_data_handle_state_machine=ST_CMD_ANALYSIS;
			}
			else
			{
					cdb_control.cdb_answer_execute_result=0x04;//CRC校验失败
          cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
			}
			
}