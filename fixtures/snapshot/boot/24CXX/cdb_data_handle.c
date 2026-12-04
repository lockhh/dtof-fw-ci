#include "cdb.h"
#include "bootloader.h"
#include <string.h>
#include "systick.h"
#define SOFT_VERSION                    (*(volatile uint32_t *)0x0800580C)//决定跳转指令往哪边跳
#define DATAFLASH_ENABLE_FLAG_ADDR      (*(volatile uint32_t *)0x40022068)//选项字节1的基地址，用于判断dataflash是否使能
struct _CDB_CONTROL cdb_control={0}; 
typedef enum {
    ST_CRC_VERIFY = 0,
    ST_CMD_ANALYSIS,
    ST_CMD_EXECUTE,
    ST_ABNORMAL,
    ST_EXIT,
} STATE_CDB;
void cdb_excute(void)
{
    cdb_control.cdb_data_handle_state_machine=ST_CRC_VERIFY;//确保状态机从第一个状态开始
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
                    //case 0xfa04://boot执行指令
                    //    cdb_control.cdb_data_addr_start=(cdb_control.cdb_payload[0]<<24)+(cdb_control.cdb_payload[1]<<16)+
                    //    (cdb_control.cdb_payload[2]<<8)+(cdb_control.cdb_payload[3]<<0);//确定刷写地址
                    //    if((cdb_control.cdb_data_addr_start<=0x08005000)||(cdb_control.cdb_data_addr_start>=0x08028000))
                    //    {
                    //         cdb_control.cdb_answer_execute_result=0x13;//地址超限                               
                    //         cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                    //    }
                    //    st.ota_ok=OTA_NO_OK;
                    //    cdb_control.cdb_ota_trace |= 0x01; //添加截停痕迹
                    //    break;
                    case 0x0010://软件跳转
                        //app内实现
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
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
                        if(cdb_control.cdb_sleep_mask_timer<0)
                        {
                            cdb_control.cdb_sleep_mask_timer=0;
                        }
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0013://休眠屏蔽状态查询
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0011://ECU复位
                        if(cdb_control.cdb_payload[0]==0x01)
                        {
                            i2c_disable(I2C1);
                            i2c_address_disable(I2C1);
                            rcu_deinit();
                            __set_FAULTMASK(1);  // 关闭所有中断（包括NMI）
                            __DSB();
                            __ISB();
                            NVIC_SystemReset();
                        }
                        else
                        {
                            cdb_control.cdb_answer_execute_result=0x88;//ECU 复位执行失败
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0020://启动下载消息
                        st.ota_ok=OTA_NO_OK;
                        cdb_control.cdb_data_addr=0;
                        cdb_control.cdb_total_write_size=0;
                        cdb_control.cdb_move_pointer=0; 
                        cdb_control.cdb_total_size=0;
                        cdb_control.cdb_write_data_addr_offset=0;
                        cdb_control.ota_head_verify_flag=1;//开启包头校验
                        cdb_control.ota_head_verify_result=0;//包头校验结果
                        cdb_control.cdb_total_size= (cdb_control.cdb_payload[0]<<24)+(cdb_control.cdb_payload[1]<<16)+
                                                    (cdb_control.cdb_payload[2]<<8)+(cdb_control.cdb_payload[3]<<0);//要接收的总数据量
                        if(cdb_control.cdb_total_size>=0x3A000)//如果大于232k报错，不同的位置不一样
                        {
                        cdb_control.cdb_answer_execute_result=0x89;//升级包过大
                        cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        cdb_control.cdb_ota_trace |= 0x01; //添加开始痕迹
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0021://下载数据
                        if ((!(cdb_control.cdb_ota_trace & 0x01))&&(cdb_control.ota_head_verify_flag==0))//不发送开始指令不允许写
                        {
                        cdb_control.cdb_answer_execute_result=0x85;//升级流程异常
                        cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }
                        cdb_control.cdb_data_addr=  (cdb_control.cdb_payload[0]<<24)+(cdb_control.cdb_payload[1]<<16)+
                                                    (cdb_control.cdb_payload[2]<<8)+(cdb_control.cdb_payload[3]<<0);//要接收的总数据量
                        for(int i =0;i<(cdb_control.cdb_cmd_length-4);i++)
                        {
                            cdb_control.cdb_write_buffer[cdb_control.cdb_move_pointer]=cdb_control.cdb_payload[i+4];
                            cdb_control.cdb_move_pointer++;
                        }
                        if(cdb_control.cdb_move_pointer>=1024)//指针溢出时开始写
                        {
                            /*一级包头校验*/
                            if(cdb_control.ota_head_verify_flag==1)//接收第1K的位置为包头0x08005800~0x08005bff
                            {
                                if(ota_head_verify()==1)
                                {
                                    /* 校验成功*/
                                    cdb_control.ota_head_verify_flag=2;//准备进行第二步校验
                                    memcpy(&cdb_control.ota_head_buffer[0], &cdb_control.cdb_write_buffer[0], 1024);//更新包头信息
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
                                else/* 校验失败*/
                                {
                                    cdb_control.ota_head_verify_flag=0;
                                    cdb_control.cdb_answer_execute_result=0x90;//包头信息校验失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                            }
                            /*二级包头校验*/
                            if(cdb_control.ota_head_verify_flag==2)//写的第1K
                            {           
                                if(dtof_cal_crc32(&cdb_control.cdb_write_buffer[0], 1024,&cdb_control.ota_write_fisrt_1k_crc)==0)
                                {
                                    cdb_control.ota_head_verify_flag=0;
                                    cdb_control.cdb_answer_execute_result=0x86;//包体与包体匹配校验失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                                else
                                {
                                    /* 校验成功*/
                                    cdb_control.ota_head_verify_flag=3;//通过第二步校验
                                }
                                
                            }
                            /*开始写*/
                            if(program_flash_1k(cdb_control.ota_write_start_addr+cdb_control.cdb_write_data_addr_offset-0x400,cdb_control.cdb_write_buffer)==FMC_READY)//减去0x400:除去包头的偏移
                            {
                                cdb_control.cdb_write_data_addr_offset+=1024;//增加偏移
                                cdb_control.cdb_total_write_size+=1024;//写成功的数据量之和，用于整包校验
                                memset(&cdb_control.cdb_write_buffer[0],0xff, 1024);//前1024个置0xff 
                                memcpy(&cdb_control.cdb_write_buffer[0], &cdb_control.cdb_write_buffer[1024], cdb_control.cdb_move_pointer-1024);
                                cdb_control.cdb_move_pointer=cdb_control.cdb_move_pointer-1024;     
                                cdb_control.cdb_wirte_succ++;
                        //      cdb_control.cdb_answer_execute_result=0x00;
                        //      cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        //      break;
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
                            if(program_flash_1k(cdb_control.ota_write_start_addr+cdb_control.cdb_write_data_addr_offset-0x400,cdb_control.cdb_write_buffer)==FMC_READY)
                            {
                                cdb_control.cdb_total_write_size+=cdb_control.cdb_move_pointer;//到这基本上写完了，下面如果接收下载完成进行整包校验
                                memset(&cdb_control.cdb_write_buffer[0],0xff, 1024); 
                                cdb_control.cdb_move_pointer=0; //这个清零很关键，要是不清零，后面继续来包了，无法检验；   
                                cdb_control.cdb_wirte_succ++;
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
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0022://下载终止
                        cdb_control.cdb_ota_trace=0;//清除下载痕迹
                        cdb_control.cdb_data_addr=0;
                        cdb_control.cdb_total_write_size=0;
                        cdb_control.cdb_move_pointer=0;
                        cdb_control.cdb_total_size=0;
                        cdb_control.cdb_write_data_addr_offset=0;//写的偏移地址清零
                        memset(&cdb_control.cdb_write_buffer[0],0xff, 1800); 
                        memset(&cdb_control.cdb_payload[0],0xff, 600);//在整包校验失败的时候会下发，后面加是否回退 
                        cdb_control.cdb_answer_execute_result=0x00;//执行成功
                        cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                        break;
                    case 0x0023://下载完成
                        if(((cdb_control.cdb_total_size==cdb_control.cdb_total_write_size)&&(cdb_control.cdb_move_pointer==0))&&(cdb_control.cdb_wirte_error==0))//写的数据量等于总数据量，且后续不会继续来包
                        {
                            //整包校验成功    
                            //st.ota_ok=OTA_OK; //2026 0416 不用booT自己跳，mdc会发送复位指令
                            cdb_control.cdb_ota_trace=0;//清除下载痕迹
                            //  I2C_BOOT_JumpToApplication(0x08006000); 
                            cdb_control.cdb_data_addr=0;
                            cdb_control.cdb_total_write_size=0;
                            cdb_control.cdb_total_size=0;
                            cdb_control.cdb_write_data_addr_offset=0;   
                            if(cdb_control.ota_write_start_addr==0x08006000)//只有在升级商用app时才更新包头
                            {
                                if(program_flash_1k(0x08005800,cdb_control.ota_head_buffer)==FMC_READY)     //更新包头              
                                {
                                    
                                }
                                else/* 校验失败*/
                                {
                                    cdb_control.ota_head_verify_flag=0;
                                    cdb_control.cdb_answer_execute_result=0x84;//包头更新失败
                                    cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                    break;
                                }
                            }
                            delay_1ms(5);   
                            if(flash_write_4_byte(0x08005400,cdb_control.app_start_addr)==0)//实现动态修改app起始地址
                            {
                                cdb_control.cdb_answer_execute_result=0x87;//跳转切换失败
                                cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                                break;
                            }
                            //如果在这里替备份区执行升级，加上防止下次升级失败备份去不出流
                            if(read_flash(0x08005420)==0x0f0f0f0f)
                            {
                                flash_write_4_byte(0x08005420,0xffffffff);//保证下次备份区上电能正常初始化
                            }
                            
                            //  if(read_flash(0x08005400)==cdb_control.app_start_addr)
                            //  {       
                            //                          
                            //      cdb_control.cdb_answer_execute_result=0x00;//执行成功
                            //      cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                            //      break;
                            //  }
                            //  else
                            //  {
                            //      cdb_control.cdb_answer_execute_result=0x87;//跳转切换失败
                            //      cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            //      break;
                            //  }
                            cdb_control.cdb_answer_execute_result=0x00;//执行成功
                            cdb_control.cdb_data_handle_state_machine=ST_EXIT;
                            break;
                        }
                        else
                        {
                            cdb_control.cdb_answer_execute_result=0x10;//整包校验失败
                            cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                            break;
                        }   
                    default:
                        cdb_control.cdb_answer_execute_result=0x02;//不支持的cmd_id
                        cdb_control.cdb_data_handle_state_machine=ST_ABNORMAL;
                        break;
                }
                break;
            case ST_ABNORMAL : 
                cdb_control.cdb_ota_trace=0;//清除下载痕迹
                cdb_control.cdb_data_addr=0;
                cdb_control.cdb_total_write_size=0;
                cdb_control.cdb_total_size=0;
                cdb_control.cdb_write_data_addr_offset=0;
                cdb_control.cdb_answer_execute_status=0x40;//执行失败
                cdb_answer_refresh(cdb_control.cdb_answer_execute_status,cdb_control.cdb_answer_execute_result,cdb_control.cdb_cmd_id);
                cdb_control.cdb_cmd_chk_length=0;
                cdb_control.cdb_start_flag=0;
                cdb_control.cdb_excute_flag=0;
                break;
            case ST_EXIT :
                cdb_control.cdb_cmd_chk_length=0;               
                cdb_control.cdb_answer_execute_status=0x00;//执行成功
                cdb_control.cdb_answer_execute_result=0x00;//执行成功
                cdb_answer_refresh(cdb_control.cdb_answer_execute_status,cdb_control.cdb_answer_execute_result,cdb_control.cdb_cmd_id);
                cdb_control.cdb_start_flag=0;
                cdb_control.cdb_excute_flag=0;
                break;
            default:
                break;
        }
    }
    //cdb_control.cdb_excute_flag=0;
}
void cdb_answer_refresh(uint8_t exe_status,uint8_t exe_flag,uint16_t cmd_id)
{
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
            __disable_irq();
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            __enable_irq();
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);//前1024个置0xff 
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
            __disable_irq();
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            __enable_irq();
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
            __disable_irq();
            memcpy(&cdb_control.cdb_answer_buffer[0], &cdb_control.cdb_answer_cacal_buffer[0], 20);
            __enable_irq();
            memset(&cdb_control.cdb_answer_cacal_buffer[0],0, 20);//前1024个置0xff 
            break;
        default:
              
            break;
    }
}
///*        包头宏定义   */
//#define OTA_Access_Key  //OTA授权码
//#define Valid_Header_Content_Length  //有效包头内容长度
//#define OTA_Flash_Start_Address  //OTA刷写起始地址
//#define OTA_Package_Version  //OTA包的版本号
//#define OTA_Package_Build_Date  //OTA包制作日期
//#define OTA_Package_Build_Time  //OTA包制作时间
//#define OTA_Upgrade_Package_Size  //OTA升级包尺寸
//#define OTA_Package_Signature_Type  //OTA包签名的类型
//#define Secure_Boot_Digital_Signature  //安全启动数字签名
//#define Background_Upgrade_Backup_Enable  //后台升级/备份功能开关
//#define Backup_Source_Start_Address  //备份源起始地址
//#define Backup_Size  //备份尺寸
//#define Backup_Destination_Start_Address  //备份目标起始地址
uint8_t ota_head_verify(void)
{
    uint32_t crc_of_ota_head=   (cdb_control.cdb_write_buffer[0x3ff]<<24)+(cdb_control.cdb_write_buffer[0x3fe]<<16)+
                                (cdb_control.cdb_write_buffer[0x3fd]<<8)+(cdb_control.cdb_write_buffer[0x3fc]<<0);//flash刷写的起始地址
    if(dtof_cal_crc32(&cdb_control.cdb_write_buffer[0], 1020,&crc_of_ota_head )==0)//包头信息准确度校验
    {
        if(DATAFLASH_ENABLE_FLAG_ADDR==0xffff8f00)//若dataflash已经使能
        {
            flash_write_4_byte(0x08005400,0x08006000);//包头校验失败
        }
        return 0;
    }

    uint32_t receive_ota_access_key=(cdb_control.cdb_write_buffer[0x03]<<24)+(cdb_control.cdb_write_buffer[0x02]<<16)+
                                    (cdb_control.cdb_write_buffer[0x01]<<8)+(cdb_control.cdb_write_buffer[0x00]<<0);//授权码校验
    uint32_t receive_ota_package_soft_version=  (cdb_control.cdb_write_buffer[0x0f]<<24)+(cdb_control.cdb_write_buffer[0x0e]<<16)+
                                                (cdb_control.cdb_write_buffer[0x0d]<<8)+(cdb_control.cdb_write_buffer[0x0c]<<0);//固件版本校验
    uint32_t receive_ota_package_hard_version=  (cdb_control.cdb_write_buffer[0x5b]<<24)+(cdb_control.cdb_write_buffer[0x5a]<<16)+
                                                (cdb_control.cdb_write_buffer[0x59]<<8)+(cdb_control.cdb_write_buffer[0x58]<<0);//硬件版本校验
    cdb_control.ota_write_fisrt_1k_crc= (cdb_control.cdb_write_buffer[0x57]<<24)+(cdb_control.cdb_write_buffer[0x56]<<16)+
                                        (cdb_control.cdb_write_buffer[0x55]<<8)+(cdb_control.cdb_write_buffer[0x54]<<0);//第1K写入之前校验
    cdb_control.ota_write_start_addr=   (cdb_control.cdb_write_buffer[0x0b]<<24)+(cdb_control.cdb_write_buffer[0x0a]<<16)+
                                        (cdb_control.cdb_write_buffer[0x09]<<8)+(cdb_control.cdb_write_buffer[0x08]<<0);//flash刷写的起始地址
    cdb_control.app_start_addr= (cdb_control.cdb_write_buffer[0x5f]<<24)+(cdb_control.cdb_write_buffer[0x5e]<<16)+
                                (cdb_control.cdb_write_buffer[0x5d]<<8)+(cdb_control.cdb_write_buffer[0x5c]<<0);//flash刷写的起始地址
    cdb_control.boot_ex_start_addr= (cdb_control.cdb_write_buffer[0x63]<<24)+(cdb_control.cdb_write_buffer[0x62]<<16)+
                                    (cdb_control.cdb_write_buffer[0x61]<<8)+(cdb_control.cdb_write_buffer[0x60]<<0);//flash刷写的起始地址
    /* 授权码校验*/  
    if(receive_ota_access_key!=0x57584d54)
    {
        if(DATAFLASH_ENABLE_FLAG_ADDR==0xffff8f00)//若dataflash已经使能
        {
            flash_write_4_byte(0x08005400,0x08006000);//包头校验失败
        }
        return 0;
    }
    if(cdb_control.ota_write_start_addr==0x08000000)//防止自身刷自己
    {
        if(DATAFLASH_ENABLE_FLAG_ADDR==0xffff8f00)//若dataflash已经使能
        {
            flash_write_4_byte(0x08005400,0x08006000);//包头校验失败
        }
        return 0;
    }
    /* 商用版本的校验,后续基于0x01 0x0a 的商用版本 */
    if(((receive_ota_package_soft_version < 0x010a)||(SOFT_VERSION <  0x010a))&&(cdb_control.ota_write_start_addr==0x08006000))
    {
        if(DATAFLASH_ENABLE_FLAG_ADDR==0xffff8f00)//若dataflash已经使能
        {
            flash_write_4_byte(0x08005400,0x08006000);//包头校验失败
        }
        return 0;
    }
    return 1;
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
        return;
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
    return; 
}