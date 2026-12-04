#include <string.h>
#include <stddef.h>
#include "bl24c256.h"
#include "control.h"
#include "board_hw_config.h"
#include "log_alarm.h"
#include "log_alarm_inter.h"
#include "life_cnt.h"

typedef char alarm_e2p_log_size_ok[(sizeof(alarm_e2p_log_t) == SINGLE_E2P_ALARM_LOG_LENGTH) ? 1 : -1];
typedef char alarm_detail_reg_size_ok[(sizeof(alarm_detail_reg_m) == 16) ? 1 : -1];
typedef char alarm_detail_reg_ofs_ok[
    (offsetof(error_status_reg_m, alarm_detail) == 0x40U) ? 1 : -1];
typedef char error_status_reg_size_ok[(sizeof(error_status_reg_m) == 256) ? 1 : -1];
typedef char alarm_mask_reg_ofs_ok[
    (offsetof(error_status_reg_m, secondary_alarm_mask_register) == 0x30U) ? 1 : -1];
typedef char scratch_ofs_ok[
    (offsetof(error_status_reg_m, scratch) == 0x50U) ? 1 : -1];

#if ENABLE_SG_UART
#include "sg_fw_upgrade.h"
#include "sg_alarm.h"
#endif

alarm_e2p_log_t alarm_e2p_log_rec = {0};
log_ctrl_t alarm_log_ctrl = {
    .format_version_addr = E2P_ALARM_LOG_FORMAT_VERSION_ADDR,
    .write_pointer_addr = E2P_ALARM_LOG_WRITE_POINTER_ADDR,
    .min_write = MIN_E2P_ALARM_LOG_WRITE,
    .max_write = MAX_E2P_ALARM_LOG_WRITE,
    .single_log_len = SINGLE_E2P_ALARM_LOG_LENGTH,
    .header_len = MIN_E2P_ALARM_LOG_WRITE - E2P_ALARM_LOG_FORMAT_VERSION_ADDR,
    .end_addr = MAX_E2P_ALARM_LOG_WRITE + SINGLE_E2P_ALARM_LOG_LENGTH - 1,
    .upload_log_len = ALARM_LOG_LENGTH
};

static bool alarm_log_allowed(void)
{
#if ENABLE_SG_UART
    if(sg_fw_upgrade_bus_busy()) {
        return false;
    }
#endif
    return true;
}

void init_alarm_log(void)
{
    uint8_t log_header[] = {0x04, 0x07, 0x40, 0x20, 0x40, 0x20, 0x00, 0x00};

    memset(&alarm_e2p_log_rec, 0, sizeof(alarm_e2p_log_t));
    (void)log_header_init(&alarm_log_ctrl, log_header, sizeof(log_header));
}

void alarm_detail_i2c_update(uint8_t source, uint8_t event, uint8_t code, uint8_t severity,
                             uint8_t ch_bitmap, uint32_t snapshot, uint32_t sg_bitmap)
{
    alarm_detail_reg_m *d = &iic1_register_map.error_status_register_map.alarm_detail;

    d->seq = (uint8_t)(d->seq + 1U);
    d->source = source;
    d->event = event;
    d->code = code;
    d->severity = severity;
    d->ch_bitmap = ch_bitmap;
    d->snapshot = snapshot;
    d->sg_bitmap = sg_bitmap;
    d->flags = (uint16_t)(d->flags | ALARM_DETAIL_FLAG_VALID);
}

void alarm_detail_i2c_refresh_flags(void)
{
    alarm_detail_reg_m *d = &iic1_register_map.error_status_register_map.alarm_detail;
    uint16_t flags = (uint16_t)(d->flags & ALARM_DETAIL_FLAG_VALID);
    uint8_t mcu_any;

    mcu_any = (uint8_t)(
        reg_contents.module_primary_alarm_summary_register_1 |
        reg_contents.module_primary_alarm_summary_register_2 |
        reg_contents.module_secondary_comprehensive_temperature_alarm_register |
        reg_contents.module_secondary_input_power_alarm_register |
        reg_contents.module_secondary_internal_power_alarm_register |
        reg_contents.module_secondary_TX_alarm_register |
        reg_contents.module_secondary_RX_alarm_register |
        reg_contents.module_secondary_frame_trigger_signal_alarm_register |
        reg_contents.module_data_operation_failure_secondary_alarm_summary_register);
    if(mcu_any != 0U) {
        flags = (uint16_t)(flags | ALARM_DETAIL_FLAG_MCU_ACTIVE);
    }
#if ENABLE_SG_UART
    if(g_sg_lada_alarm.bitmap != 0U) {
        flags = (uint16_t)(flags | ALARM_DETAIL_FLAG_SG_ACTIVE);
    }
#endif
    d->flags = flags;
}

