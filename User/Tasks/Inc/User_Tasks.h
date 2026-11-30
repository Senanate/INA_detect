#ifndef __USER_TASKS_H__
#define __USER_TASKS_H__

#include <stdbool.h>
#include "adc.h"

void KeyTask(void *argument);
void LCDTestTask(void *argument);

//ADC采集任务用到变量
extern volatile float adc_average_raw[ADC_CHANNELS];
extern volatile float adc_high_diff_raw;

extern volatile uint32_t adc_processed_block_count;
extern volatile uint32_t adc_timeout_count;

/* 首页显示的 PD 识别阶段。 */
typedef enum
{
    PD_DISPLAY_IDLE = 0,
    PD_DISPLAY_CC_ATTACHED,
    PD_DISPLAY_SOURCE_CAP,
    PD_DISPLAY_REQUESTING,
    PD_DISPLAY_PPS_READY,
    PD_DISPLAY_ERROR
} pd_display_state_t;

typedef struct
{
    pd_display_state_t state;
    uint16_t negotiated_mv;
} pd_display_data_t;

/**
 * @brief 获取 PDTask 发布的显示快照。
 * @param data 状态和已经确认的协商电压输出。
 * @return 空指针返回 false，其余情况返回 true。
 */
bool PD_GetDisplayData(pd_display_data_t *data);

/**
 * @brief 处理 DMA 采样块，按当前物理挡位发布测量结果，并在 AUTO 模式下执行切挡。
 * @param argument 任务参数，当前未使用。
 * @note 队列接收超时时发布超时状态并继续等待，切挡重启失败时结束任务。
 */
void ADCTask(void *argument);
/**
 * @brief 检测 USB2 的 CC 方向，建立并维持固定 5 V 的 PPS 合约。
 * @param argument 任务参数，当前未使用。
 */
void PDTask(void *argument);
#endif /* __USER_TASKS_H__ */
