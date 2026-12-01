#include "measurement_view.h"
#include "ui.h"
#include "ui_Settings.h"
#include "ui_PpsCtrl.h"
#include "gate.h"
#include "lv_port_disp.h"
#include "main.h"

#define BRIGHTNESS_MIN_PERCENT   10U
#define BRIGHTNESS_MAX_PERCENT   100U
#define BRIGHTNESS_STEP_PERCENT  10U

#define PPS_VOL_DEFAULT_MV       5000U
#define PPS_VOL_MIN_FALLBACK_MV  3300U
#define PPS_VOL_MAX_FALLBACK_MV  21000U
#define PPS_VOL_CLICK_STEP_MV    100U
#define PPS_VOL_REPEAT_STEP_MV   500U
#define PPS_VOL_QUANT_MV         20U

#define PPS_CUR_DEFAULT_MA       1000U
#define PPS_CUR_MIN_MA           100U
#define PPS_CUR_MAX_FALLBACK_MA  5000U
#define PPS_CUR_CLICK_STEP_MA    50U
#define PPS_CUR_REPEAT_STEP_MA   250U
#define PPS_CUR_QUANT_MA         50U

#define PPS_REPEAT_SEND_MS       300U
#define PPS_COMMIT_SETTLE_MS     150U

enum
{
    SETTING_BRIGHTNESS = 0,
    SETTING_KEY_SOUND,
    SETTING_REFRESH,
    SETTING_ROTATION,
    SETTING_PPS_SWITCH,
    SETTING_COUNT
};

enum
{
    PPS_ITEM_5V = 0,
    PPS_ITEM_9V,
    PPS_ITEM_12V,
    PPS_ITEM_PPS_VOL,
    PPS_ITEM_PPS_CUR,
    PPS_ITEM_OFF,
    PPS_ITEM_COUNT
};

static const uint32_t refresh_intervals_ms[] = {100U, 250U, 500U};
static lv_obj_t * setting_rows[SETTING_COUNT];
static lv_obj_t * pps_items[PPS_ITEM_COUNT];
static uint8_t selected_setting = SETTING_BRIGHTNESS;
static uint8_t selected_pps_item = PPS_ITEM_PPS_VOL;
static uint8_t brightness_percent = LCD_DEFAULT_BACKLIGHT_PERCENT;
static bool key_sound_enabled = true;
static uint8_t refresh_index = 0U;

static bool pps_switch_on = false;
static pd_req_mode_t pps_req_mode = PD_REQ_MODE_PPS;
static uint16_t pps_fixed_mv = 5000U;
static uint16_t pps_set_mv = PPS_VOL_DEFAULT_MV;
static uint16_t pps_set_ma = PPS_CUR_DEFAULT_MA;
static pd_display_data_t cached_pd_data = {
    .state = PD_DISPLAY_OFF,
    .enabled = false,
    .pps_supported = false,
    .fixed_mask = 0U,
    .active_mode = PD_REQ_MODE_PPS,
    .negotiated_mv = 0U,
    .negotiated_ma = 0U,
    .target_mv = PPS_VOL_DEFAULT_MV,
    .target_ma = PPS_CUR_DEFAULT_MA,
    .pps_min_mv = 0U,
    .pps_max_mv = 0U,
    .pps_max_ma = 0U
};

static bool pps_commit_pending = false;
static uint32_t pps_last_edit_tick = 0U;
static uint32_t pps_last_send_tick = 0U;

/* 读数或状态未变化时跳过写入，减少标签重绘。 */
static void update_label(lv_obj_t * label, const char * text)
{
    if (lv_strcmp(lv_label_get_text(label), text) != 0)
    {
        lv_label_set_text(label, text);
    }
}

/* 描边和卡片底色同时指示焦点行，改变属性不触发父容器重排。 */
static void update_settings_focus(void)
{
    for (uint8_t i = 0U; i < SETTING_COUNT; i++)
    {
        bool focused = (i == selected_setting);
        lv_obj_set_style_outline_opa(setting_rows[i],
                                     focused ? LV_OPA_COVER : LV_OPA_TRANSP,
                                     LV_PART_MAIN);
        lv_obj_set_style_bg_color(setting_rows[i],
                                  lv_color_hex(focused ? 0x1D324B : 0x162436),
                                  LV_PART_MAIN);
    }
}

