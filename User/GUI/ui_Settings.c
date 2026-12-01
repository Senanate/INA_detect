// This file was based on SquareLine Studio export and refined for InaGUI
// LVGL version: 9.2.2
// Project name: InaGUI

#include "ui.h"
#include "ui_Settings.h"

lv_obj_t * ui_Settings = NULL;
lv_obj_t * ui_SettingsHint = NULL;
lv_obj_t * ui_BrightnessRow = NULL;
lv_obj_t * ui_Label1 = NULL;
lv_obj_t * ui_BrightnessValue = NULL;
lv_obj_t * ui_BrightnessTrack = NULL;
lv_obj_t * ui_BrightnessFill = NULL;
lv_obj_t * ui_BrightnessRow2 = NULL;
lv_obj_t * ui_Label3 = NULL;
lv_obj_t * ui_KeySoundBadge = NULL;
lv_obj_t * ui_KeySoundValue = NULL;
lv_obj_t * ui_BrightnessRow3 = NULL;
lv_obj_t * ui_Label4 = NULL;
lv_obj_t * ui_RefreshValue = NULL;
lv_obj_t * ui_BrightnessRow4 = NULL;
lv_obj_t * ui_Label5 = NULL;
lv_obj_t * ui_RotationValue = NULL;
lv_obj_t * ui_PpsSwitchRow = NULL;
lv_obj_t * ui_PpsSwitchLabel = NULL;
lv_obj_t * ui_PpsSwitchBadge = NULL;
lv_obj_t * ui_PpsSwitchValue = NULL;
lv_obj_t * ui_Label6 = NULL;

