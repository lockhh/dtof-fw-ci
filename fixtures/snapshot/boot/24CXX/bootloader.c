#include "systick.h"
#include "bootloader.h"
#include "gpio.h"
#include "i2c.h"
#include "timer.h"
extern uint8_t tx_data[8];
extern uint8_t rx_data[8];
struct _ST st = {0};
void fmc_flags_clear(void)
{
    fmc_flag_clear(FMC_BANK1_FLAG_END);
    fmc_flag_clear(FMC_BANK1_FLAG_WPERR);
    fmc_flag_clear(FMC_BANK1_FLAG_PGAERR);
    fmc_flag_clear(FMC_BANK1_FLAG_PGERR);
    fmc_flag_clear(FMC_BANK1_FLAG_PGSERR);
    fmc_flag_clear(FMC_BANK1_FLAG_CBCMDERR);
    fmc_flag_clear(FMC_BANK1_FLAG_RSTERR);
}


uint32_t read_flash(uint32_t addr)
{
    const uint8_t *p = (const uint8_t *)addr;
    return  (uint32_t)p[0]        |
           ((uint32_t)p[1] << 8)  |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
fmc_state_enum I2C_BOOT_ErasePage_for_boot(uint32_t StartPageAddr, uint32_t EndPageAddr)
{
    uint32_t i;
    fmc_state_enum FLASHStatus = FMC_READY;

    fmc_unlock();
    fmc_flags_clear();
    for(i = StartPageAddr; i <= EndPageAddr; i += PAGE_SIZE) {
        FLASHStatus = fmc_page_erase(i);
        if(FLASHStatus != FMC_READY) {
            fmc_lock();
            return FLASHStatus;
        }
    }
    fmc_lock();
    return FLASHStatus;
}
void I2C_BOOT_JumpToApplication(uint32_t Addr)
{
    static pfunction Jump_To_Application;
    __IO uint32_t JumpAddress;

    /* test if user code is programmed starting from address "ApplicationAddress" */
    if(((*(__IO uint32_t *)Addr) & 0x2FFE0000) == 0x20000000) {
        /* Jump to user application */
        JumpAddress = *(__IO uint32_t *)(Addr + 4);
        Jump_To_Application = (pfunction) JumpAddress;
       // rcu_periph_clock_disable(RCU_CAN0);
        
        /* initialize user application's stack pointer */
        __set_MSP(*(__IO uint32_t *)Addr);
        Jump_To_Application();
    }
}

fmc_state_enum I2C_BOOT_ProgramDatatoFlash_page(uint32_t StartAddress, uint8_t *pData)
{
	  //__disable_irq();
    fmc_state_enum FLASHStatus = FMC_READY;

    uint32_t i;

    fmc_unlock();
    /* Clear All pending flags */
    fmc_flags_clear();
	  FLASHStatus = fmc_page_erase(StartAddress);
	  if(FLASHStatus != FMC_READY) 
		{
			  fmc_lock();
        return FLASHStatus;
		}

	  uint16_t program_size = DOUBLEWORD_CNT_IN_ROW * 8;
	  for(int32_t i = 0; i < PAGE_SIZE/program_size; i++)
	  {
			  fmc_flags_clear();
        FLASHStatus = FMC_READY;
	      FLASHStatus = fmc_fast_program(StartAddress + i * program_size, (uint64_t *)(pData + i * program_size));
        fmc_flags_clear();
            
        if(FLASHStatus != FMC_READY) 
	      {

		        fmc_lock();
            return FLASHStatus;
        }
    }

		fmc_lock();
		//__enable_irq();
    return FLASHStatus;
}
fmc_state_enum program_flash_1k(uint32_t StartAddress, uint8_t *pData)
{
	  __disable_irq();
    fmc_state_enum FLASHStatus = FMC_READY;

    uint32_t i;
	//判断当前运行APP的地址与写的地址是否一致
//    if(StartAddress < APP_EXE_FLAG_ADDR) {
//        return FMC_PGERR;
//    }
		 fmc_unlock();
    /* Clear All pending flags */
    fmc_flags_clear();
		StartAddress=flash_page_head(StartAddress);
		FLASHStatus = fmc_page_erase(StartAddress);
        if(FLASHStatus != FMC_READY) {
						
            fmc_lock();
						__enable_irq();
            return FLASHStatus;
        }
		//一次写8个字节
    for(i = 0; i < (FLASH_PAGE_SIZE >> 3); i++) {
        FLASHStatus = fmc_doubleword_program(StartAddress, *((uint64_t *)pData));
				fmc_flags_clear();
            
        if(FLASHStatus == FMC_READY) {
            StartAddress += 8;
            pData += 8;
        } else {
						
						__enable_irq();
            return FLASHStatus;
        }
    }	

		fmc_lock();
		__enable_irq();
    return FLASHStatus;
}
uint8_t flash_read_1k_and_erase_uint8(uint32_t start_addr, uint8_t *buf)
{   
    uint32_t page_addr = start_addr & ~(FLASH_PAGE_SIZE - 1);

    
    for (uint32_t i = 0; i < 1024; i ++)
				{
					*(uint8_t *)(buf + i) = *(uint8_t *)(page_addr + i);	
				}
		
		//I2C_BOOT_ErasePage(start_addr,start_addr+FLASH_PAGE_SIZE-1);
		return 0;
		   
}
uint32_t flash_page_head(uint32_t addr)
{
    if (addr >= FLASH_BASE && addr <= FLASH_END)          /* 主 Flash 区 */
        return FLASH_BASE + ((addr - FLASH_BASE) & ~(PAGE_SIZE - 1));

    if (addr >= DATAFLASH_BASE && addr <= DATAFLASH_END)  /* DataFlash 区 */
        return DATAFLASH_BASE + ((addr - DATAFLASH_BASE) & ~(PAGE_SIZE - 1));
    return 0;  /* 越界返回 0 表示错误 */
}
uint8_t flash_write_4_byte(uint32_t addr,uint32_t value)
{
	uint8_t read_buf[1024]={0};
	uint32_t calc_page_start_head=flash_page_head(addr);
	if(calc_page_start_head==0)
	{
		return 0;
	}
	
	flash_read_1k_and_erase_uint8(calc_page_start_head,&read_buf[0]);
	for(int i=0;i<4;i++)
	{
		read_buf[(addr-calc_page_start_head)+i]=value>>(8*i);//值传递
	}
	
	if(program_flash_1k(calc_page_start_head,read_buf)==FMC_READY)
	{
		return 1;
	}
	else
	{
		return 0;
	}
	
}