static void update_settings_pd_badge(const pd_display_data_t * pd_data)
{
    const char * text = "OFF";
    uint32_t bg_hex = 0x233245;
    uint32_t fg_hex = 0x8EA4B8;

    if (pps_switch_on)
    {
        switch (pd_data->state)
        {
            case PD_DISPLAY_PPS_READY:
            case PD_DISPLAY_FIXED_READY:
                text = "ON";
                bg_hex = 0x194D3F;
                fg_hex = 0x6CE8BB;
                break;
            case PD_DISPLAY_ERROR:
            case PD_DISPLAY_REJECTED:
                text = "ERR";
                bg_hex = 0x4E1E26;
                fg_hex = 0xFF858E;
                break;
            case PD_DISPLAY_OFF:
                text = "WAIT";
                bg_hex = 0x4B3915;
                fg_hex = 0xF4C36A;
                break;
            default:
                text = "WAIT";
                bg_hex = 0x4B3915;
                fg_hex = 0xF4C36A;
                break;
        }
    }

    update_label(ui_PpsSwitchValue, text);
    lv_obj_set_style_bg_color(ui_PpsSwitchBadge, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_text_color(ui_PpsSwitchValue, lv_color_hex(fg_hex), LV_PART_MAIN);
}

/* 用固件当前的设置值更新指定设置行。 */
static void update_setting_value(uint8_t setting)
{
    switch (setting)
    {
        case SETTING_BRIGHTNESS:
            lv_label_set_text_fmt(ui_BrightnessValue, "%u%%", (unsigned int)brightness_percent);
            lv_obj_set_width(ui_BrightnessFill, (int32_t)(brightness_percent * 2U));
            break;
        case SETTING_KEY_SOUND:
            update_label(ui_KeySoundValue, key_sound_enabled ? "ON" : "OFF");
            lv_obj_set_style_bg_color(ui_KeySoundBadge,
                                      lv_color_hex(key_sound_enabled ? 0x194D3F : 0x233245),
                                      LV_PART_MAIN);
            lv_obj_set_style_text_color(ui_KeySoundValue,
                                        lv_color_hex(key_sound_enabled ? 0x6CE8BB : 0x8EA4B8),
                                        LV_PART_MAIN);
            break;
        case SETTING_REFRESH:
            lv_label_set_text_fmt(ui_RefreshValue, "%lu ms",
                                  (unsigned long)MeasurementView_RefreshIntervalMs());
            break;
        case SETTING_ROTATION:
            lv_label_set_text_fmt(ui_RotationValue, "%u度", (unsigned int)lv_port_disp_rotation());
            break;
        case SETTING_PPS_SWITCH:
            update_settings_pd_badge(&cached_pd_data);
            break;
    }
}

static void update_pps_focus(void)
{
    for (uint8_t i = 0U; i < PPS_ITEM_COUNT; i++)
    {
        bool focused = (i == selected_pps_item);
        lv_obj_set_style_outline_opa(pps_items[i],
                                     focused ? LV_OPA_COVER : LV_OPA_TRANSP,
                                     LV_PART_MAIN);
        if (i == PPS_ITEM_PPS_VOL || i == PPS_ITEM_PPS_CUR)
        {
            lv_obj_set_style_bg_color(pps_items[i],
                                      lv_color_hex(focused ? 0x1D324B : 0x162436),
                                      LV_PART_MAIN);
        }
        else if (i == PPS_ITEM_OFF)
        {
            lv_obj_set_style_bg_color(pps_items[i],
                                      lv_color_hex(focused ? 0x562630 : 0x3D1D24),
                                      LV_PART_MAIN);
        }
    }
}

static void update_pps_target_labels(const pd_display_data_t * pd_data)
{
    char buf[20];
    bool cap_known = (pd_data != NULL) && (pd_data->state >= PD_DISPLAY_SOURCE_CAP);
    bool pps_ready = (pd_data != NULL) && (pd_data->state == PD_DISPLAY_PPS_READY);
    bool pps_dimmed = cap_known && !pd_data->pps_supported;
    uint32_t val_hex = pps_ready ? 0x6CE8BB : (pps_dimmed ? 0x566B80 : 0xF1F8FF);

    lv_snprintf(buf, sizeof(buf), "- %lu.%02luV +",
                (unsigned long)(pps_set_mv / 1000U),
                (unsigned long)((pps_set_mv % 1000U) / 10U));
    update_label(ui_PpsVolSetValue, buf);
    lv_obj_set_style_text_color(ui_PpsVolSetValue, lv_color_hex(val_hex), LV_PART_MAIN);

    lv_snprintf(buf, sizeof(buf), "- %lu.%02luA +",
                (unsigned long)(pps_set_ma / 1000U),
                (unsigned long)((pps_set_ma % 1000U) / 10U));
    update_label(ui_PpsCurSetValue, buf);
    lv_obj_set_style_text_color(ui_PpsCurSetValue, lv_color_hex(val_hex), LV_PART_MAIN);
}

static void update_preset_btn_style(lv_obj_t * btn, lv_obj_t * label,
                                    bool supported, bool cap_known, bool active)
{
    uint32_t bg_hex = 0x162436;
    uint32_t border_hex = 0x263C56;
    uint32_t text_hex = 0xE2EEF9;

    if (active)
    {
        bg_hex = 0x1A5243;
        border_hex = 0x6CE8BB;
        text_hex = 0xF1F8FF;
    }
    else if (cap_known && !supported)
    {
        bg_hex = 0x111B28;
        border_hex = 0x1C2B3E;
        text_hex = 0x566B80;
    }

    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_border_color(btn, lv_color_hex(border_hex), LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(text_hex), LV_PART_MAIN);
}

static void update_pps_controls(const pd_display_data_t * pd_data)
{
    bool cap_known = (pd_data != NULL) && (pd_data->state >= PD_DISPLAY_SOURCE_CAP);
    bool fixed_ready = (pd_data != NULL) && (pd_data->state == PD_DISPLAY_FIXED_READY);

    update_preset_btn_style(ui_PpsBtn5V, ui_PpsBtn5VLabel,
                            (pd_data->fixed_mask & PD_FIXED_5V_BIT) != 0U,
                            cap_known,
                            fixed_ready && pd_data->negotiated_mv == 5000U);
    update_preset_btn_style(ui_PpsBtn9V, ui_PpsBtn9VLabel,
                            (pd_data->fixed_mask & PD_FIXED_9V_BIT) != 0U,
                            cap_known,
                            fixed_ready && pd_data->negotiated_mv == 9000U);
    update_preset_btn_style(ui_PpsBtn12V, ui_PpsBtn12VLabel,
                            (pd_data->fixed_mask & PD_FIXED_12V_BIT) != 0U,
                            cap_known,
                            fixed_ready && pd_data->negotiated_mv == 12000U);

    if (!cap_known)
    {
        update_label(ui_PpsCapLabel, "CAP: WAIT SOURCE");
        lv_obj_set_style_text_color(ui_PpsCapLabel, lv_color_hex(0x8EA4B8), LV_PART_MAIN);
    }
    else if (pd_data->pps_supported)
    {
        char cap_text[32];
        lv_snprintf(cap_text, sizeof(cap_text), "PPS %lu.%01lu-%lu.%01luV %lu.%01luA",
                    (unsigned long)(pd_data->pps_min_mv / 1000U),
                    (unsigned long)((pd_data->pps_min_mv % 1000U) / 100U),
                    (unsigned long)(pd_data->pps_max_mv / 1000U),
                    (unsigned long)((pd_data->pps_max_mv % 1000U) / 100U),
                    (unsigned long)(pd_data->pps_max_ma / 1000U),
                    (unsigned long)((pd_data->pps_max_ma % 1000U) / 100U));
        update_label(ui_PpsCapLabel, cap_text);
        lv_obj_set_style_text_color(ui_PpsCapLabel, lv_color_hex(0x6CE8BB), LV_PART_MAIN);
    }
    else
    {
        update_label(ui_PpsCapLabel, "FIX ONLY (NO PPS)");
        lv_obj_set_style_text_color(ui_PpsCapLabel, lv_color_hex(0xF4C36A), LV_PART_MAIN);
    }

    update_pps_target_labels(pd_data);
}

static void send_pd_target(pd_req_mode_t mode, uint16_t mv, uint16_t ma)
{
    pd_cmd_t cmd = {
        .type = PD_CMD_SET_TARGET,
        .enabled = true,
        .mode = mode,
        .target_mv = mv,
        .target_ma = ma
    };
    pps_last_send_tick = lv_tick_get();
    (void)PD_SendCommand(&cmd);
}

static void send_pd_enable(bool enable)
{
    pd_cmd_t cmd = {
        .type = PD_CMD_SET_ENABLE,
        .enabled = enable,
        .mode = pps_req_mode,
        .target_mv = (pps_req_mode == PD_REQ_MODE_FIXED) ? pps_fixed_mv : pps_set_mv,
        .target_ma = pps_set_ma
    };

    pps_switch_on = enable;
    pps_commit_pending = false;

    /* 开启前先同步当前界面设定目标，使首次协商直接按目标执行。 */
    if (enable)
    {
        send_pd_target(cmd.mode, cmd.target_mv, cmd.target_ma);
    }
    (void)PD_SendCommand(&cmd);
}

static void flush_pending_pps_commit(void)
{
    if (pps_commit_pending && pps_switch_on)
    {
        uint16_t mv = (pps_req_mode == PD_REQ_MODE_FIXED) ? pps_fixed_mv : pps_set_mv;
        pps_commit_pending = false;
        send_pd_target(pps_req_mode, mv, pps_set_ma);
    }
}

void MeasurementView_Init(void)
{
    ui_Settings_screen_init();
    ui_PpsCtrl_screen_init();

    setting_rows[SETTING_BRIGHTNESS] = ui_BrightnessRow;
    setting_rows[SETTING_KEY_SOUND]  = ui_BrightnessRow2;
    setting_rows[SETTING_REFRESH]    = ui_BrightnessRow3;
    setting_rows[SETTING_ROTATION]   = ui_BrightnessRow4;
    setting_rows[SETTING_PPS_SWITCH] = ui_PpsSwitchRow;

    for (uint8_t i = 0U; i < SETTING_COUNT; i++)
    {
        update_setting_value(i);
    }
    update_settings_focus();

    pps_items[PPS_ITEM_5V]      = ui_PpsBtn5V;
    pps_items[PPS_ITEM_9V]      = ui_PpsBtn9V;
    pps_items[PPS_ITEM_12V]     = ui_PpsBtn12V;
    pps_items[PPS_ITEM_PPS_VOL] = ui_PpsVolRow;
    pps_items[PPS_ITEM_PPS_CUR] = ui_PpsCurRow;
    pps_items[PPS_ITEM_OFF]     = ui_PpsOffRow;
    update_pps_controls(&cached_pd_data);
    update_pps_focus();

    /* 测量页的导出布局未包含实体按键提示，在右下角补一个标签。 */
    lv_obj_t * hint = lv_label_create(ui_Meter);
    if (hint == NULL)
    {
        Error_Handler();
    }
    lv_label_set_text_static(hint, "B Settings");
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x6CE8BB), LV_PART_MAIN);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
}

