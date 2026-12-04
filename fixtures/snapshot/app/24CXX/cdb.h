#ifndef CDB_H
#define CDB_H

#include "gd32a50x.h"
/* 0x00 上电后寄存器默认值 / 命令执行成功 */
#define CDB_OK                               0x00U //上电后寄存器默认值 或者命令执行结束后在命令执行成功。

/* 分区点亮：载荷 1 字节 0~96（0=退出单区/全扫描，1~96=单区），调 SA100 0x013C */
#define CDB_CMD_SET_SINGLE_ZONE              0x0014U
/* 负压 PWM：载荷 1 字节占空比 1~99%，调 SA100 CMD_SET_PWM0_DUTY(0x013B) */
#define CDB_CMD_SET_PWM0_DUTY                0x0015U
/* 长模式 K1/K2/Switch：载荷 4 字节 k1、k2、switch 大端（0~4095 bin）；亦兼容旧 2 字节（switch 沿用镜像） */
#define CDB_CMD_SET_TH_CAL_K_LONG            0x0016U
/* 长模式 Offset1/2：载荷 6 字节各 3B 大端（低 22bit），调 SA100 0x0120 */
#define CDB_CMD_SET_TH_CAL_OFFSET_LONG       0x0017U
/* 短距激光 PCH：载荷 2 字节大端 0~160（亦兼容 1 字节），调 SA100 0x0146 */
#define CDB_CMD_SET_LASER_PCH_PERIOD_SHORT   0x0018U
/* 短距采样窗起点平移：载荷 2 字节 int16 大端（单位 ns，正=向后，0=仅查询），调 SA100 0x014A */
#define CDB_CMD_SET_TCSPC_START_WAIT_SHORT   0x0019U
/* peak 搜索窗宽：调 SA100 0x014B；载荷 3B [ch][long][short]（0~63）
 * 兼容 2B [ch][val]→long=short=val；1B [val]→ch=0(广播) long=short=val。ch:0=全通道,1~7=单通道 */
#define CDB_CMD_SET_WINDOW_WIDTH             0x001AU
/* CoM 计算窗宽：载荷同 0x001A，调 SA100 0x014C */
#define CDB_CMD_SET_COM_WINDOW_WIDTH         0x001BU
/* 强度窗左半径：载荷同 0x001A（半径 0~31），调 SA100 0x014D */
#define CDB_CMD_SET_INTENSITY_RADIUS_L       0x001CU
/* 强度窗右半径：载荷同 0x001C，调 SA100 0x014E */
#define CDB_CMD_SET_INTENSITY_RADIUS_R       0x001DU
/* 短距 PCH→Laser 间隔：载荷 2B 大端 10~350 ns，调 SA100 0x0150 */
#define CDB_CMD_SET_PCH_LASER_GAP_SHORT      0x001EU
/* 打光次数：载荷 5B [ch][long 大端][short 大端]，亦兼容 4B 无 ch；调 SA100 0x010C */
#define CDB_CMD_SET_TOTAL_NUM_SHOT           0x001FU
/* 长距激光 PCH：载荷 2 字节大端 0~512（亦兼容 1 字节），调 SA100 0x0144；0=长距灭光 */
#define CDB_CMD_SET_LASER_PCH_PERIOD_LONG    0x0029U
/* 长距交错间隔：载荷 2B 大端 G=pch 下降沿到对侧出光 123~359 ns（表内默认 250）。
 * 内部连发两帧 SA100 0x0151（laser0/laser1），都成功才回 OK。pch 脉宽固定 250。 */
#define CDB_CMD_SET_PCH_WAIT_LONG            0x002AU


#define CDB_ERR_UNSPECIFIED                  0x01U //未明确的执行错误 
#define CDB_ERR_UNKNOWN_MSG_ID               0x02U //未知的消息ID，不支持
#define CDB_ERR_APP_NOT_READY                0x03U //当前应用未就绪，无法执行消息请求 
#define CDB_ERR_PAYLOAD_INVALID              0x04U //请求消息中载荷错误，参数不支持或超出范围 
#define CDB_ERR_TIMEOUT                      0x05U //请求消息执行超时 


#define CDB_ERR_GENERAL_REJECT               0x10U //通用错误状态，此ID表示模组拒绝执行命令。 
																										// 仅在本文件定义的所有其他错误码均不满足实现需求时，使用该状态码。
#define CDB_ERR_SERVICE_NOT_SUPPORTED        0x11U //服务不支持，表示因TOF模组不支持所请求服务，将不会执行所请求的动作。适用于未知命令标识符、TOF模组不支持的标识符。
#define CDB_ERR_SUBFUNCTION_NOT_SUPPORTED    0x12U //不受支持的子功能；表示因TOF模组不支持请求消息的服务规定参数，因此将不会执行
																										//所请求的动作。  当命令消息中包含的子功能码未知或者不支持时使用该状态码。
#define CDB_ERR_INVALID_FORMAT_LENGTH        0x13U  //消息长度不正确或格式无效 ,表示请求消息的长度不符合指定服务的规定长度，或参数格式不符合指定服务的规定格式，将不会执行所请求的动作。