void write_alarm_log(uint8_t source, uint8_t event, uint8_t code, uint8_t severity,
                     uint8_t ch_bitmap, uint32_t snapshot, uint32_t sg_bitmap)
{
    /* 域控当前态：即使升级占线跳过 E2P，仍刷新 I2C 详情窗 */
    alarm_detail_i2c_update(source, event, code, severity, ch_bitmap, snapshot, sg_bitmap);

    if(alarm_log_allowed() == false) {
        return;
    }

    memset(&alarm_e2p_log_rec, 0, sizeof(alarm_e2p_log_t));
    alarm_e2p_log_rec.magic_num = E2P_MAGIC_NUMBER;
    alarm_e2p_log_rec.Log_type = ALARM_LOG_TYPE;
    alarm_e2p_log_rec.run_time = run_time.real_time;
    alarm_e2p_log_rec.time = run_time.time_ms_count;
    alarm_e2p_log_rec.source = source;
    alarm_e2p_log_rec.event = event;
    alarm_e2p_log_rec.code = code;
    alarm_e2p_log_rec.severity = severity;
    alarm_e2p_log_rec.ch_bitmap = ch_bitmap;
    alarm_e2p_log_rec.snapshot = snapshot;
    alarm_e2p_log_rec.sg_bitmap = sg_bitmap;
    alarm_e2p_log_rec.power_on_cnt = life_cnt_get_power_on();
    alarm_e2p_log_rec.reserved = 0U;

    (void)log_ring_write(&alarm_log_ctrl, (uint8_t *)&alarm_e2p_log_rec, sizeof(alarm_e2p_log_t));
}

static void sg_entry_fill(uint8_t code, const uint8_t *payload, uint16_t plen,
                          uint8_t *severity, uint8_t *ch_bitmap, uint32_t *snapshot)
{
    uint8_t count;
    uint16_t off;
    uint8_t i;

    *severity = 0U;
    *ch_bitmap = 0U;
    *snapshot = 0U;
    if((payload == NULL) || (plen < 5U)) {
        return;
    }

    count = payload[0];
    off = 5U;
    for(i = 0U; i < count; i++) {
        if((uint16_t)(off + 7U) > plen) {
            break;
        }
        if(payload[off] == code) {
            *severity = payload[off + 1U];
            *ch_bitmap = payload[off + 2U];
            *snapshot = ((uint32_t)payload[off + 3U] << 24) |
                        ((uint32_t)payload[off + 4U] << 16) |
                        ((uint32_t)payload[off + 5U] << 8) |
                        (uint32_t)payload[off + 6U];
            return;
        }
        off = (uint16_t)(off + 7U);
    }
}

void write_alarm_log_sg_diff(uint32_t prev_bitmap, uint32_t new_bitmap,
                             const uint8_t *payload, uint16_t plen)
{
    uint32_t changed;
    uint8_t code;
    uint8_t severity;
    uint8_t ch_bitmap;
    uint32_t snapshot;
    uint32_t bit;

    changed = prev_bitmap ^ new_bitmap;
    if(changed == 0U) {
        return;
    }

    for(code = 0U; code <= SG_ALARM_CODE_MAX; code++) {
        bit = (1UL << code);
        if((changed & bit) == 0U) {
            continue;
        }
        sg_entry_fill(code, payload, plen, &severity, &ch_bitmap, &snapshot);
        write_alarm_log(ALARM_SOURCE_SG,
                        ((new_bitmap & bit) != 0U) ? ALARM_EVENT_OCCUR : ALARM_EVENT_CLEAR,
                        code, severity, ch_bitmap, snapshot, new_bitmap);
    }
}

uint16_t get_alarm_log_upload_addr(void)
{
    return get_log_upload_addr(&alarm_log_ctrl);
}

bool alarm_log_read_any_length(uint32_t addr, uint8_t *buf, uint16_t len)
{
    return log_read_any_length(&alarm_log_ctrl, addr, buf, len);
}
