#include "i2c.h"
#include <stdio.h>
#include "control.h"
#include "bootloader.h"
#include "bl24c256.h"
#include "timer.h"
#include "cdb.h"
#include "adc.h"
#include "alarm_handle_defs.h"
volatile uint8_t *i2c_txbuffer;
volatile uint8_t *i2c_rxbuffer;
volatile ErrStatus status;
struct _IIC_CONTROL iic_control={0}; 
uint8_t stop=0;
uint8_t rxbuffer[256]={0};
uint8_t *p1 = (uint8_t *)&config_read_back.spad_config[0];   // 指向spad回读的首字节

uint8_t *p2 = (uint8_t *)&config_read_back.ldd_config[0];   // 指向ldd回读的首字节

uint8_t *p3 = (uint8_t *)&err_record.err_verify[0];   // 指向spad故障校验回读的首字节

uint8_t *p4 = (uint8_t *)&adc_sample.adc_value[0];   // 指向spad故障校验回读的首字节
uint8_t *p5 = (uint8_t *)&fct_err_record.err_buff[0];   // 

uint8_t *p6 = (uint8_t *)&mpd;   // 

const uint8_t mcu_iic_err_overflow = 0xFF;
uint8_t iic_err_count[12] = {0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U};
//volatile ErrStatus state = ERROR;
/*!
    \brief      configure the GPIO ports
    \param[in]  none
    \param[out] none
    \retval     none
*/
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
    i2c_timing_config(I2CX, 0x00, 0x0a,0x0);
    // i2c_master_clock_config(I2CX, 0x3F, 0xB8);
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
//      i2c_master_addressing(I2CX, Ser_addr, I2C_ADDFORMAT_7BITS);  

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
    /* I2C???? */
    //i2c_master_addressing(I2CX, Ser_addr, I2C_ADDFORMAT_7BITS);   
    //I2C_CTL0(I2C1)|=I2C_CTL0_SS;
    /* I2C ?? */
    i2c_enable(I2CX);
    nvic_irq_enable(I2C1_EV_IRQn, 0, 1);
    nvic_irq_enable(I2C1_ER_IRQn, 0, 1);
    i2c_interrupt_enable(I2C1,  I2C_INT_ADDM);
    i2c_interrupt_enable(I2C1,  I2C_INT_RBNE);
    i2c_interrupt_enable(I2C1,  I2C_INT_TI);
    i2c_interrupt_enable(I2C1,  I2C_INT_STPDET);
} 
void i2c1_init(void)
{
    //  dbg_periph_enable(DBG_I2C1_HOLD);
    i2c1_config();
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
    gpio_mode_set(I2C_SCL_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, I2C_SCL_PIN);
    gpio_output_options_set(I2C_SCL_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, I2C_SCL_PIN);
    gpio_mode_set(I2C_SDA_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, I2C_SDA_PIN);
    gpio_output_options_set(I2C_SDA_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, I2C_SDA_PIN);
}