#define CDB_ERR_RESPONSE_TOO_LONG            0x14U  //响应过长 ,表示模组依据请求消息内容、即将生成的响应消息超出了可用的最大字节数；


#define CDB_ERR_CONDITIONS_NOT_CORRECT       0x22U //条件不正确 表示因未满足TOF模组的前提条件，将不会执行所请求的动作 
#define CDB_ERR_REQUEST_SEQUENCE_ERROR       0x24U //请求序列错误 表示因为TOF模组期望客户端发送一组序列的请求，所以不会执行所请求的动作。 对于需要一组操作、且顺序敏感的场景使用该状态吗。 比如： 在使用下载数据命令前，应该先 请求下载。
#define CDB_ERR_REQUEST_BLOCKED_BY_FAULT     0x26U //故障阻碍请求动作的命令 表示因TOF模组发生了故障，且该故障情况阻碍模组执行请求的命令，将不会执行所请求的行动。


#define CDB_ERR_REQUEST_OUT_OF_RANGE         0x31U //请求超过限值 表示因TOF模组检测到请求消息中包含超出许可范围(如：请求消息参数值值为111，超出定义的最大值为100)、当前状态下不支持参数值。 
#define CDB_ERR_SECURITY_ACCESS_DENIED       0x33U //安全访问被拒绝 表示因客户端未满足TOF模组安全策略，将不会执行所请求的动作。
#define CDB_ERR_INVALID_KEY                  0x35U //无效密钥 表示因客户端发送的密匙与TOF模组内存中密匙不匹配，所以TOF模组尚未获准进行安全访问。
#define CDB_ERR_EXCEED_ATTEMPTS              0x36U //超出最大尝试次数 表示因客户端尝试进行安全访问的失败次数超出TOF模组安全策略允许的最大次数，不会执行所请求的动作。 
#define CDB_ERR_REQUIRED_TIME_NOT_ELAPSED    0x37U //超出最大尝试次数 表示因客户端尝试进行安全访问的失败次数超出TOF模组安全策略允许的最大次数，不会执行所请求的动作。 
#define CDB_ERR_UPLOAD_DOWNLOAD_NOT_ACCEPTED 0x70U //不接受上传下载 表示因发生了一些故障状况，所以无法将数据上传至TOF模组/从TOF模组下载数据。 
#define CDB_ERR_TRANSFER_DATA_SUSPENDED      0x71U //传输数据暂停 表示因发生故障，数据传输操作暂停。应中止活动的 下载/上传传输数据序列。原因可能包括：检测到数据不是模组自身内容等。 
#define CDB_ERR_GENERAL_PROGRAMMING_FAILURE  0x72U //一般编程故障 表示TOF模组检测到在清除或编程永久性存储器中的储存单元时发生了错误。
#define CDB_ERR_REQUEST_RECEIVED_RESPONSE_PENDING 0x78U //请求正确接收，响应暂停 表示虽然已正确接收响应消息，且响应消息中的所有参数均有效，但要执行的动作尚未完成，且TOF模组未准备好接收另一个请求。 
#define CDB_ERR_SUBFUNCTION_NOT_SUPPORTED_IN_SESSION 0x7EU //表示因TOF模组不支持当前会话/工作状态下所请求的子功能，不会执行所请求的动作。
#define CDB_ERR_SERVICE_NOT_SUPPORTED_IN_SESSION 0x7FU  //在当前工作模式下不支持该服务
struct _CDB_CONTROL
	{	
		uint8_t cdb_receive_buffer[600];
		uint8_t cdb_answer_buffer[500];
    uint8_t cdb_excute_flag;//cdb信息接收完毕，开支执行解析的标志
		uint8_t cdb_start_flag;//IIC接收完毕，判断是否是CDB指令
		uint16_t cdb_cmd_id;
		uint16_t cdb_cmd_length;
		uint8_t  cdb_payload[600];
		uint16_t cdb_cmd_counter;
		uint32_t cdb_chkcode;
		uint16_t cdb_cmd_chk_length;//IIC中实际接收的长度，用于校验指令
		uint8_t cdb_handleing_flag;//crc处理中标志，中间将不响应下一条请求
		uint8_t cdb_data_handle_state_machine;//状态处理状态机器所处状态，
		uint16_t cdb_high_offset;//将地址索引从256扩充到512,填充索引
	  uint16_t cdb_read_high_offset;//读的时候索引值偏移
		uint16_t cdb_receive_offset;//将地址索引从256扩充到512,填充索引
		uint16_t cdb_bag_count;//接收的包数
		uint8_t cdb_sleep_mask;//休眠屏蔽位
		uint32_t cdb_sleep_mask_timer;//休眠屏蔽持续时间（ms）
		uint32_t cdb_total_write_size;//写的数据大小
		uint32_t cdb_total_size;//要接收的数据大小
		uint32_t cdb_data_addr;//接收数据内容的相对逻辑地址
		uint16_t cdb_move_pointer;//把载荷中的数据搬移到写buffer中的指针
		uint8_t  cdb_write_buffer[1800] __attribute__((aligned(8)));/* 供 fmc_fast_program 按 uint64 读取 */
		uint32_t cdb_write_data_addr_offset;//计算写相对与起始地址的偏移量
		uint16_t cdb_wirte_error;
		uint16_t cdb_wirte_succ;
		uint32_t cdb_answer_crc;//用于承接answer的crc校验
		uint8_t cdb_answer_cacal_buffer[500];//响应消息计算缓冲
		uint8_t cdb_answer_execute_status;//刷新执行状态
		uint8_t cdb_answer_execute_result;//刷新执行结果
		uint32_t cdb_otp_total_lenth;//otp上传的长度
		uint32_t cdb_otp_upload_data_address;//otp上传的逻辑地址
		uint32_t cdb_otp_upload_data_len;//otp单次上传的长度
		uint32_t cdb_otp_upload_data_total_len;//otp已上传的总长度
		uint32_t cdb_ota_target_addr;//专用于app 中判断升级OTP数据还是boot-ex
		uint8_t cdb_ota_trace;//升级痕迹判断，不发开始下载指令禁止写，跳转失败也禁止写
		uint8_t answer_counter;//应答counter
		uint8_t targei_id[2];
		uint16_t counter;
		uint8_t upload_data_from_flash_or_e2p;//目标日志从哪里获取，0 ：不获取，1：从flash读取，2：从e2p中读取
		uint32_t upload_data_base_addr;//上传时拿数据的物理基地址
		uint8_t cdb_zone;      /* 0x0014 分区号 0~96（0=退出单区） */
		uint8_t cdb_zone_col;  /* 0x013C 应答列 */
		uint8_t cdb_zone_row;  /* 0x013C 应答行 */
		uint8_t cdb_pwm_duty;  /* 0x0015 占空比 1~99（0x013B 回显） */
		uint8_t cdb_pwm_high;  /* 0x013B 应答 HIGH 计数 */
		uint8_t cdb_pwm_low;   /* 0x013B 应答 LOW 计数 */
		uint8_t cdb_th_k1;     /* 0x0016 K1 0~63 */
		uint8_t cdb_th_k2;     /* 0x0016 K2 0~63 */
		uint16_t cdb_th_switch; /* 0x0016 近远切换 bin 0~4095 */
		uint32_t cdb_th_offset1; /* 0x0017 Offset1 低 22bit */
		uint32_t cdb_th_offset2; /* 0x0017 Offset2 低 22bit */
		uint16_t cdb_pch_short;  /* 0x0018 短距 PCH 0~160（0x0146 回显） */
		uint16_t cdb_pch_long;   /* 0x0029 长距 PCH 0~512（0x0144 回显） */
		int16_t  cdb_tcspc_delta; /* 0x0019 短距窗偏移 ns（0x014A 回显） */
		uint16_t cdb_tcspc_pos_even; /* 0x0019 偶通道窗起点 */
		uint16_t cdb_tcspc_pos_odd;  /* 0x0019 奇通道窗起点 */
		uint8_t  cdb_sa_ch;          /* 0x001A~0x001D：0=全通道，1~7=单通道 */
		uint8_t  cdb_window_width;   /* 0x001A long → 0x014B */
		uint8_t  cdb_window_width_s; /* 0x001A short */
		uint8_t  cdb_com_window_width; /* 0x001B long → 0x014C */
		uint8_t  cdb_com_window_width_s;
		uint8_t  cdb_intensity_radius_l; /* 0x001C long → 0x014D */
		uint8_t  cdb_intensity_radius_l_s;
		uint8_t  cdb_intensity_radius_r; /* 0x001D long → 0x014E */
		uint8_t  cdb_intensity_radius_r_s;
		uint16_t cdb_pch_laser_gap_short; /* 0x001E → 0x0150，10~350 ns */
		uint16_t cdb_pch_wait_delay;      /* 0x002A → 0x0151，对侧间隔 123~359 ns */
		uint8_t  cdb_shot_ch;            /* 0x001F → 0x010C 通道 0~7 */
		uint16_t cdb_total_long_shot;    /* 0x001F 长距/正式 shot 0~8191 */
		uint16_t cdb_total_short_shot;   /* 0x001F 短距/预 shot 0~8191 */
	};
extern struct _CDB_CONTROL cdb_control; 
void cdb_excute(void);
void cdb_answer_refresh(uint8_t exe_status,uint8_t exe_flag,uint16_t cmd_id);
uint32_t dtof_cal_crc32(const uint8_t *data, uint32_t length, uint32_t *crc_value);
/* 对 Flash 区做与 dtof_cal_crc32 相同算法的整包 CRC（分块读，不占大缓冲） */
uint32_t dtof_cal_crc32_flash(uint32_t addr, uint32_t length, uint32_t *crc_value);
#define CDB_SUCCESS 1 //用于CDB相关子函数的返回值 成功
#define CDB_FAIL 0    //用于CDB相关子函数的返回值 失败
void crc_verify_in_cdb_machine(void);
#endif /* I2C_H */