#include "i2c.h"
#include <stdio.h>

#include "bootloader.h"
#include "bl24c256.h"
#include "cdb.h"
volatile uint8_t *i2c_txbuffer;
volatile uint8_t *i2c_rxbuffer;
volatile ErrStatus status;
struct _IIC_CONTROL iic_control={0};

uint8_t count =0;
uint8_t stop=0;
uint8_t rxbuffer[256]={0};
//volatile ErrStatus state = ERROR;
/*!
    \brief      configure the GPIO ports
    \param[in]  none
    \param[out] none
    \retval     none
*/
struct _IIC1_REGISTER_MAP iic1_register_map= 
{
    .base_message_register_map=
    {
        // 高八位0x00,低八位为索引值
        //value+寄存器起始地址   
        0x00, 0x04,//0x00:接口协议版本,长度：2
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,//预留
        0x00, 0x00, 0x00, 0x00,//0x08,保留
        0x00, 0x00, 0x00, 0x00,//0x0C,保留
        0x48, 0x55, 0x41, 0x57, 0x45, 0x49, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,//0x10:厂商名称：HUAWEI
        0x54, 0x4D, 0x20, 0x58, 0x58, 0x31, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,//0x20:模组型号：16个ascii码 (暂用 TM XX1)
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,//0x30:保留
        0x10, 0x00,//0x40:模组硬件版本号,长度：2  // PA8=0x10, PA9=0x01；八通道=0x10
        //FLASH_U8(0x08005050),FLASH_U8(0x08005051),FLASH_U8(0x08005052),FLASH_U8(0x08005053),
        0x32, 0x30, 0x32, 0x35, 0x31, 0x32, 0x31, 0x30, //0x42: 模组生产日期，长度8
        0x00, 0x00,0x00,0x00,0x00,0x00,//0x4a,保留
        0x01, 0x3C,//0x50:模组bootloader版本号,长度：2, //暂用1.60
        0x00, 0x03,//0x52:模组软件版本号,长度：2        //暂用1.05
        0x01,//0x54:模组制造版本标志,长度：1
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0x55 保留
        0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,//0x60:模组序列号：20个ascii码
        0x20, 0x20, 0x20, 0x20, 
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,//0x74 保留
        0x37, 0x30, 0x32, 0x30, 0x30, 0x31, 0x32, 0x38, 0x30, 0x41, 0x41, 0x2D, 0x31, 0x00, 0x00, 0x00, //0x80:车厂定义的模组型号，长度：16 ASCII NUT(0h)填补 //奇瑞 702001280AA-S1
        0x30, 0x2E, 0x30, 0x2E, 0x31, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0x90:车厂定义的硬件版本号，长度：16 ASCII NUT(0h)填补
        0x30, 0x30, 0x2E, 0x30, 0x30, 0x2E, 0x30, 0x33, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0xa0:车厂定义的app软件版本号，长度：32 ASCII NUT(0h)填补
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0xc0:车厂定义的bootloader软件版本号，长度：32 ASCII NUT(0h)填补
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //0xe0:车厂定义的SN号，长度：32 ASCII NUT(0h)填补
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 
    },
//  .control_register_map=
//  {
//      高八位0x80,低八位为索引值
//      value+寄存器起始地址   
//      0x00,//0x00: 打流开关，长度为1
//      0x00,//0x01: 数据输出模式选择：0x00代表Range模式，0x01代表echo模式，0x10代表RawData模式
//      0x00,0x00,0x00,0x00,0x00,0x00, //0x02: 保留，长度6
//      0x00,0x00,//0x08:Fsycn延时设置接口:Fsync信号触发到DTOF模组打流间额外增加的延时时间。0~800ms/0.1ms,长度2
//      0x00,//0x0a：Fsycn工作模式选择，0x00：从模式10Hz,0x01：从模式5Hz,0x10：主模式不同步,
//      0x12,//0x0b: 设置帧数据EBD数据类型ID，支持：0x12、0x2A、0x31~0x37；
//      0x00,0x00,//0x0c: 刻痕寄存器可选使用，用于识别配置丢失、运行异常的常规机制。默认值0。
//      0x00,//0x0e:bank关闭控制位,RO,域控只有读的权力，bit0~11:bank1~12,0x00代表该bank正常使用，0x01代表该bank关闭
//      0x00,0x00,0x00,0x00,//0x10,实时时间同步，该寄存器值为1970.1.1起秒数，长度为4
//      0x00,//0x14,模组SPAD负高压，长度为1
//      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  //0x15,保留，长度为11
//      0x0a, // 0x20,设置模组帧率，支持值：5、10、20Hz，长度为1
//      0x00,0x00,//0x21,保留固定为0,长度为2
//      0x00,// 0x23 保留，长度为1
//      0x00,0x00,//0x24,设置预打光次数,长度2
//      0x00,// 0x26 保留，长度为1
//      0x00,0x00,//0x27,设置预打光次数,长度2
//  },
};

