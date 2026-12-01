#include "ui.h"
#include "ui_PpsCtrl.h"

lv_obj_t * ui_PpsCtrl = NULL;
lv_obj_t * ui_PpsTitle = NULL;
lv_obj_t * ui_PpsStatusBadge = NULL;
lv_obj_t * ui_PpsBackHint = NULL;
lv_obj_t * ui_PpsLiveVolCard = NULL;
lv_obj_t * ui_PpsLiveVolValue = NULL;
lv_obj_t * ui_PpsLiveCurCard = NULL;
lv_obj_t * ui_PpsLiveCurValue = NULL;
lv_obj_t * ui_PpsBtn5V = NULL;
lv_obj_t * ui_PpsBtn5VLabel = NULL;
lv_obj_t * ui_PpsBtn9V = NULL;
lv_obj_t * ui_PpsBtn9VLabel = NULL;
lv_obj_t * ui_PpsBtn12V = NULL;
lv_obj_t * ui_PpsBtn12VLabel = NULL;
lv_obj_t * ui_PpsCapLabel = NULL;
lv_obj_t * ui_PpsVolRow = NULL;
lv_obj_t * ui_PpsVolTitle = NULL;
lv_obj_t * ui_PpsVolSetValue = NULL;
lv_obj_t * ui_PpsCurRow = NULL;
lv_obj_t * ui_PpsCurTitle = NULL;
lv_obj_t * ui_PpsCurSetValue = NULL;
lv_obj_t * ui_PpsOffRow = NULL;
lv_obj_t * ui_PpsOffLabel = NULL;

