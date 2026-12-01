#ifndef UI_PPSCTRL_H
#define UI_PPSCTRL_H

#ifdef __cplusplus
extern "C" {
#endif

extern void ui_PpsCtrl_screen_init(void);
extern lv_obj_t * ui_PpsCtrl;
extern lv_obj_t * ui_PpsTitle;
extern lv_obj_t * ui_PpsStatusBadge;
extern lv_obj_t * ui_PpsBackHint;
extern lv_obj_t * ui_PpsLiveVolCard;
extern lv_obj_t * ui_PpsLiveVolValue;
extern lv_obj_t * ui_PpsLiveCurCard;
extern lv_obj_t * ui_PpsLiveCurValue;
extern lv_obj_t * ui_PpsBtn5V;
extern lv_obj_t * ui_PpsBtn5VLabel;
extern lv_obj_t * ui_PpsBtn9V;
extern lv_obj_t * ui_PpsBtn9VLabel;
extern lv_obj_t * ui_PpsBtn12V;
extern lv_obj_t * ui_PpsBtn12VLabel;
extern lv_obj_t * ui_PpsCapLabel;
extern lv_obj_t * ui_PpsVolRow;
extern lv_obj_t * ui_PpsVolTitle;
extern lv_obj_t * ui_PpsVolSetValue;
extern lv_obj_t * ui_PpsCurRow;
extern lv_obj_t * ui_PpsCurTitle;
extern lv_obj_t * ui_PpsCurSetValue;
extern lv_obj_t * ui_PpsOffRow;
extern lv_obj_t * ui_PpsOffLabel;

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
