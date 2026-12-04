#ifndef BOOTLOADER_H
#define BOOTLOADER_H

#include "gd32a50x.h"

typedef  void (*pfunction)(void);
#define FIRST   ((uint32_t)0x08006000)

#define PAGE_SIZE               ((uint16_t)0x400)       /* 1K Bytes */
#define APPLICATIONADDRESS2      ((uint32_t)0x08023000)  /* User start code space */
#define APPLICATIONADDRESS1      ((uint32_t)0x08006000)  /* User start code space */
#define TIMERECORDADDRESS      ((uint32_t)0x08005408)  /* User start code space */
#define APP_EXE_FLAG_ADDR       ((uint32_t)0x08005400)//Record the start addr
#define FLASH_BEGIN    0x08000000UL   /* 256 K 首地址 */
#define FLASH_END      0x0803FFFFUL   /* 256 K 末地址 */
#define DATAFLASH_BASE 0x08800000UL
#define DATAFLASH_END  0x0880FFFFUL   /* 64 K 末地址 */
#define FLASH_PAGE_SIZE  0x400UL        /* 1 KB            */
#define CHECK_A_OR_B     ( *(uint32_t*)0x08005400)
//
//#define VERSION  0X0B
#define VERSION        ((CHECK_A_OR_B == 0x08023000UL) ? 0x0B : 0x0A)
#define nvic_offset        ((VERSION == 0x0A) ? 0x08006000 : 0x08023000)
#define JUMP_TIME            1000
#define OTA_OK                0
#define OTA_NO_OK             1
#define SELF_UPGRADE_BACKUP_SOURCE        						(*(volatile uint32_t *)0x08005848)//版本备份的复制源地址，从这里开始复制
	
#define SELF_UPGRADE_VERSION_SIZE        						(*(volatile uint32_t *)0x0800584c)//版本备份的大小
	
//#define SELF_UPGRADE_SUPPORT_MAX_SIZE        						//版本备份所支持的最大size
	
#define SELF_UPGRADE_TARET_SOURCE        						(*(volatile uint32_t *)0x08005850)//版本备份的复制目标地址，复制到这里去

#define SELF_UPGRADE_BACKUP_ENANLE        						(*(volatile uint32_t *)0x08005864)//版本备份功能的使能开关
struct _ST
				{
					uint16_t year;
					uint8_t month;
					uint8_t day;
					uint8_t hour;
					uint8_t minute;
					uint8_t second;
					uint32_t total_bags_pre_cac;
					uint32_t total_bags_transit;
					uint32_t bags_count;
					uint16_t addr_offset;
					uint32_t p_addr;
					uint8_t rxbuffer[256];
					uint8_t flag_of_data_handle;
					uint8_t answer;
					uint32_t answer_start_addr;
					uint32_t  jump;
					uint8_t ota_ok;
					uint8_t version;
				};
extern struct _ST st;
fmc_state_enum I2C_BOOT_ProgramDatatoFlash(uint32_t StartAddress, uint8_t *pData, uint32_t DataNum);
fmc_state_enum I2C_BOOT_ErasePage(uint32_t StartPageAddr, uint32_t EndPageAddr);
fmc_state_enum I2C_BOOT_ProgramDatatoFlash_page(uint32_t StartAddress, uint8_t *pData);
uint16_t I2C_BOOT_GetAddrData(void);
void I2C_BOOT_ExecutiveCommand(uint8_t *pbuffer);
void I2C_BOOT_JumpToApplication(__IO uint32_t Addr);
void jump_to_boot_wait(void);
uint32_t read_flash(uint32_t addr);
fmc_state_enum program_flash_1k(uint32_t StartAddress, uint8_t *pData);
uint8_t flash_read_1k_and_erase_uint8(uint32_t start_addr, uint8_t *buf);
uint8_t flash_read_1k_and_erase_uint16(uint32_t start_addr, uint16_t *buf);
uint8_t flash_read_1k_and_erase_uint32(uint32_t start_addr, uint32_t *buf);
uint32_t start_adr_determine(void);
uint8_t flash_write_a_byte(uint32_t addr,uint8_t value);
				uint8_t flash_write_4_byte(uint32_t addr,uint32_t value);
uint8_t flash_page_erase(uint32_t addr);
uint32_t flash_page_head(uint32_t addr);
uint8_t  read_flash_anylength(uint32_t start, uint8_t *buf, uint32_t read_size);
uint8_t backend_version_self_upgrade(void );
void backup_detect(void);
#endif /* CAN_BOOTLOADER_H */