static void init_setting_card(lv_obj_t * card, int32_t y_pos)
{
    lv_obj_set_width(card, 224);
    lv_obj_set_height(card, 35);
    lv_obj_set_x(card, 8);
    lv_obj_set_y(card, y_pos);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(card, 8, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x162436), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(card, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(card, 1, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(card, lv_color_hex(0x22364E), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(card, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(card, 2, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(card, lv_color_hex(0x6CE8BB), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(card, LV_OPA_TRANSP, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_pad(card, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(card, 12, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(card, 12, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(card, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(card, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

static void init_row_title(lv_obj_t * label, const char * text, int32_t y_ofs)
{
    lv_obj_set_width(label, LV_SIZE_CONTENT);
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_obj_set_align(label, LV_ALIGN_LEFT_MID);
    lv_obj_set_x(label, 0);
    lv_obj_set_y(label, y_ofs);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(0xE6F0FA), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(label, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(label, &ui_font_SettingallCN18, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

static void init_pill_badge(lv_obj_t * badge, int32_t width)
{
    lv_obj_set_width(badge, width);
    lv_obj_set_height(badge, 22);
    lv_obj_set_align(badge, LV_ALIGN_RIGHT_MID);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(badge, 11, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(badge, lv_color_hex(0x194D3F), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(badge, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(badge, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(badge, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(badge, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(badge, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(badge, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

void ui_Settings_screen_init(void)
{
    lv_obj_t * divider;

    ui_Settings = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_Settings, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_Settings, lv_color_hex(0x0C1622), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_Settings, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_Settings, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_Settings, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_Settings, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_Settings, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 顶部标题栏与操作提示 */
    ui_Label6 = lv_label_create(ui_Settings);
    lv_obj_set_width(ui_Label6, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_Label6, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_Label6, 12);
    lv_obj_set_y(ui_Label6, 6);
    lv_label_set_text(ui_Label6, "设置");
    lv_obj_set_style_text_color(ui_Label6, lv_color_hex(0xF1F8FF), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_Label6, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_Label6, &ui_font_SettingallCN18, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_SettingsHint = lv_label_create(ui_Settings);
    lv_obj_set_width(ui_SettingsHint, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_SettingsHint, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_SettingsHint, LV_ALIGN_TOP_RIGHT);
    lv_obj_set_x(ui_SettingsHint, -12);
    lv_obj_set_y(ui_SettingsHint, 8);
    lv_label_set_text(ui_SettingsHint, "L/R  Y/N  B");
    lv_obj_set_style_text_color(ui_SettingsHint, lv_color_hex(0x6CE8BB),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_SettingsHint, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_SettingsHint, &lv_font_montserrat_14,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    divider = lv_obj_create(ui_Settings);
    lv_obj_set_width(divider, 216);
    lv_obj_set_height(divider, 1);
    lv_obj_set_x(divider, 12);
    lv_obj_set_y(divider, 30);
    lv_obj_remove_flag(divider, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(divider, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(divider, lv_color_hex(0x1E3046), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(divider, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(divider, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 第 1 项：亮度 + 底部细进度条 */
    ui_BrightnessRow = lv_obj_create(ui_Settings);
    init_setting_card(ui_BrightnessRow, 35);

    ui_Label1 = lv_label_create(ui_BrightnessRow);
    init_row_title(ui_Label1, "亮度", -2);

    ui_BrightnessValue = lv_label_create(ui_BrightnessRow);
    lv_obj_set_width(ui_BrightnessValue, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_BrightnessValue, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_BrightnessValue, LV_ALIGN_RIGHT_MID);
    lv_obj_set_x(ui_BrightnessValue, 0);
    lv_obj_set_y(ui_BrightnessValue, -2);
    lv_label_set_text(ui_BrightnessValue, "80%");
    lv_obj_set_style_text_color(ui_BrightnessValue, lv_color_hex(0xF1F8FF),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_BrightnessValue, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_BrightnessValue, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_BrightnessTrack = lv_obj_create(ui_BrightnessRow);
    lv_obj_set_width(ui_BrightnessTrack, 200);
    lv_obj_set_height(ui_BrightnessTrack, 3);
    lv_obj_set_align(ui_BrightnessTrack, LV_ALIGN_BOTTOM_MID);
    lv_obj_set_x(ui_BrightnessTrack, 0);
    lv_obj_set_y(ui_BrightnessTrack, -3);
    lv_obj_remove_flag(ui_BrightnessTrack, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_BrightnessTrack, 2, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_BrightnessTrack, lv_color_hex(0x23364C),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_BrightnessTrack, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui_BrightnessTrack, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_BrightnessTrack, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_BrightnessTrack, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_BrightnessTrack, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_BrightnessTrack, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_BrightnessFill = lv_obj_create(ui_BrightnessTrack);
    lv_obj_set_width(ui_BrightnessFill, 160);
    lv_obj_set_height(ui_BrightnessFill, 3);
    lv_obj_set_align(ui_BrightnessFill, LV_ALIGN_LEFT_MID);
    lv_obj_remove_flag(ui_BrightnessFill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_BrightnessFill, 2, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_BrightnessFill, lv_color_hex(0x6CE8BB),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_BrightnessFill, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui_BrightnessFill, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 第 2 项：按键音 */
    ui_BrightnessRow2 = lv_obj_create(ui_Settings);
    init_setting_card(ui_BrightnessRow2, 75);

    ui_Label3 = lv_label_create(ui_BrightnessRow2);
    init_row_title(ui_Label3, "按键音", 0);

    ui_KeySoundBadge = lv_obj_create(ui_BrightnessRow2);
    init_pill_badge(ui_KeySoundBadge, 54);

    ui_KeySoundValue = lv_label_create(ui_KeySoundBadge);
    lv_obj_set_width(ui_KeySoundValue, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_KeySoundValue, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_KeySoundValue, LV_ALIGN_CENTER);
    lv_label_set_text(ui_KeySoundValue, "ON");
    lv_obj_set_style_text_color(ui_KeySoundValue, lv_color_hex(0x6CE8BB),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_KeySoundValue, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_KeySoundValue, &lv_font_montserrat_14,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 第 3 项：刷新速度 */
    ui_BrightnessRow3 = lv_obj_create(ui_Settings);
    init_setting_card(ui_BrightnessRow3, 115);

    ui_Label4 = lv_label_create(ui_BrightnessRow3);
    init_row_title(ui_Label4, "刷新速度", 0);

    ui_RefreshValue = lv_label_create(ui_BrightnessRow3);
    lv_obj_set_width(ui_RefreshValue, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_RefreshValue, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_RefreshValue, LV_ALIGN_RIGHT_MID);
    lv_label_set_text(ui_RefreshValue, "100 ms");
    lv_obj_set_style_text_color(ui_RefreshValue, lv_color_hex(0x6CE8BB),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_RefreshValue, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_RefreshValue, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 第 4 项：屏幕方向 */
    ui_BrightnessRow4 = lv_obj_create(ui_Settings);
    init_setting_card(ui_BrightnessRow4, 155);

    ui_Label5 = lv_label_create(ui_BrightnessRow4);
    init_row_title(ui_Label5, "屏幕方向", 0);

    ui_RotationValue = lv_label_create(ui_BrightnessRow4);
    lv_obj_set_width(ui_RotationValue, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_RotationValue, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_RotationValue, LV_ALIGN_RIGHT_MID);
    lv_label_set_text(ui_RotationValue, "0度");
    lv_obj_set_style_text_color(ui_RotationValue, lv_color_hex(0x6CE8BB),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_RotationValue, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_RotationValue, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 第 5 项：PD/PPS 诱骗输出开关（开启后跳转到 PPS 调压页面） */
    ui_PpsSwitchRow = lv_obj_create(ui_Settings);
    init_setting_card(ui_PpsSwitchRow, 195);

    ui_PpsSwitchLabel = lv_label_create(ui_PpsSwitchRow);
    init_row_title(ui_PpsSwitchLabel, "PD诱骗开关", 0);

    ui_PpsSwitchBadge = lv_obj_create(ui_PpsSwitchRow);
    init_pill_badge(ui_PpsSwitchBadge, 64);
    lv_obj_set_style_bg_color(ui_PpsSwitchBadge, lv_color_hex(0x233245),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_PpsSwitchValue = lv_label_create(ui_PpsSwitchBadge);
    lv_obj_set_width(ui_PpsSwitchValue, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_PpsSwitchValue, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_PpsSwitchValue, LV_ALIGN_CENTER);
    lv_label_set_text(ui_PpsSwitchValue, "OFF");
    lv_obj_set_style_text_color(ui_PpsSwitchValue, lv_color_hex(0x8EA4B8),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_PpsSwitchValue, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_PpsSwitchValue, &lv_font_montserrat_14,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}
