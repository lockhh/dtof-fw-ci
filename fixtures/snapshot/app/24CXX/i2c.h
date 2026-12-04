#ifndef I2C_H
#define I2C_H

#include "systick.h"
#include "gd32a50x.h"

#define I2C_SPEED       400000
#define I2C_PAGE_SIZE   8
#define I2CX            I2C1
#define RCU_GPIO_I2C    RCU_GPIOD
#define RCU_I2C         RCU_I2C1
#define I2C_SCL_PORT    GPIOA
#define I2C_SDA_PORT    GPIOA
#define I2C_SCL_PIN     GPIO_PIN_14
#define I2C_SDA_PIN     GPIO_PIN_13
#define I2C_GPIO_AF     GPIO_AF_3
#define Slave_addr_IIC1_first     ( *(uint8_t*)0x08005008)
#define Slave_addr_IIC1_second     ( *(uint8_t*)0x0800500c)
#define Slave_addr_IIC1_second_control     ( *(uint8_t*)0x0800500e)
//#define Master_addr_IIC1     0x30

/* function declarations */
/* configure the GPIO ports */
void i2c1_gpio_config(void);
/* configure the I2C interface */
void i2c1_config(void);
/* reset I2C gpio configure */
void i2c1_gpio_reset(void);
/* reset i2c bus */
void i2c1_bus_reset(void);
void i2c1_init(void);
void i2c0_bus_hard_reset(void);
struct _IIC_CONTROL
{
	uint16_t   count;
	uint8_t   receive_buffer[1024];
	uint8_t   transmit_first_flag;
	int8_t   control_flag;//控制启动标志
	uint8_t   control_tar; //控制目标函数
	uint8_t   control_tranmit; //控制目标函数
	uint8_t   control_receive; //控制目标函数
	uint16_t   offset; //偏移量
	uint8_t   master_addr;//主机地址
	uint8_t   err_write_flag;//0x1000系列地址写清标志
	uint8_t   err_write_tar_id;//写清地址
} ;
extern struct _IIC_CONTROL iic_control; 
#endif /* I2C_H */
