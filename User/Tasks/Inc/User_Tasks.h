#ifndef __USER_TASKS_H__
#define __USER_TASKS_H__

#include <stdbool.h>
#include "adc.h"

/**
 * @brief 周期扫描按键，并将按键事件发送给界面任务。
 * @param argument 任务参数，当前未使用。
 */
void KeyTask(void *argument);

/**
 * @brief 初始化并运行 LCD/LVGL 界面任务。
 * @param argument 任务参数，当前未使用。
 * @note LVGL 对象的创建、事件处理和刷新均由该任务执行。
 */
void LCDTestTask(void *argument);

//ADC采集任务用到变量
extern volatile float adc_average_raw[ADC_CHANNELS];
extern volatile float adc_high_diff_raw;

extern volatile uint32_t adc_processed_block_count;
extern volatile uint32_t adc_timeout_count;

/* 固定档能力位掩码（由 Source_Capabilities 解析得到） */
#define PD_FIXED_5V_BIT        (1U << 0)
#define PD_FIXED_9V_BIT        (1U << 1)
#define PD_FIXED_12V_BIT       (1U << 2)

/* PD/PPS 请求模式 */
typedef enum
{
    PD_REQ_MODE_FIXED = 0,
    PD_REQ_MODE_PPS
} pd_req_mode_t;

/* GUI 发送给 PDTask 的控制命令类型 */
typedef enum
{
    PD_CMD_SET_ENABLE = 0, /* 启停 PD 诱骗输出，关闭时断开 PB10 */
    PD_CMD_SET_TARGET      /* 切换固定档或调节 PPS 目标电压/电流 */
} pd_cmd_type_t;

typedef struct
{
    pd_cmd_type_t type;
    bool enabled;
    pd_req_mode_t mode;
    uint16_t target_mv;
    uint16_t target_ma;
} pd_cmd_t;

/* 界面显示的 PD 识别与合约阶段 */
typedef enum
{
    PD_DISPLAY_OFF = 0,     /* PPS 诱骗关闭，PB10 已断开 */
    PD_DISPLAY_IDLE,        /* 已开启，等待插线或重启协商 */
    PD_DISPLAY_CC_ATTACHED, /* 已检测到 CC 方向 */
    PD_DISPLAY_SOURCE_CAP,  /* 已收到 Source_Capabilities */
    PD_DISPLAY_REQUESTING,  /* 正在发送并等待合约就绪 */
    PD_DISPLAY_FIXED_READY, /* 固定档合约就绪 */
    PD_DISPLAY_PPS_READY,   /* PPS 合约就绪 */
    PD_DISPLAY_REJECTED,    /* 请求被拒绝或源端不支持所选档位 */
    PD_DISPLAY_ERROR        /* I2C 或协议异常 */
} pd_display_state_t;

typedef struct
{
    pd_display_state_t state;
    bool enabled;
    bool pps_supported;
    uint8_t fixed_mask;      /* 位掩码：PD_FIXED_5V_BIT / 9V / 12V */
    pd_req_mode_t active_mode;
    uint16_t negotiated_mv;
    uint16_t negotiated_ma;
    uint16_t target_mv;
    uint16_t target_ma;
    uint16_t pps_min_mv;
    uint16_t pps_max_mv;
    uint16_t pps_max_ma;
} pd_display_data_t;

/**
 * @brief 获取 PDTask 发布的显示快照。
 * @param data 状态、能力范围与当前协商参数输出。
 * @return 空指针返回 false，其余情况返回 true。
 */
bool PD_GetDisplayData(pd_display_data_t *data);

/**
 * @brief 非阻塞向 PDTask 发送启停或调压调流指令。
 * @param cmd 指令内容，须为有效指针。
 * @return 入队成功返回 true，参数非法或队列已满返回 false。
 */
bool PD_SendCommand(const pd_cmd_t *cmd);

/**
 * @brief 处理 DMA 采样块，按当前物理挡位发布测量结果，并在 AUTO 模式下执行切挡。
 * @param argument 任务参数，当前未使用。
 * @note 队列接收超时时发布超时状态并继续等待，切挡重启失败时结束任务。
 */
void ADCTask(void *argument);
/**
 * @brief 根据 GUI 控制指令启停 PB10，完成 PD 固定档及 PPS 诱骗协商与维持。
 * @param argument 任务参数，当前未使用。
 */
void PDTask(void *argument);
#endif /* __USER_TASKS_H__ */