static bool handle_settings_key(const key_event_t * event)
{
    bool click = event->type == KEY_EVT_CLICK;

    if (click && (event->id == KEY_ID_L || event->id == KEY_ID_R))
    {
        uint8_t step = event->id == KEY_ID_R ? 1U : SETTING_COUNT - 1U;
        selected_setting = (selected_setting + step) % SETTING_COUNT;
        update_settings_focus();
        return true;
    }

    if (event->id != KEY_ID_Y && event->id != KEY_ID_N)
    {
        return false;
    }

    bool brightness_hold = selected_setting == SETTING_BRIGHTNESS &&
                           (event->type == KEY_EVT_LONG || event->type == KEY_EVT_REPEAT);
    if (!click && !brightness_hold)
    {
        return false;
    }

    bool increase = event->id == KEY_ID_Y;
    switch (selected_setting)
    {
        case SETTING_BRIGHTNESS:
            if (increase && brightness_percent < BRIGHTNESS_MAX_PERCENT)
            {
                brightness_percent += BRIGHTNESS_STEP_PERCENT;
            }
            else if (!increase && brightness_percent > BRIGHTNESS_MIN_PERCENT)
            {
                brightness_percent -= BRIGHTNESS_STEP_PERCENT;
            }
            lv_port_disp_set_backlight(brightness_percent);
            break;
        case SETTING_KEY_SOUND:
            key_sound_enabled = increase;
            break;
        case SETTING_REFRESH:
        {
            const uint8_t count = sizeof(refresh_intervals_ms) / sizeof(refresh_intervals_ms[0]);
            uint8_t step = increase ? 1U : count - 1U;
            refresh_index = (refresh_index + step) % count;
            break;
        }
        case SETTING_ROTATION:
        {
            uint16_t step = increase ? 90U : 270U;
            uint16_t degrees = (lv_port_disp_rotation() + step) % 360U;
            if (!lv_port_disp_set_rotation(degrees))
            {
                update_label(ui_RotationValue, "SPI ERR");
                return true;
            }
            break;
        }
        case SETTING_PPS_SWITCH:
            if (increase)
            {
                if (!pps_switch_on)
                {
                    send_pd_enable(true);
                }
                update_setting_value(SETTING_PPS_SWITCH);
                update_pps_controls(&cached_pd_data);
                update_pps_focus();
                lv_screen_load(ui_PpsCtrl);
                return true;
            }
            else
            {
                send_pd_enable(false);
            }
            break;
    }

    update_setting_value(selected_setting);
    return true;
}