void i2c1_gpio_config(void)
{
    /* enable GPIOA clock */
    rcu_periph_clock_enable(RCU_GPIO_I2C);
    /* enable I2C clock */
    rcu_periph_clock_enable(RCU_I2C);
    rcu_periph_clock_enable(RCU_GPIOD);//D???????
   
    /* PD6 ??? I2C1_SCL */
    gpio_af_set(GPIOD, GPIO_AF_5, GPIO_PIN_6);
    /* PD7 ??? I2C1_SDA */
    gpio_af_set(GPIOD, GPIO_AF_5, GPIO_PIN_7);
    /* I2C???? */
    gpio_mode_set(GPIOD, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_6 | GPIO_PIN_7);
    gpio_output_options_set(GPIOD, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, GPIO_PIN_6 | GPIO_PIN_7);
}

/*!
    \brief      configure the I2C interface
    \param[in]  none
    \param[out] none
    \retval     none
*/
void i2c1_config(void)
{
    i2c1_gpio_config(); 
    i2c_disable(I2CX);
    i2c_address_disable(I2C1);
    i2c_stretch_scl_low_enable(I2C1);
    i2c_timing_config(I2CX, 0x00, 0x0a, 0x0);
    /* configure I2C timing */
    if(Slave_addr_IIC1_first==0xff)
    {
        i2c_address_config(I2CX, 0x78, I2C_ADDFORMAT_7BITS);
    }   
    else
    {
        i2c_address_config(I2CX, Slave_addr_IIC1_first, I2C_ADDFORMAT_7BITS);
    }
    /* I2C???? */
    //i2c_master_addressing(I2CX, Ser_addr, I2C_ADDFORMAT_7BITS);  

    if(Slave_addr_IIC1_second_control!=0x01)
    {
        i2c_second_address_disable(I2C1);
    }   
    else
    {
        if(Slave_addr_IIC1_second==0xff)
        {
            i2c_second_address_config(I2CX, 0x30, I2C_ADDFORMAT_7BITS);
        }   
        else
        {
            i2c_second_address_config(I2CX, Slave_addr_IIC1_second, I2C_ADDFORMAT_7BITS);
        }
    }
    i2c_enable(I2CX);
    /* enable I2C */
    nvic_irq_enable(I2C1_EV_IRQn, 0, 1);
    nvic_irq_enable(I2C1_ER_IRQn, 0, 1);
    i2c_interrupt_enable(I2C1,  I2C_INT_STPDET);
    i2c_interrupt_enable(I2C1,  I2C_INT_RBNE);
    i2c_interrupt_enable(I2C1,  I2C_INT_TI);
    i2c_interrupt_enable(I2C1,  I2C_INT_ADDM);
}

/*!
    \brief      reset I2C gpio configure
    \param[in]  none
    \param[out] none
    \retval     none
*/
void i2c1_gpio_reset(void)
{
    /* reset SCL and SDA pins */
    gpio_mode_set(I2C1_SCL_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, I2C1_SCL_PIN);
    gpio_output_options_set(I2C1_SCL_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, I2C1_SCL_PIN);
    gpio_mode_set(I2C_SDA_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, I2C_SDA_PIN);
    gpio_output_options_set(I2C1_SDA_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, I2C1_SDA_PIN);
}

/*!
    \brief      reset i2c bus
    \param[in]  none
    \param[out] none
    \retval     none
*/