static void init_live_card(lv_obj_t * card, int32_t x_pos, uint32_t bg_hex, uint32_t border_hex,
                           const char * tag_text, lv_obj_t ** value_label, uint32_t val_hex)
{
    lv_obj_t * tag;

    lv_obj_set_width(card, 109);
    lv_obj_set_height(card, 38);
    lv_obj_set_x(card, x_pos);
    lv_obj_set_y(card, 30);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(card, 8, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(card, lv_color_hex(bg_hex), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(card, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(card, 1, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(card, lv_color_hex(border_hex), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(card, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(card, 8, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(card, 8, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(card, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(card, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    tag = lv_label_create(card);
    lv_obj_set_width(tag, LV_SIZE_CONTENT);
    lv_obj_set_height(tag, LV_SIZE_CONTENT);
    lv_obj_set_align(tag, LV_ALIGN_LEFT_MID);
    lv_label_set_text(tag, tag_text);
    lv_obj_set_style_text_color(tag, lv_color_hex(0x9FB6CC), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(tag, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(tag, &lv_font_montserrat_14, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    *value_label = lv_label_create(card);
    lv_obj_set_width(*value_label, 80);
    lv_obj_set_height(*value_label, LV_SIZE_CONTENT);
    lv_obj_set_align(*value_label, LV_ALIGN_RIGHT_MID);
    lv_label_set_long_mode(*value_label, LV_LABEL_LONG_CLIP);
    lv_label_set_text(*value_label, "--");
    lv_obj_set_style_text_color(*value_label, lv_color_hex(val_hex),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(*value_label, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(*value_label, LV_TEXT_ALIGN_RIGHT,
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(*value_label, &lv_font_montserrat_24,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

static void init_preset_btn(lv_obj_t * btn, lv_obj_t ** label, int32_t x_pos, const char * text)
{
    lv_obj_set_width(btn, 70);
    lv_obj_set_height(btn, 32);
    lv_obj_set_x(btn, x_pos);
    lv_obj_set_y(btn, 74);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(btn, 7, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x162436), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(btn, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(btn, 1, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x263C56), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(btn, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(btn, 2, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(btn, lv_color_hex(0x6CE8BB), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(btn, LV_OPA_TRANSP, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_pad(btn, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(btn, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(btn, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(btn, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(btn, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    *label = lv_label_create(btn);
    lv_obj_set_width(*label, LV_SIZE_CONTENT);
    lv_obj_set_height(*label, LV_SIZE_CONTENT);
    lv_obj_set_align(*label, LV_ALIGN_CENTER);
    lv_label_set_text(*label, text);
    lv_obj_set_style_text_color(*label, lv_color_hex(0xE2EEF9),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(*label, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(*label, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

static void init_pps_step_row(lv_obj_t * row, lv_obj_t ** title_label, lv_obj_t ** value_label,
                              int32_t y_pos, const char * title, const char * init_val)
{
    lv_obj_set_width(row, 224);
    lv_obj_set_height(row, 34);
    lv_obj_set_x(row, 8);
    lv_obj_set_y(row, y_pos);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(row, 8, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x162436), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(row, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(row, 1, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(row, lv_color_hex(0x22364E), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(row, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(row, 2, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(row, lv_color_hex(0x6CE8BB), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(row, LV_OPA_TRANSP, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_pad(row, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(row, 12, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(row, 12, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(row, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(row, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    *title_label = lv_label_create(row);
    lv_obj_set_width(*title_label, LV_SIZE_CONTENT);
    lv_obj_set_height(*title_label, LV_SIZE_CONTENT);
    lv_obj_set_align(*title_label, LV_ALIGN_LEFT_MID);
    lv_label_set_text(*title_label, title);
    lv_obj_set_style_text_color(*title_label, lv_color_hex(0xE2EEF9),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(*title_label, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(*title_label, &ui_font_MeterCn16,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    *value_label = lv_label_create(row);
    lv_obj_set_width(*value_label, LV_SIZE_CONTENT);
    lv_obj_set_height(*value_label, LV_SIZE_CONTENT);
    lv_obj_set_align(*value_label, LV_ALIGN_RIGHT_MID);
    lv_label_set_text(*value_label, init_val);
    lv_obj_set_style_text_color(*value_label, lv_color_hex(0xF1F8FF),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(*value_label, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(*value_label, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}

void ui_PpsCtrl_screen_init(void)
{
    ui_PpsCtrl = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_PpsCtrl, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(ui_PpsCtrl, lv_color_hex(0x0C1622), (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_PpsCtrl, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_PpsCtrl, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_PpsCtrl, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_PpsCtrl, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_PpsCtrl, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 顶部栏：标题 + PD协商状态 + 返回主页提示 */
    ui_PpsTitle = lv_label_create(ui_PpsCtrl);
    lv_obj_set_width(ui_PpsTitle, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_PpsTitle, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_PpsTitle, 10);
    lv_obj_set_y(ui_PpsTitle, 6);
    lv_label_set_text(ui_PpsTitle, "PD诱骗");
    lv_obj_set_style_text_color(ui_PpsTitle, lv_color_hex(0xF1F8FF),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_PpsTitle, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_PpsTitle, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_PpsStatusBadge = lv_label_create(ui_PpsCtrl);
    lv_obj_set_width(ui_PpsStatusBadge, 96);
    lv_obj_set_height(ui_PpsStatusBadge, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_PpsStatusBadge, 74);
    lv_obj_set_y(ui_PpsStatusBadge, 8);
    lv_label_set_long_mode(ui_PpsStatusBadge, LV_LABEL_LONG_CLIP);
    lv_label_set_text(ui_PpsStatusBadge, "WAIT");
    lv_obj_set_style_text_color(ui_PpsStatusBadge, lv_color_hex(0xF4C36A),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_PpsStatusBadge, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_PpsStatusBadge, &lv_font_montserrat_14,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_PpsBackHint = lv_label_create(ui_PpsCtrl);
    lv_obj_set_width(ui_PpsBackHint, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_PpsBackHint, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_PpsBackHint, LV_ALIGN_TOP_RIGHT);
    lv_obj_set_x(ui_PpsBackHint, -10);
    lv_obj_set_y(ui_PpsBackHint, 8);
    lv_label_set_text(ui_PpsBackHint, "B:Meter");
    lv_obj_set_style_text_color(ui_PpsBackHint, lv_color_hex(0x8EA4B8),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_PpsBackHint, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_PpsBackHint, &lv_font_montserrat_14,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* 实时输出电压与电流卡片 */
    ui_PpsLiveVolCard = lv_obj_create(ui_PpsCtrl);
    init_live_card(ui_PpsLiveVolCard, 8, 0x1C2744, 0x2B3B63, "V", &ui_PpsLiveVolValue, 0xF1F8FF);

    ui_PpsLiveCurCard = lv_obj_create(ui_PpsCtrl);
    init_live_card(ui_PpsLiveCurCard, 123, 0x142E38, 0x224B5A, "A", &ui_PpsLiveCurValue, 0x6CE8BB);

    /* 5V / 9V / 12V 三个固定档快捷按钮 */
    ui_PpsBtn5V = lv_obj_create(ui_PpsCtrl);
    init_preset_btn(ui_PpsBtn5V, &ui_PpsBtn5VLabel, 8, "5V");

    ui_PpsBtn9V = lv_obj_create(ui_PpsCtrl);
    init_preset_btn(ui_PpsBtn9V, &ui_PpsBtn9VLabel, 85, "9V");

    ui_PpsBtn12V = lv_obj_create(ui_PpsCtrl);
    init_preset_btn(ui_PpsBtn12V, &ui_PpsBtn12VLabel, 162, "12V");

    /* 源端 PPS 能力提示行 */
    ui_PpsCapLabel = lv_label_create(ui_PpsCtrl);
    lv_obj_set_width(ui_PpsCapLabel, 220);
    lv_obj_set_height(ui_PpsCapLabel, LV_SIZE_CONTENT);
    lv_obj_set_x(ui_PpsCapLabel, 10);
    lv_obj_set_y(ui_PpsCapLabel, 110);
    lv_label_set_long_mode(ui_PpsCapLabel, LV_LABEL_LONG_CLIP);
    lv_label_set_text(ui_PpsCapLabel, "PPS: --");
    lv_obj_set_style_text_color(ui_PpsCapLabel, lv_color_hex(0x8EA4B8),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_PpsCapLabel, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_PpsCapLabel, &lv_font_montserrat_14,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    /* PPS 步进调压 / 调流设置行 */
    ui_PpsVolRow = lv_obj_create(ui_PpsCtrl);
    init_pps_step_row(ui_PpsVolRow, &ui_PpsVolTitle, &ui_PpsVolSetValue, 127, "PPS电压", "- 5.00V +");

    ui_PpsCurRow = lv_obj_create(ui_PpsCtrl);
    init_pps_step_row(ui_PpsCurRow, &ui_PpsCurTitle, &ui_PpsCurSetValue, 166, "PPS电流", "- 1.00A +");

    /* 底部关闭 PD 诱骗并断开 PB10 按钮 */
    ui_PpsOffRow = lv_obj_create(ui_PpsCtrl);
    lv_obj_set_width(ui_PpsOffRow, 224);
    lv_obj_set_height(ui_PpsOffRow, 29);
    lv_obj_set_x(ui_PpsOffRow, 8);
    lv_obj_set_y(ui_PpsOffRow, 205);
    lv_obj_remove_flag(ui_PpsOffRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(ui_PpsOffRow, 8, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui_PpsOffRow, lv_color_hex(0x3D1D24),
                              (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_PpsOffRow, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui_PpsOffRow, 1, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ui_PpsOffRow, lv_color_hex(0x7A3642),
                                  (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(ui_PpsOffRow, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(ui_PpsOffRow, 2, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(ui_PpsOffRow, lv_color_hex(0x6CE8BB),
                                   (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_opa(ui_PpsOffRow, LV_OPA_TRANSP,
                                 (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_pad(ui_PpsOffRow, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(ui_PpsOffRow, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(ui_PpsOffRow, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(ui_PpsOffRow, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(ui_PpsOffRow, 0, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);

    ui_PpsOffLabel = lv_label_create(ui_PpsOffRow);
    lv_obj_set_width(ui_PpsOffLabel, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_PpsOffLabel, LV_SIZE_CONTENT);
    lv_obj_set_align(ui_PpsOffLabel, LV_ALIGN_CENTER);
    lv_label_set_text(ui_PpsOffLabel, "关 PD诱骗 (OFF)");
    lv_obj_set_style_text_color(ui_PpsOffLabel, lv_color_hex(0xFFB8BE),
                                (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(ui_PpsOffLabel, 255, (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui_PpsOffLabel, &ui_font_SettingallCN18,
                               (lv_style_selector_t)LV_PART_MAIN | LV_STATE_DEFAULT);
}