/*!
    \brief      reset i2c bus
    \param[in]  none
    \param[out] none
    \retval     none
*/
void i2c1_bus_reset()
{
    /* configure SDA/SCL for GPIO */
    GPIO_BC(I2C_SCL_PORT) |= I2C_SCL_PIN;
    GPIO_BC(I2C_SDA_PORT) |= I2C_SDA_PIN;
    /* reset SCL and SDA pins */
    i2c1_gpio_reset();
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    /* stop signal */
    GPIO_BOP(I2C_SCL_PORT) |= I2C_SCL_PIN;
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    __NOP();
    GPIO_BOP(I2C_SDA_PORT) |= I2C_SDA_PIN;
    /* connect PA14 to I2C_SCL */
    /* connect PA13 to I2C_SDA */
    gpio_mode_set(I2C_SCL_PORT, GPIO_MODE_AF, GPIO_PUPD_PULLUP, I2C_SCL_PIN);
    gpio_output_options_set(I2C_SCL_PORT, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, I2C_SCL_PIN);
    gpio_mode_set(I2C_SDA_PORT, GPIO_MODE_AF, GPIO_PUPD_PULLUP, I2C_SDA_PIN);
    gpio_output_options_set(I2C_SDA_PORT, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, I2C_SDA_PIN);
}
void I2C1_EV_IRQHandler(void)
{
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_ADDSEND))
    {
        iic_control.count=0;
        iic_control.master_addr=i2c_recevied_address_get(I2C1);//记录响应地址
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
    else if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_RBNE)&&(iic_control.control_receive==1)) 
    {
        iic_control.receive_buffer[iic_control.count]=i2c_data_receive(I2C1);
        iic_control.count++;

        if(iic_control.count==1023)
        {
            iic_control.count=0;
        }               
        switch(iic_control.receive_buffer[0])
        {
            case 0x00:
            case 0x01:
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
            case 0x10://状态/告警区；0x1050 刻痕在此写入 RAM（与 0x1030 掩码同一条写路径）
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    break;
                }
                if(iic_control.count==2)
                {
                    break;
                }   
                *(((uint8_t*)&iic1_register_map.error_status_register_map+iic_control.receive_buffer[1]+iic_control.count-3))=iic_control.receive_buffer[iic_control.count-1];
                if(iic_control.count==3)
                {
                    iic_control.err_write_flag=1;
                    iic_control.err_write_tar_id=iic_control.receive_buffer[1];
                    break;      
                }   
                break;                  
            case 0x08://控制寄存器           
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    iic_control.control_tar=0xff;
                    break;
                }               
                if(iic_control.count==2)
                {
                    break;
                }   
                iic1_register_map.control_register_map[iic_control.receive_buffer[1]+iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                if(iic_control.count==3)
                {
                    iic_control.control_flag=1;
                    iic_control.control_tar=iic_control.receive_buffer[1];
                    break;      
                }                           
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
                        //cdb_control.targei_id[0]=iic_control.receive_buffer[0];
                        iic_control.receive_buffer[1]=0xff;
                        break;
                    }
                    if((iic_control.count==2))
                    {
                        if((iic_control.receive_buffer[1]==0x00)&&(iic_control.receive_buffer[0]==0x20))//排除0x2100
                        {
                            //cdb_control.targei_id[1]=iic_control.receive_buffer[1];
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
#if ENABLE_FAULT_INJECTION_TEST
            case 0xac:/* 故障注入联调入口；量产宏=0 无此 case */
            {
                if(iic_control.count==1)
                {
                    iic_control.receive_buffer[1]=0xff;
                    break;
                }   
                if(iic_control.count==2)
                {
                    fault_injection.id=iic_control.receive_buffer[1];
                    break;
                }
                if(iic_control.count==3)
                {
                    fault_injection.level=iic_control.receive_buffer[2];
                    fault_injection.execute_flag=1;
                    break;
                }
                break;
            }
#endif
            case 0xab://产线功能；EEPROM/PMIC 透传在主地址即可用，不需备用地址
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
                    case 0x04:  /* 12 字节=透传(PMIC 0xD2 / EEPROM 0xA0)；63 字节=返修口令 */
                        if((iic_control.count - 3U) < sizeof(pass_through.buffer))
                        {
                            pass_through.buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                        }
                        if(iic_control.count==12)
                        {
                            pass_through.flag=1;
                        }
                        if(iic_control.count<64)
                        {
                            product.repair_key_buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                        }
                        if(iic_control.count==63)
                        {
                            product.repair_flag=1;
                        }
                        break;
                    case 0x0d:  /* e2p 无限制透传，主地址可用 */
                        if((iic_control.count - 3U) < sizeof(e2prom_pass_through.buffer))
                        {
                            e2prom_pass_through.buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                            e2prom_pass_through.wirte_count++;
                        }
                        break;
                    default:
                        if ((iic_control.master_addr == 0x18) && (*(volatile uint32_t *)0x4000580C & (1u << 15)))
                        {
                            switch(iic_control.receive_buffer[1])
                            {
                                case 0x06:
                                    if(iic_control.count==3)
                                    {
                                        cob.flag_of_cob_query=1;
                                        cob.flag_of_read_spad_ldd=iic_control.receive_buffer[iic_control.count-1];
                                    }
                                    break;
                                case 0x12://单页擦
                                    pass_through.buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                                    if(iic_control.count==12)
                                    {
                                        flash_flag.flag_of_flash_erase=1;
                                    }
                                    break;
                                case 0x13://单字节擦
                                    pass_through.buffer[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                                    if(iic_control.count==12)
                                    {
                                        flash_flag.flag_of_flash_erase=1;
                                    }
                                    break;
                                case 0x15://雷达信息录入
                                    state.data_of_lidar[iic_control.count-3]=iic_control.receive_buffer[iic_control.count-1];
                                    if(iic_control.count==65)
                                    {
                                        state.flag_of_lidar_message_write=1;
                                    }
                                    break;
                            }
                        }
                        break;
                }
                break;
            default : 
                break;
        }
    } 
    else if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_TI)&&(iic_control.control_tranmit==1))
    {
        switch(iic_control.receive_buffer[0])
        {
            case 0x00:
            case 0x01:
                i2c_data_transmit(I2C1, iic1_register_map.base_message_register_map[((iic_control.receive_buffer[0])<<8)+iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0x10:
                i2c_data_transmit(I2C1, *(((uint8_t*)&iic1_register_map.error_status_register_map+iic_control.receive_buffer[1]+iic_control.offset)));
                iic_control.offset++;   
                break;
            case 0x08:
                i2c_data_transmit(I2C1, iic1_register_map.control_register_map[iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0x11:      
                i2c_data_transmit(I2C1, *(((uint8_t*)&iic1_register_map.performance_register_map+iic_control.receive_buffer[1]+iic_control.offset)));
                iic_control.offset++;
                break;
            case 0x22:
            case 0x23:  
                cdb_control.cdb_read_high_offset=(iic_control.receive_buffer[0]-0x22)<<8;//取低4位，左移8位接收0x2300地址的信息
                i2c_data_transmit(I2C1, cdb_control.cdb_answer_buffer[cdb_control.cdb_read_high_offset+iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0x38:
                i2c_data_transmit(I2C1, *(((uint8_t*)&otp_head+iic_control.receive_buffer[1]+iic_control.offset)));
                iic_control.offset++;
                break;
						case 0x21:
            case 0x20:  
                cdb_control.cdb_read_high_offset=(iic_control.receive_buffer[0]-0x20)<<8;//取低4位，左移8位接收0x2000地址的信息
                i2c_data_transmit(I2C1, cdb_control.cdb_receive_buffer[cdb_control.cdb_read_high_offset+iic_control.receive_buffer[1]+iic_control.offset]);
                iic_control.offset++;
                break;
            case 0xab://产线功能
                if ((iic_control.master_addr == 0x18) &&(*(volatile uint32_t *)0x4000580C & (1u << 15)))//只有在IIC备用地址时才能进
                {
                    switch(iic_control.receive_buffer[1])
                    {       
                        case 0x01:
                            i2c_data_transmit(I2C1, (uint8_t)(state.ntc_temp +80));
                            break;
                        case 0x02:
                            i2c_data_transmit(I2C1, (uint8_t)(state.ldd_temp +80));
                            break;
                        case 0x03:
                            i2c_data_transmit(I2C1, (uint8_t)(state.spad_temp +80));       
                            break; 
                        case 0x0f:  
                            i2c_data_transmit(I2C1, cob.cob_result_buffer[iic_control.offset]);//FCT回读
                            iic_control.offset++;   
                            break;  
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
                            i2c_data_transmit(I2C1, e2prom_pass_through.buffer[iic_control.offset]);
                            iic_control.offset++;               
                            break;
                        case 0x07://burn in mode open
                            sync_signal.flag_of_burn_mode=1;
                            i2c_data_transmit(I2C1, sync_signal.flag_of_burn_mode);
                            break;
                        case 0x08://burn in mode shut down
                            sync_signal.flag_of_burn_mode=0;
                            i2c_data_transmit(I2C1, sync_signal.flag_of_burn_mode);
                            break;
                        case 0x0a://spad config3+ldd config1        
                            trigger.change_config_flag=1;
                            i2c_data_transmit(I2C1,0x31);                   
                            break;
                        case 0x0b://spad config3+ldd config2            
                            trigger.change_config_flag=2;
                            i2c_data_transmit(I2C1,0x32);           
                            break;
                        case 0x0c://spad config9+ldd config1
                            trigger.change_config_flag=3;
                            i2c_data_transmit(I2C1,0x91);           
                            break;
                        case 0x14://0x12\0x13回读指令                   
                            i2c_data_transmit(I2C1, flash_flag.flag_of_success_of_erase);                  
                            break;  
                        case 0x16:
                            //故障查询
                            if(err_record.mcu_err_iic_interrupt_count <= mcu_iic_err_overflow)
                            {
                                err_record.mcu_err &= ~(1U << 7);
                            }
                            if((err_record.mcu_err_pmic_iic_write_count <= mcu_iic_err_overflow) && (err_record.mcu_err_pmic_iic_read_count <= mcu_iic_err_overflow))
                            {
                                err_record.mcu_err &= ~(1U << 6);
                            }                 
                            if((err_record.mcu_err_ldd_iic_write_count <= mcu_iic_err_overflow) && (err_record.mcu_err_ldd_iic_read_count <= mcu_iic_err_overflow))
                            {
                                err_record.mcu_err &= ~(1U << 5);
                            }
                            if((err_record.mcu_err_spad_iic_write_count <= mcu_iic_err_overflow) && (err_record.mcu_err_spad_iic_read_count <= mcu_iic_err_overflow))
                            {
                                err_record.mcu_err &= ~(1U << 4);
                            }
                            state.err_buff[0]=0;
                            state.err_buff[1]=0;
                            state.err_buff[2]=0;
                            state.err_buff[3]=0;
                            state.err_buff[4]=(err_record.pmic_err>>8) & 0xFF;
                            state.err_buff[5]=(err_record.pmic_err>>0) & 0x0F;
                            state.err_buff[6]=(err_record.mcu_err>>8) & 0xFF;
                            state.err_buff[7]=(err_record.mcu_err>>0) & 0xFF;       
                            i2c_data_transmit(I2C1, state.err_buff[iic_control.offset]);
                            iic_control.offset++;
                            break;
                        case 0x17:
                            //ldd_reset
                            i2c_data_transmit(I2C1, state.state_exti_ldd_count>>(8*iic_control.offset));
                            iic_control.offset++;   
                            break;
                        case 0x18:
                            //spad_reset
                            i2c_data_transmit(I2C1, state.state_exti_spad_count>>(8*iic_control.offset));   
                            iic_control.offset++;   
                            break;
                        case 0x19:
                            //spad_ldd_pmic_mcu_iic_err_count =((uint32_t)(err_record.mcu_err_ldd_iic_read_count & 0xFF00) << 24) | ((uint32_t)(err_record.mcu_err_ldd_iic_write_count & 0x00FF) << 16) |(err_record.mcu_err_spad_iic_read_count << 8) | (err_record.mcu_err_spad_iic_write_count & 0x00FF);       
                            iic_err_count[0]=(uint8_t)err_record.mcu_err_spad_iic_write_count;
                            iic_err_count[1]=(uint8_t)err_record.mcu_err_spad_iic_read_count;
                            iic_err_count[2]=(uint8_t)err_record.mcu_err_ldd_iic_write_count;
                            iic_err_count[3]=(uint8_t)err_record.mcu_err_ldd_iic_read_count;
                            iic_err_count[4]=(uint8_t)err_record.mcu_err_pmic_iic_write_count;
                            iic_err_count[5]=(uint8_t)err_record.mcu_err_pmic_iic_read_count;
                            iic_err_count[6]=(uint8_t)err_record.mcu_err_iic_interrupt_count;
                            //iic_err_count[7]=(uint8_t)(adc_voltage_alarm_record >> 0); //bit0-bit7
                            //iic_err_count[8]=(uint8_t)(adc_voltage_alarm_record >> 8); //bit8-bit15
                            //iic_err_count[9]=(uint8_t)(adc_voltage_alarm_record >> 16); //bit16-bit23
                            //iic_err_count[10]=(uint8_t)(adc_voltage_alarm_record >> 24); //bit24-bit31
                            //iic_err_count[11]=(uint8_t)(adc_voltage_alarm_record >> 32); //bit32-bit39
                            i2c_data_transmit(I2C1, iic_err_count[iic_control.offset]);
                            iic_control.offset++;   
                            break;
                        case 0x1a:
                            //adc           
                            i2c_data_transmit(I2C1, p4[iic_control.offset]);        
                            iic_control.offset++;   
                            break;  
                        case 0x1b:
                            //设置刻痕
                            state.state_mcu=9;
                            i2c_data_transmit(I2C1, state.state_mcu);
                            break;
                        case 0x1C:
                            i2c_data_transmit(I2C1, state.state_mcu);
                            break;
                        case 0x1d:
                            //回读SPAD配置
                            i2c_data_transmit(I2C1, p1[config_read_back.offset_of_spad_read_back]);
                            config_read_back.offset_of_spad_read_back_flag=1;
                            config_read_back.offset_of_spad_read_back++;
                            break;
                        case 0x1e:
                            //回读LDD配置
                            i2c_data_transmit(I2C1, p2[config_read_back.offset_of_ldd_read_back]);
                            config_read_back.offset_of_ldd_read_back++;
                            config_read_back.offset_of_ldd_read_back_flag=1;
                            break;
                        case 0x1f:
                            //回读SPAD故障验证配置
                            i2c_data_transmit(I2C1, p3[config_read_back.offset_of_spad_verify_read_back]);
                            config_read_back.offset_of_spad_verify_read_back++;
                            config_read_back.offset_of_spad_verify_read_back_flag=1;
                            break;
                        case 0x23://闭切开                 
                            i2c_data_transmit(I2C1, state.count_of_close_switch_open);                 
                            break;
                        case 0x20://开切闭                 
                            i2c_data_transmit(I2C1, state.count_of_open_switch_close);                 
                            break;
                        case 0x21://开环动态调整次数        
                            i2c_data_transmit(I2C1,state.count_of_open_control>>(8*iic_control.offset));
                            iic_control.offset++;              
                            break; 
                        case 0x22://开环动态调整次数        
                            i2c_data_transmit(I2C1, state.state_of_close_or_open);                     
                            break;     
                        case 0x24://故障现场        
                            i2c_data_transmit(I2C1, p5[iic_control.offset]);
                            iic_control.offset++;
                            break;
                        case 0x25://mpd                 
                            i2c_data_transmit(I2C1, p6[iic_control.offset]);
                            iic_control.offset++;
                            break; 
                        case 0xf3:
                            i2c_data_transmit(I2C1, (uint8_t)(state.mcu_temp +80));
                            break;
                        default:
                            i2c_data_transmit(I2C1, 0);//不支持的指令，默认回0
                            iic_control.offset=0;
                            break;
                    }
                }
                else
                {
                    switch(iic_control.receive_buffer[1])
                    {   
                        case 0x04:              
                            //返修模式校验回读指令        
                            i2c_data_transmit(I2C1, product.repair_key_verify_result);
                            product.repair_key_verify_result=0;
                            iic_control.offset++;               
                            break;
                        case 0x05:
                            /* 透传回读：PMIC 0xD2 / EEPROM 0xA0，主地址可用 */
                            i2c_data_transmit(I2C1, pass_through.answer>>(8*iic_control.offset));
                            iic_control.offset++;
                            break;
                        case 0x06:
                            i2c_data_transmit(I2C1, e2prom_pass_through.answer);
                            iic_control.offset++;
                            break;
                        case 0x0d:
                            i2c_data_transmit(I2C1, e2prom_pass_through.buffer[iic_control.offset]);
                            iic_control.offset++;
                            break;
                        default:
                            i2c_data_transmit(I2C1, 0);//默认回0
                            iic_control.offset=0;
                            break;
                    }
                }
                break;
            default:
                i2c_data_transmit(I2C1, 0);//默认回0
                iic_control.offset=0;
                break;
        }
    }
    else if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_STPDET)) //监测停止位
    {   
        if(config_read_back.offset_of_spad_read_back_flag==1)
        {
            config_read_back.offset_of_spad_read_back--;
        }
        if(config_read_back.offset_of_ldd_read_back_flag==1)
        {
            config_read_back.offset_of_ldd_read_back--;
        }
        if(config_read_back.offset_of_spad_verify_read_back_flag==1)
        {
            config_read_back.offset_of_spad_verify_read_back--;
        }
        iic_control.offset=0;
        iic_control.count = 0;
        cdb_control.cdb_receive_offset=0;
        i2c_flag_clear(I2C1,I2C_FLAG_NACK);
        if(iic_control.control_flag==1)
        {
            iic1_register_map.error_status_register_map.module_execute_status=0x80;
            switch(iic_control.control_tar)
            {
                case 0x00:
                    execute_control.start_stop_flag=1;
                    break;
                case 0x01:
                    break;
                case 0x08:
                case 0x09:
                    execute_control.fync_delay_set_flag=1;
                    fync_delay_set();
                    //execute_control.fync_delay_set_flag=0;
                    break;
                case 0x0a:
                    execute_control.fync_change_flag=1;                     
                    break;
                case 0x0B:
                    execute_control.set_ebd_flag=1;                     
                    break;
                case 0x0C:  //刻痕不需要特别操作
                    break;
                case 0x0e:  //bank打光控制
                    execute_control.bank_control_flag=1;                
                    break;
                case 0x10: 
                case 0x11: 
                case 0x12: 
                case 0x13: 
                    execute_control.set_real_time_flag=1;                   
                    break;
                case 0x14:  //SPAD负高压上下电控制
                    execute_control.set_spad_ne_high_voltage_flag=1;            
                    break;
                case 0x15:  //关闭/开启打光(关PCH=0；开长200/短100)
                    execute_control.laser_light_on_off_flag=1;
                    break;
                case 0x20:                  
                    break;
                case 0x24:
                case 0x25:
                    execute_control.set_the_number_of_pre_lighting_passes_flag=1;
                    break;
                case 0x27:
                case 0x28:
                    execute_control.set_the_number_of_official_lighting_passes_flag=1;
                    break;
                default:
                    break;
            }   
            iic_control.control_flag=0;
        }
        if(iic_control.err_write_flag==1)
        {
            /* 0x10 区 RX 已写入映像：0x1050 刻痕 / 0x1030 掩码均无需再执行 */
            iic_control.err_write_flag=0;
        }
        if(e2prom_pass_through.wirte_count>=5)
        {
            e2prom_pass_through.flag=1;//写e2p无限制打开透传
        }   
        if(cdb_control.cdb_start_flag==1)//20260701 增加cdb_control.cdb_cmd_chk_length长度判断防止hardfault
        {//0x78响应暂停；cmd 取 CDB 载荷头，勿用 I2C 寄存器地址(会误成 0x2000)
            cdb_control.cdb_answer_buffer[0]=0xC0;
            cdb_control.cdb_answer_buffer[1]=0x78;
            cdb_control.cdb_answer_buffer[2]=cdb_control.cdb_receive_buffer[0];
            cdb_control.cdb_answer_buffer[3]=cdb_control.cdb_receive_buffer[1];
            cdb_control.cdb_start_flag=0;//禁止cdb_control.cdb_start_flag=1时进入处理程序
            cdb_control.cdb_excute_flag=1;//提前将标志位置1，0x2000来的时候打开cdb消息处理标志//适配0x1a,0x1b协议模式
        }      
    //
        if(config_read_back.offset_of_spad_read_back>2400)
        {
            config_read_back.offset_of_spad_read_back=0;
        }
        if(config_read_back.offset_of_ldd_read_back>550)
        {
            config_read_back.offset_of_ldd_read_back=0;
        }
        
        if(config_read_back.offset_of_spad_verify_read_back>10)
        {
            config_read_back.offset_of_spad_verify_read_back=0;
        }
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
    err_record.mcu_err |= 0x80;
    err_record.mcu_err_iic_interrupt_count += 1;
    err_record.mcu_err_iic_interrupt_time = run_time.total_time;
    
    /* bus error */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_BERR)) 
    {
        iic_control.offset=0;
        iic_control.count = 0;
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_BERR);
    }

    /* arbitration lost */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_LOSTARB)) 
    {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_LOSTARB);
    }

    /* over-run or under-run when SCL stretch is disabled */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_OUERR)) 
    {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_OUERR);
    }

    /* PEC error */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_PECERR)) 
    {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_PECERR);
    }

    /* timeout error */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_TIMEOUT)) 
    {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_TIMEOUT);
    }

    /* SMBus alert */
    if(i2c_interrupt_flag_get(I2C1, I2C_INT_FLAG_SMBALT)) 
    {
        i2c_interrupt_flag_clear(I2C1, I2C_INT_FLAG_SMBALT);
    }
    /* disable the I2C1 interrupt */
    i2c_interrupt_disable(I2C1, I2C_INT_ERR | I2C_INT_STPDET | I2C_INT_ADDM | I2C_INT_RBNE);
}

void i2c0_bus_hard_reset(void)
{
    rcu_periph_clock_enable(RCU_GPIOA);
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
    gpio_af_set(GPIOA, GPIO_AF_3, GPIO_PIN_11);
    gpio_mode_set(GPIOA, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO_PIN_10 | GPIO_PIN_11);
    gpio_output_options_set(GPIOA, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, GPIO_PIN_10 | GPIO_PIN_11);
}