void I2C1_EV_IRQHandler(void)
{
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_ADDSEND))
    {
        iic_control.count=0;
        if(i2c_flag_get(I2C1,I2C_FLAG_TR)==SET)
        {
            iic_control.control_tranmit=1;
            iic_control.control_receive=0;
        }
        else
        {
            iic_control.control_tranmit=0;
            iic_control.control_receive=1;
        }
        (*(volatile uint32_t *)0x40005818) |= 0x0001;//清tx_data
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_ADDSEND); // 必须清
    } 
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_RBNE)&&(iic_control.control_receive==1)) 
    {
        iic_control.receive_buffer[iic_control.count]=i2c_data_receive(I2C1);
        iic_control.count++;
        if(iic_control.count==1023)
        {
            iic_control.count=0;
        }
        switch(iic_control.receive_buffer[0])
        {
            case 0x00://基础信息寄存器接受
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    break;
                }
                if((iic_control.count==2))
                {
                    break;
                }
                break;
            case 0x08://控制寄存器                           
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    break;
                }
                if(iic_control.count==2)
                {
                    iic_control.control_tar=iic_control.receive_buffer[1];
                    break;      
                }   
                iic1_register_map.control_register_map[iic_control.receive_buffer[1]]=iic_control.receive_buffer[iic_control.count-1];
                iic_control.control_flag=1;
                break;
            case 0x11://性能查询
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    break;
                }
                if((iic_control.count==2))
                {
                    break;
                }
                break;  
            case 0x22 :
            case 0x23 :
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff; 
                    break;
                }
                if((iic_control.count==2))
                {
                    break;
                }                       
                break;
            case 0x21 :
            case 0x20 :
                if(cdb_control.cdb_excute_flag==0)//上一帧处理完之前不接受下一帧
                {
                    if(iic_control.count==1)
                    {
                        cdb_control.targei_id[0]=iic_control.receive_buffer[0];
                        iic_control.receive_buffer[1]=0xff; 
                        break;
                    }
                    if((iic_control.count==2))
                    {   
                        cdb_control.targei_id[1]=iic_control.receive_buffer[1];
                        if((iic_control.receive_buffer[1]==0x00)&&(iic_control.receive_buffer[0]==0x20))//排除0x2100
                        {
                            
                            cdb_control.cdb_start_flag=1;
                            
                        }
                        cdb_control.cdb_high_offset=(iic_control.receive_buffer[0]&0x0f)<<8;//取低4位，左移8位接收0x2100地址的信息
                        break;
                    }
                    cdb_control.cdb_receive_buffer[cdb_control.cdb_high_offset+iic_control.receive_buffer[1]+cdb_control.cdb_receive_offset]=iic_control.receive_buffer[iic_control.count-1];//iic_control.count指收到的第几个值，
                    cdb_control.cdb_cmd_chk_length++;//索引值lenth-4为crc校验起始点
                    cdb_control.cdb_receive_offset++;//单次通讯偏移
                    break;
                }
                else
                {
                    break;
                }   
            case 0xab://产线功能
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    break;
                }   
                if(iic_control.count==2)
                {
                    break;
                }   
                switch(iic_control.receive_buffer[1])
                {
                    case 0x04:          
                        pass_through.buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                        if(iic_control.count==12)
                        {                       
                            pass_through.flag=1;
                        }
                        break;
                    case 0x0d:  //e2p无限制透传      
                        e2prom_pass_through.buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                        e2prom_pass_through.wirte_count++;
                        break;
                }
                break;
            default : 
                break;
        }
    } 
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_TI)&&(iic_control.control_tranmit==1))
    {
        switch(iic_control.receive_buffer[0])
        {
            case 0x00:
            case 0x01:
                i2c_data_transmit(I2C1, iic1_register_map.base_message_register_map[((iic_control.receive_buffer[0])<<8)+iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;              
            case 0x08:
                i2c_data_transmit(I2C1, iic1_register_map.control_register_map[iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0x20:
            case 0x21:  
                cdb_control.cdb_read_high_offset=(iic_control.receive_buffer[0]-0x20)<<8;//取低4位，左移8位接收0x2100地址的信息
                i2c_data_transmit(I2C1, cdb_control.cdb_receive_buffer[cdb_control.cdb_read_high_offset+iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0x22:
            case 0x23:  
                cdb_control.cdb_read_high_offset=(iic_control.receive_buffer[0]-0x22)<<8;//取低4位，左移8位接收0x2300地址的信息
                i2c_data_transmit(I2C1, cdb_control.cdb_answer_buffer[cdb_control.cdb_read_high_offset+iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0xab://产线功能
                switch(iic_control.receive_buffer[1])
                {           
                    case 0x05:
                        //透传回读指令
                        i2c_data_transmit(I2C1, pass_through.answer>>(8*iic_control.offset));                       
                        iic_control.offset++;
                        break;
                    case 0x06:
                        //e2p无限制透传写回读指令                                 
                        i2c_data_transmit(I2C1, e2prom_pass_through.answer);
                        iic_control.offset++;               
                        break;
                    case 0x0d:
                        //e2p无限制透传读回读指令                                 
                        i2c_data_transmit(I2C1, e2prom_pass_through.buffer[iic_control.offset-3]);
                        iic_control.offset++;               
                        break;
                    default:
                        i2c_data_transmit(I2C1, 0);//默认回0
                        iic_control.offset=0;
                        break;
                }
                break;
            default:
                i2c_data_transmit(I2C1, 0);//默认回0
                iic_control.offset++;
                break;
        }
    }
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_STPDET)) //监测停止位
    {
        iic_control.offset=0;
        iic_control.count = 0;
        cdb_control.cdb_receive_offset=0;
        i2c_flag_clear(I2C1,I2C_FLAG_NACK);
        if(cdb_control.cdb_start_flag==1)//20260701 增加cdb_control.cdb_cmd_chk_length长度判断防止hardfault
        {//0x78响应暂停
            cdb_control.cdb_answer_buffer[0]=0xC0;
            cdb_control.cdb_answer_buffer[1]=0x78;
            cdb_control.cdb_answer_buffer[2]=iic_control.receive_buffer[2];
            cdb_control.cdb_answer_buffer[3]=iic_control.receive_buffer[3];
            cdb_control.cdb_start_flag=0;//禁止cdb_control.cdb_start_flag=1时进入处理程序
            cdb_control.cdb_excute_flag=1;//提前将标志位置1，0x2000来的时候打开cdb消息处理标志//适配0x1a,0x1b协议模式
        }   
        if(e2prom_pass_through.wirte_count>=5)
        {
            e2prom_pass_through.flag=1;//写e2p无限制打开透传
        }
        //if(cdb_control.cdb_start_flag==1)
        //{
            //cdb_answer_refresh(0xC0,0x78,(cdb_control.cdb_receive_buffer[0]<<8)+cdb_control.cdb_receive_buffer[1]);
            //cdb_control.cdb_start_flag=0;//禁止cdb_control.cdb_start_flag=1时进入处理程序
            //cdb_control.cdb_excute_flag=1;//提前将标志位置1，0x2000来的时候打开cdb消息处理标志//适配0x1a,0x1b协议模式
        //}
        //适配0x1a模式
        //if((cdb_control.cdb_start_flag==1)&&(cdb_control.cdb_handleing_flag==0))//在cdb处理时不刷新
        //{
            //cdb_control.cdb_start_flag=0;
            //cdb_control.cdb_excute_flag=1;
            //cdb_control.cdb_handleing_flag=1;
        //}
        //else//可能出现cdb_control.cdb_start_flag=1，cdb_control.cdb_handleing_flag=1的情况
        //{
            //cdb_control.cdb_start_flag=0;
        //}
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_STPDET);
    }
}
/*!
    \brief      handle I2C1 error interrupt request
    \param[in]  none
    \param[out] none
    \retval     none
*/
void I2C1_ER_IRQHandler(void)
{
    /* bus error */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_BERR)) {
        iic_control.offset=0;
        iic_control.count = 0;
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_BERR);
    }

    /* arbitration lost */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_LOSTARB)) {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_LOSTARB);
    }

    /* over-run or under-run when SCL stretch is disabled */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_OUERR)) {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_OUERR);
    }

    /* PEC error */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_PECERR)) {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_PECERR);
    }

    /* timeout error */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_TIMEOUT)) {
        iic_control.offset=0;
        iic_control.count = 0;
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_TIMEOUT);
    }

    /* SMBus alert */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_SMBALT)) {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_SMBALT);
    }

    /* disable the I2C1 interrupt */
    // i2c_interrupt_disable(I2C1, I2C_INT_ERR | I2C_INT_STPDET | I2C_INT_ADDM | I2C_INT_RBNE);
    NVIC_SystemReset();
}
void i2c_bus_reset(void)
{
    rcu_periph_clock_enable(RCU_GPIOA);//A段管脚时钟使能
    /* PA10 复用为 I2C0_SCL */ 
    GPIO_BC(GPIOA) |= GPIO_PIN_10 | GPIO_PIN_11;
    gpio_mode_set(GPIOA, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLUP, GPIO_PIN_10 | GPIO_PIN_11);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, GPIO_PIN_10 | GPIO_PIN_11);
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    
    GPIO_BOP(GPIOA) |= GPIO_PIN_10;
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    GPIO_BOP(GPIOA) |= GPIO_PIN_11;
    gpio_af_set(GPIOA, GPIO_AF_3, GPIO_PIN_10);
    /* PA11 复用为 I2C0_SDA */
    gpio_af_set(GPIOA, GPIO_AF_3, GPIO_PIN_11);
    /* I2C模式设置 */
    gpio_mode_set(GPIOA, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_10 | GPIO_PIN_11);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, GPIO_PIN_10 | GPIO_PIN_11);
} 

//watch dog init
void fwdgt_init(uint32_t timeout_ms)
{
    /* 使能FWDGT时钟 */
    rcu_osci_on(RCU_IRC40K);
    while (SUCCESS != rcu_osci_stab_wait(RCU_IRC40K))
    {
        /* 等待IRC40K稳定 */
    }
    
    /* 解除 FWDGT 写保护！必须加！*/
    fwdgt_write_enable();
    
    /* FWDGT配置 */
    fwdgt_config(4000, FWDGT_PSC_DIV256);  /* 约25.6秒超时 */
    //fwdgt_config(1250, FWDGT_PSC_DIV8);  /* 约4秒超时 */
    
    /* 使能FWDGT */
    fwdgt_enable(); 

    // 初始喂狗
    fwdgt_counter_reload();

    /* 开启写保护（可选，更安全）*/
    fwdgt_write_disable();
}