static uint16_t step_clamp_u16(uint16_t cur, bool inc, uint16_t step,
                               uint16_t min_val, uint16_t max_val, uint16_t quant)
{
    uint32_t next = cur;
    if (inc)
    {
        next = (uint32_t)cur + step;
        if (next > max_val)
        {
            next = max_val;
        }
    }
    else
    {
        next = (cur > min_val + step) ? (uint32_t)cur - step : min_val;
    }

    next = (next / quant) * quant;
    if (next < min_val)
    {
        next = min_val;
    }
    if (next > max_val)
    {
        next = max_val;
    }
    return (uint16_t)next;
}

static bool adjust_pps_step_param(uint16_t * value, bool inc, bool click,
                                  uint16_t click_step, uint16_t repeat_step,
                                  uint16_t min_val, uint16_t max_val, uint16_t quant)
{
    uint16_t step = click ? click_step : repeat_step;
    *value = step_clamp_u16(*value, inc, step, min_val, max_val, quant);
    pps_req_mode = PD_REQ_MODE_PPS;
    update_pps_target_labels(&cached_pd_data);

    if (click)
    {
        pps_commit_pending = false;
        send_pd_target(PD_REQ_MODE_PPS, pps_set_mv, pps_set_ma);
    }
    else
    {
        uint32_t now = lv_tick_get();
        pps_last_edit_tick = now;
        if ((uint32_t)(now - pps_last_send_tick) >= PPS_REPEAT_SEND_MS)
        {
            pps_commit_pending = false;
            send_pd_target(PD_REQ_MODE_PPS, pps_set_mv, pps_set_ma);
        }
        else
        {
            pps_commit_pending = true;
        }
    }
    return true;
}

