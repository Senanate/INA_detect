#ifndef MEASUREMENT_VIEW_H
#define MEASUREMENT_VIEW_H

#include "key.h"
#include "measurement.h"
#include "User_Tasks.h"

/**
 * @brief 创建 SquareLine 设置页与 PPS 控制页，绑定高亮项并同步初始值。
 * @note 在 ui_init() 后由 GUI 任务调用一次。主页提示创建失败时进入 Error_Handler()。
 */
void MeasurementView_Init(void);

/**
 * @brief 由 GUI 任务处理来自按键队列的事件。
 * @param event 调用方提供的按键事件，须为有效指针。
 * @return 事件被页面处理时返回 true，可用于触发按键音。忽略的事件返回 false。
 */
bool MeasurementView_HandleKey(const key_event_t *event);

/**
 * @brief 周期处理延迟提交（如长按连续调压松手后下发最终目标），由 GUI 任务每次循环调用。
 */
void MeasurementView_Tick(void);

/** @return 按键音开启时返回 true，关闭时返回 false。由 GUI 任务读取。 */
bool MeasurementView_KeySoundEnabled(void);

/** @return 测量主页与控制页读取快照的时间间隔，单位为毫秒。 */
uint32_t MeasurementView_RefreshIntervalMs(void);

/**
 * @brief 更新当前激活页面的测量读数与 PD 状态。须在 ui_init() 后由 GUI 任务调用。
 * @param measurement 本次采样快照，异常状态时用占位符替换读数。
 * @param pd_data 当前 PD 识别阶段、能力范围及协商参数。
 */
void MeasurementView_Update(measurement_t measurement, pd_display_data_t pd_data);

#endif
