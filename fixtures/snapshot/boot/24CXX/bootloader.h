#ifndef BOOTLOADER_H
#define BOOTLOADER_H

#include "gd32a50x.h"

typedef  void (*pfunction)(void);
#define FIRST   ((uint32_t)0x08006000)
#define PAGE_SIZE                ((uint16_t)0x400)       /* 1K Bytes */
#define APPLICATIONADDRESS2      ((uint32_t)0x08023000)  /* User start code space */
#define APPLICATIONADDRESS1      ((uint32_t)0x08006000)  /* User start code space */
#define TIMERECORDADDRESS        ((uint32_t)0x08005408)  /* User start code space */
#define APP_EXE_FLAG_ADDR        ((uint32_t)0x08005400)//Record the start addr
#define SECURE_VERIFY_EXE_FLAG_ADDR        ((uint32_t)0x40022068)//Record the start addr
#define FLASH_END      0x0803FFFFUL   /* 256 K 末地址 */
#define FLASH_PAGE_SIZE  0x400UL        // 1 KB    
#define DATAFLASH_BASE 0x08800000UL
#define DATAFLASH_END  0x0880FFFFUL   /* 64 K 末地址 */
#define WAIR_TIME            ( *(uint32_t*)0x080050b4)
#define OTA_OK                0
#define OTA_NO_OK             1

struct _ST
				{
					uint16_t year;
					uint8_t month;
					uint8_t day;
					uint8_t hour;
					uint8_t minute;
					uint8_t second;
					uint32_t  jump;
					uint8_t ota_ok;
					uint32_t cdb_addr;
					uint8_t read_version;
				};
extern struct _ST st;

fmc_state_enum program_flash_1k(uint32_t StartAddress, uint8_t *pData);
fmc_state_enum I2C_BOOT_ErasePage_for_boot(uint32_t StartPageAddr, uint32_t EndPageAddr);
fmc_state_enum I2C_BOOT_ProgramDatatoFlash_page(uint32_t StartAddress, uint8_t *pData);
uint16_t I2C_BOOT_GetAddrData(void);
void I2C_BOOT_JumpToApplication(__IO uint32_t Addr);
uint32_t read_flash(uint32_t addr);
uint8_t flash_write_4_byte(uint32_t addr,uint32_t value);
uint32_t flash_page_head(uint32_t addr);
uint8_t flash_read_1k_and_erase_uint32(uint32_t start_addr, uint32_t *buf);
uint8_t flash_read_1k_and_erase_uint8(uint32_t start_addr, uint8_t *buf);


#endif /* CAN_BOOTLOADER_H */