static bool handle_pps_ctrl_key(const key_event_t * event)
{
    bool click = event->type == KEY_EVT_CLICK;

    if (click && (event->id == KEY_ID_L || event->id == KEY_ID_R))
    {
        flush_pending_pps_commit();
        uint8_t step = event->id == KEY_ID_R ? 1U : PPS_ITEM_COUNT - 1U;
        selected_pps_item = (selected_pps_item + step) % PPS_ITEM_COUNT;
        update_pps_focus();
        return true;
    }

    if (event->id != KEY_ID_Y && event->id != KEY_ID_N)
    {
        return false;
    }

    bool hold = (selected_pps_item == PPS_ITEM_PPS_VOL || selected_pps_item == PPS_ITEM_PPS_CUR) &&
                (event->type == KEY_EVT_LONG || event->type == KEY_EVT_REPEAT);
    if (!click && !hold)
    {
        return false;
    }

    bool inc = (event->id == KEY_ID_Y);
    switch (selected_pps_item)
    {
        case PPS_ITEM_5V:
        case PPS_ITEM_9V:
        case PPS_ITEM_12V:
            if (!inc)
            {
                return false;
            }
            pps_req_mode = PD_REQ_MODE_FIXED;
            if (selected_pps_item == PPS_ITEM_5V)
            {
                pps_fixed_mv = 5000U;
            }
            else if (selected_pps_item == PPS_ITEM_9V)
            {
                pps_fixed_mv = 9000U;
            }
            else
            {
                pps_fixed_mv = 12000U;
            }
            pps_commit_pending = false;
            send_pd_target(PD_REQ_MODE_FIXED, pps_fixed_mv, pps_set_ma);
            update_pps_controls(&cached_pd_data);
            return true;

        case PPS_ITEM_PPS_VOL:
        {
            uint16_t min_mv = (cached_pd_data.pps_supported && cached_pd_data.pps_min_mv >= 3000U)
                              ? cached_pd_data.pps_min_mv : PPS_VOL_MIN_FALLBACK_MV;
            uint16_t max_mv = (cached_pd_data.pps_supported && cached_pd_data.pps_max_mv >= min_mv)
                              ? cached_pd_data.pps_max_mv : PPS_VOL_MAX_FALLBACK_MV;
            return adjust_pps_step_param(&pps_set_mv, inc, click,
                                         PPS_VOL_CLICK_STEP_MV, PPS_VOL_REPEAT_STEP_MV,
                                         min_mv, max_mv, PPS_VOL_QUANT_MV);
        }

        case PPS_ITEM_PPS_CUR:
        {
            uint16_t max_ma = (cached_pd_data.pps_supported && cached_pd_data.pps_max_ma >= PPS_CUR_MIN_MA)
                              ? cached_pd_data.pps_max_ma : PPS_CUR_MAX_FALLBACK_MA;
            return adjust_pps_step_param(&pps_set_ma, inc, click,
                                         PPS_CUR_CLICK_STEP_MA, PPS_CUR_REPEAT_STEP_MA,
                                         PPS_CUR_MIN_MA, max_ma, PPS_CUR_QUANT_MA);
        }

        case PPS_ITEM_OFF:
            send_pd_enable(false);
            update_setting_value(SETTING_PPS_SWITCH);
            lv_screen_load(ui_Settings);
            return true;
    }

    return false;
}

bool MeasurementView_HandleKey(const key_event_t * event)
{
    lv_obj_t * active = lv_screen_active();
    bool click = event->type == KEY_EVT_CLICK;

    /* B 键切页：PPS 关闭时在主页与设置页切换；开启时在主页->设置->PPS 控制页间循环。 */
    if (click && event->id == KEY_ID_B)
    {
        if (active == ui_Meter)
        {
            lv_screen_load(ui_Settings);
        }
        else if (active == ui_Settings)
        {
            lv_screen_load(pps_switch_on ? ui_PpsCtrl : ui_Meter);
        }
        else
        {
            flush_pending_pps_commit();
            lv_screen_load(ui_Meter);
        }
        return true;
    }

    if (active == ui_Settings)
    {
        return handle_settings_key(event);
    }
    if (active == ui_PpsCtrl)
    {
        return handle_pps_ctrl_key(event);
    }
    return false;
}

void MeasurementView_Tick(void)
{
    if (pps_commit_pending && pps_switch_on &&
        (uint32_t)(lv_tick_get() - pps_last_edit_tick) >= PPS_COMMIT_SETTLE_MS)
    {
        flush_pending_pps_commit();
    }
}

bool MeasurementView_KeySoundEnabled(void)
{
    return key_sound_enabled;
}

uint32_t MeasurementView_RefreshIntervalMs(void)
{
    return refresh_intervals_ms[refresh_index];
}

/* 先按倍数四舍五入，再用整数格式化，兼容 LV_USE_FLOAT=0。 */
static void update_reading_scaled(lv_obj_t * label, float value, uint32_t scale, const char * fmt)
{
    char text[16];
    float absolute_value = value < 0.0f ? -value : value;
    uint32_t scaled = (uint32_t)(absolute_value * (float)scale + 0.5f);

    lv_snprintf(text, sizeof(text), fmt,
                value < 0.0f && scaled != 0U ? "-" : "",
                (unsigned long)(scaled / scale),
                (unsigned long)(scaled % scale));
    update_label(label, text);
}

static void update_reading(lv_obj_t * label, float value)
{
    update_reading_scaled(label, value, 1000U, "%s%lu.%03lu");
}

static void update_reading_2dec(lv_obj_t * label, float value)
{
    update_reading_scaled(label, value, 100U, "%s%lu.%02lu");
}

/* 主页顶部的 PD 状态与合约电压展示。 */
static void update_meter_pd_status(pd_display_data_t pd_data)
{
    const char * pd_text;

    switch (pd_data.state)
    {
        case PD_DISPLAY_OFF:         pd_text = "PD: OFF"; break;
        case PD_DISPLAY_CC_ATTACHED: pd_text = "CC OK"; break;
        case PD_DISPLAY_SOURCE_CAP:  pd_text = "PD CAP"; break;
        case PD_DISPLAY_REQUESTING:  pd_text = "PD REQ"; break;
        case PD_DISPLAY_FIXED_READY: pd_text = "FIX OK"; break;
        case PD_DISPLAY_PPS_READY:   pd_text = "PPS OK"; break;
        case PD_DISPLAY_REJECTED:    pd_text = "PD REJ"; break;
        case PD_DISPLAY_ERROR:       pd_text = "PD ERR"; break;
        default:                     pd_text = "PD: WAIT"; break;
    }
    update_label(ui_PdSignalValue, pd_text);

    if ((pd_data.state == PD_DISPLAY_PPS_READY ||
         pd_data.state == PD_DISPLAY_FIXED_READY ||
         pd_data.state == PD_DISPLAY_REJECTED) &&
        pd_data.negotiated_mv >= 1000U)
    {
        char text[12];
        if (pd_data.active_mode == PD_REQ_MODE_FIXED)
        {
            lv_snprintf(text, sizeof(text), "FIX %luV",
                        (unsigned long)(pd_data.negotiated_mv / 1000U));
        }
        else
        {
            lv_snprintf(text, sizeof(text), "%lu.%02luV",
                        (unsigned long)(pd_data.negotiated_mv / 1000U),
                        (unsigned long)((pd_data.negotiated_mv % 1000U) / 10U));
        }
        update_label(ui_PdVoltageValue, text);
    }
    else
    {
        update_label(ui_PdVoltageValue, "--");
    }
}

static void update_pps_ctrl_view(measurement_t measurement, pd_display_data_t pd_data)
{
    char status_text[20];
    uint32_t status_color = 0xF4C36A;

    if (measurement.status == MEASUREMENT_VALID)
    {
        update_reading_2dec(ui_PpsLiveVolValue, measurement.voltage_v);
        update_reading(ui_PpsLiveCurValue, measurement.current_a);
    }
    else
    {
        update_label(ui_PpsLiveVolValue, "--");
        update_label(ui_PpsLiveCurValue, "--");
    }

    switch (pd_data.state)
    {
        case PD_DISPLAY_OFF:
            if (pps_switch_on)
            {
                lv_snprintf(status_text, sizeof(status_text), "WAIT");
            }
            else
            {
                lv_snprintf(status_text, sizeof(status_text), "OFF");
                status_color = 0x8EA4B8;
            }
            break;
        case PD_DISPLAY_CC_ATTACHED:
            lv_snprintf(status_text, sizeof(status_text), "CC OK");
            break;
        case PD_DISPLAY_SOURCE_CAP:
            lv_snprintf(status_text, sizeof(status_text), "PD CAP");
            break;
        case PD_DISPLAY_REQUESTING:
            lv_snprintf(status_text, sizeof(status_text), "PD REQ");
            break;
        case PD_DISPLAY_FIXED_READY:
            lv_snprintf(status_text, sizeof(status_text), "FIX %luV",
                        (unsigned long)(pd_data.negotiated_mv / 1000U));
            status_color = 0x6CE8BB;
            break;
        case PD_DISPLAY_PPS_READY:
            lv_snprintf(status_text, sizeof(status_text), "PPS %lu.%02luV",
                        (unsigned long)(pd_data.negotiated_mv / 1000U),
                        (unsigned long)((pd_data.negotiated_mv % 1000U) / 10U));
            status_color = 0x6CE8BB;
            break;
        case PD_DISPLAY_REJECTED:
            lv_snprintf(status_text, sizeof(status_text), "NO CAP/REJ");
            status_color = 0xFF858E;
            break;
        case PD_DISPLAY_ERROR:
            lv_snprintf(status_text, sizeof(status_text), "PD ERR");
            status_color = 0xFF858E;
            break;
        default:
            lv_snprintf(status_text, sizeof(status_text), "WAIT");
            break;
    }

    update_label(ui_PpsStatusBadge, status_text);
    lv_obj_set_style_text_color(ui_PpsStatusBadge, lv_color_hex(status_color), LV_PART_MAIN);
    update_pps_controls(&pd_data);
}

void MeasurementView_Update(measurement_t measurement, pd_display_data_t pd_data)
{
    lv_obj_t * active = lv_screen_active();
    cached_pd_data = pd_data;

    if (active == ui_Settings)
    {
        update_settings_pd_badge(&pd_data);
        return;
    }

    if (active == ui_PpsCtrl)
    {
        update_pps_ctrl_view(measurement, pd_data);
        return;
    }

    const char * status_text;
    const char * range_text;

    switch (measurement.status)
    {
        case MEASUREMENT_VALID:       status_text = "UNCALIBRATED"; break;
        case MEASUREMENT_ADC_LIMIT:   status_text = "ADC SATURATED"; break;
        case MEASUREMENT_ADC_TIMEOUT: status_text = "ADC TIMEOUT"; break;
        case MEASUREMENT_ADC_ERROR:   status_text = "ADC ERROR"; break;
        case MEASUREMENT_SWITCHING:   status_text = "SWITCHING RANGE"; break;
        default:                      status_text = "WAITING FOR ADC"; break;
    }

    if (measurement.status == MEASUREMENT_VALID)
    {
        update_reading(ui_PowerValue, measurement.power_w);
        update_reading(ui_VoltageValue, measurement.voltage_v);
        update_reading(ui_CurrentValue, measurement.current_a);
    }
    else
    {
        update_label(ui_PowerValue, "--");
        update_label(ui_VoltageValue, "--");
        update_label(ui_CurrentValue, "--");
    }
    update_label(ui_MeasurementStatus, status_text);
    update_meter_pd_status(pd_data);

    /* 从测量快照取物理挡位，和同一快照中的读数、状态一起显示。 */
    switch (measurement.range)
    {
        case HIGH_CUR: range_text = "HIGH"; break;
        case MID_CUR:  range_text = "MID"; break;
        case LOW_CUR:  range_text = "LOW"; break;
        default:       range_text = "--"; break;
    }

    update_label(ui_Range, range_text);
}
