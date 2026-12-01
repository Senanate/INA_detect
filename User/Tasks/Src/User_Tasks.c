/* USER CODE BEGIN Include */
#include <stdbool.h>

#include "Task_Init.h"
#include "key.h"
#include "beep.h"
#include "User_Tasks.h"
#include "fusb302.h"
#include "adc.h"
#include "task.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "measurement_view.h"
#include "ui.h"
#include "math.h"
#include "gate.h"
#include "tim.h"

//公共变量定义区
#define ADC_QUEUE_WAIT_TICKS 100U
#define LCD_LVGL_DELAY_TICKS  5U   // 当前系统tick为1ms，周期处理LVGL刷新和定时器
#define KEY_SCAN_DELAY_TICKS 10U
#define KEY_BEEP_DURATION_MS 50U
#define ADC_MAX_CODE          4095U


/* 两个开关分别控制是否允许自动降入 MID 和 LOW，0 表示禁用。 */
#define AUTO_ALLOW_MID       0
#define AUTO_ALLOW_LOW       0
/* 降档需要连续低电流块。当前每块 2.5 ms，20 块约 50 ms。 */
#define AUTO_DOWN_BLOCKS    20U
/* GPIO 切换后的模拟量稳定等待，单位为 RTOS tick。0 表示暂停自动切档。 */
#define AUTO_SETTLE_TICKS     50U

volatile float adc_average_raw[ADC_CHANNELS] = {0};
volatile float adc_high_diff_raw = 0.0f;

volatile uint32_t adc_processed_block_count = 0U;
volatile uint32_t adc_timeout_count = 0U;
static volatile uint32_t key_queue_drop_count = 0U;

static measurement_t latest_measurement;
static pd_display_data_t pd_display_data = {
    .state = PD_DISPLAY_OFF,
    .enabled = false,
    .pps_supported = false,
    .fixed_mask = 0U,
    .active_mode = PD_REQ_MODE_PPS,
    .negotiated_mv = 0U,
    .negotiated_ma = 0U,
    .target_mv = 5000U,
    .target_ma = 1000U,
    .pps_min_mv = 0U,
    .pps_max_mv = 0U,
    .pps_max_ma = 0U
};

/* PD 状态、能力与电压成组发布，避免界面读到跨会话的混合数据。 */
static void PD_PublishDisplayData(const pd_display_data_t *data)
{
    if (data == NULL)
    {
        return;
    }

    taskENTER_CRITICAL();
    pd_display_data = *data;
    taskEXIT_CRITICAL();
}

bool PD_GetDisplayData(pd_display_data_t *data)
{
    if (data == NULL)
    {
        return false;
    }

    taskENTER_CRITICAL();
    *data = pd_display_data;
    taskEXIT_CRITICAL();
    return true;
}

bool PD_SendCommand(const pd_cmd_t *cmd)
{
    if (cmd == NULL || PD_CmdQueue == NULL)
    {
        return false;
    }

    return osMessageQueuePut(PD_CmdQueue, cmd, 0U, 0U) == osOK;
}

/*其他功能函数*/
/**
 * @brief 根据一块采样的电流峰值和有效性决定目标挡位。
 * @param current_range 生成这块采样时的实际硬件挡位。
 * @param peak_a 本块电流的最大绝对值，单位为 A。
 * @param current_rail 本块所选电流通道是否触及 ADC 量程边界。
 * @param quiet_blocks 连续满足降档条件的块数，由 ADCTask 跨块保存。
 * @param allow_down 是否允许自动降档。
 * @return 目标挡位。返回 current_range 表示维持当前挡位。
 */
static uint8_t AutoRange_Next(uint8_t current_range, float peak_a, bool current_rail,
                              bool allow_down, uint8_t *quiet_blocks)
{
    /* 单块过载即可升档。ADC 触顶或触底时，直接请求高挡。 */
    if (current_rail ||
        (current_range == MID_CUR && peak_a >= 0.050f) ||
        (current_range == LOW_CUR && peak_a >= 0.00050f))
    {
        *quiet_blocks = 0U;
        return current_rail || current_range != LOW_CUR ? HIGH_CUR : MID_CUR;
    }
    /* 降档使用回差和连续块确认，避免负载在临界点附近来回切换。 */
    bool can_down = allow_down &&
                    ((current_range == HIGH_CUR && AUTO_ALLOW_MID && peak_a <= 0.004f) ||
                     (current_range == MID_CUR && AUTO_ALLOW_LOW && peak_a <= 0.00004f));
    if (!can_down)
    {
        *quiet_blocks = 0U;
        return current_range;
    }
    if (++(*quiet_blocks) >= AUTO_DOWN_BLOCKS)
    {
        *quiet_blocks = 0U;
        return current_range == HIGH_CUR ? MID_CUR : LOW_CUR;
    }

    return current_range;
}

/**
 * @brief 暂停采样，切换物理流路，在模拟信号稳定后恢复采样。
 * @param next_range 要切换到的物理挡位。
 * @param settle_ticks 模拟前端稳定所需的等待时间，单位为 RTOS tick。
 * @retval true 切换完成，ADC/DMA 与 TIM2 均已启动。
 * @retval false 切换或重启失败，已尝试停采并将流路拨回高挡。
 * @note 由 ADCTask 在临界区外调用，函数需要清队列并阻塞等待。
 */
static bool ADC_ChangeRange(uint8_t next_range, uint32_t settle_ticks)
{
    /* 先停 TIM2 触发与 ADC/DMA，再清掉回调已入队的旧挡位数据块。 */
    if (HAL_TIM_Base_Stop(&htim2) != HAL_OK ||
        HAL_ADC_Stop_DMA(&hadc1) != HAL_OK ||
        osMessageQueueReset(ADC_MessageQueue) != osOK)
    {
        goto failed;
    }

    /* 切换 GPIO 后让模拟前端稳定，这段时间保持停止采样。 */
    flow_route_selection(next_range);
    if (osDelay(settle_ticks) != osOK)
    {
        goto failed;
    }

    /* ADC/DMA 从缓冲区起点重新接收数据，就绪后再允许 TIM2 触发。 */
    __HAL_TIM_SET_COUNTER(&htim2, 0U);
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)&adc_raw_buffer[0][0],
                          ADC_DMA_ROWS * ADC_CHANNELS) != HAL_OK ||
        HAL_TIM_Base_Start(&htim2) != HAL_OK)
    {
        goto failed;
    }
    return true;

failed:
    /* 尽力停止采样并把流路拨回高挡，错误状态由调用方发布。 */
    (void)HAL_TIM_Base_Stop(&htim2);
    (void)HAL_ADC_Stop_DMA(&hadc1);
    flow_route_selection(HIGH_CUR);
    return false;
}


/*创建用户Freertos任务进程*/




void KeyTask(void *argument)
{
    key_event_t key_event;
    (void)argument;

    for (;;)
    {
        /* 不等待 GUI 消费队列，保持按键消抖和长按检测的扫描节拍。 */
        if (Key_Scan(&key_event) &&
            osMessageQueuePut(Key_MessageQueue, &key_event, 0U, 0U) != osOK)
        {
            key_queue_drop_count++;
        }
        osDelay(KEY_SCAN_DELAY_TICKS);
    }
}
/**
 * @brief LCD屏幕 LVGL显示任务。
 * @param argument 任务参数，当前未使用。
 * @note LVGL对象创建和刷新集中在本任务，毫秒计数由HAL的TIM11时基提供。
 */
void LCDTestTask(void *argument)
{
    uint32_t last_refresh_tick = 0U;
    uint32_t beep_start_tick = 0U;
    bool meter_needs_refresh = true;
    bool beep_active = false;
    key_event_t key_event;

    (void)argument;

    /* 等待硬件初始化任务先完成，避免和其它外设初始化抢占 */
    osDelay(500);

    /* LVGL对象创建和刷新集中在本任务，毫秒计数由HAL的TIM11时基提供。 */
    lv_init();
    lv_tick_set_cb(HAL_GetTick);
    lv_port_disp_init();

    ui_init();
    MeasurementView_Init();

    while(1)
    {
        /* 设置、显示和蜂鸣器由同一任务操作。长按亮度或调压调流连发只调值。 */
        while (osMessageQueueGet(Key_MessageQueue, &key_event, NULL, 0U) == osOK)
        {
            if (MeasurementView_HandleKey(&key_event) && key_event.type == KEY_EVT_CLICK)
            {
                meter_needs_refresh = true;
                if (MeasurementView_KeySoundEnabled())
                {
                    if (!beep_active)
                    {
                        beep_open();
                        beep_active = true;
                    }
                    beep_start_tick = lv_tick_get();
                }
            }
        }

        MeasurementView_Tick();

        uint32_t current_tick = lv_tick_get();
        if (beep_active && (!MeasurementView_KeySoundEnabled() ||
                            (uint32_t)(current_tick - beep_start_tick) >= KEY_BEEP_DURATION_MS))
        {
            beep_close();
            beep_active = false;
        }

        /* 测量页、PPS 控制页及设置页状态按刷新节拍更新；切页后立即刷新一次。 */
        if (meter_needs_refresh ||
            (uint32_t)(current_tick - last_refresh_tick) >= MeasurementView_RefreshIntervalMs())
        {
            measurement_t snapshot;
            pd_display_data_t pd_snapshot;
            meter_needs_refresh = false;
            last_refresh_tick = current_tick;

            /* 与 ADC 任务同步读取整组结果，绘图留在临界区外。 */
            taskENTER_CRITICAL();
            snapshot = latest_measurement;
            if (adc_error_code != HAL_ADC_ERROR_NONE)
            {
                snapshot.status = MEASUREMENT_ADC_ERROR;
            }
            taskEXIT_CRITICAL();

            (void)PD_GetDisplayData(&pd_snapshot);
            MeasurementView_Update(snapshot, pd_snapshot);
        }

        lv_timer_handler();
        osDelay(LCD_LVGL_DELAY_TICKS);
    }
}
void ADCTask(void *argument)
{
    ADC_Block_t block;
    /* 连续降档计数跨块保存。峰值和过载标志在每块内重新统计。 */
    uint8_t quiet_blocks = 0U;
    osStatus_t status;
    uint32_t last_drops = adc_queue_drop_count;
    (void)argument;

    for (;;)
    {
        /* DMA 半满和全满回调各提交一半缓冲区的副本，每条消息含 25 次扫描。 */
        status = osMessageQueueGet(ADC_MessageQueue, &block, NULL, ADC_QUEUE_WAIT_TICKS);

        if (status == osErrorTimeout)
        {
            /* 采样出现间断，重新累计降档条件，并让 UI 停止显示旧读数。 */
            quiet_blocks = 0U;
            adc_timeout_count++;
            taskENTER_CRITICAL();
            latest_measurement.status = MEASUREMENT_ADC_TIMEOUT;
            taskEXIT_CRITICAL();
            continue;
        }
        if (status != osOK)
        {
            Error_Handler();
        }

        /* 每块只读取一次实际挡位，同一挡位用于选通道和查换算系数。 */
        uint8_t current_range = Gate_get_status();
        uint8_t current_ch = ADC_IDX_HIGH;
        if (current_range == MID_CUR)
        {
            current_ch = ADC_IDX_MID;
        }
        else if (current_range == LOW_CUR)
        {
            current_ch = ADC_IDX_LOW;
        }

        uint32_t sums[ADC_CHANNELS] = {0U};
			float averages[ADC_CHANNELS];
        float peak_a = 0.0f;
        bool voltage_limit = false;
        bool ref_bad = false;
        bool current_rail = false;

        for (uint32_t sample = 0U; sample < ADC_TIMES; sample++)
        {
            const uint16_t *codes = block.samples[sample];
            uint16_t current_code = codes[current_ch];
            uint16_t ref_code = codes[ADC_IDX_REF];
            /* 同次扫描的电流码减偏置参考码，取绝对值仅用于判挡。 */
            float diff = (float)current_code - (float)ref_code;
            float sample_a = fabsf(Measurement_CurrentA(diff, current_range));

            /* 任意一个样本触及边界就标记整块，避免均值掩盖瞬时饱和。 */
            voltage_limit |= codes[ADC_IDX_VOL] >= ADC_MAX_CODE;
            ref_bad |= ref_code == 0U || ref_code >= ADC_MAX_CODE;
            current_rail |= current_code == 0U || current_code >= ADC_MAX_CODE;
            if (sample_a > peak_a)
            {
                peak_a = sample_a;
            }
            for (uint32_t ch = 0U; ch < ADC_CHANNELS; ch++)
            {
                sums[ch] += codes[ch];
            }
        }

        for (uint32_t channel = 0U; channel < ADC_CHANNELS; channel++)
        {
            averages[channel] = (float)sums[channel] / (float)ADC_TIMES;
        }

        /* 显示取整块均值换算，保留电流和功率的正负方向。 */
        measurement_t result = Measurement_CalculateRange(
            averages[ADC_IDX_VOL], averages[current_ch] - averages[ADC_IDX_REF], current_range);
        if (voltage_limit || ref_bad || current_rail)
        {
            result.status = MEASUREMENT_ADC_LIMIT;
        }
        /* 丢块或电压顶格时应中断连续降档计数，电流过载仍可触发升档。 */
        uint32_t drops = adc_queue_drop_count;
        bool allow_down = !voltage_limit && drops == last_drops;
        last_drops = drops;

        uint8_t next_range = current_range;
        if (adc_error_code != HAL_ADC_ERROR_NONE)
        {
            result.status = MEASUREMENT_ADC_ERROR;
            quiet_blocks = 0U;
        }
        else if (Gate_Get_Mode() == GATE_MODE_AUTO && AUTO_SETTLE_TICKS != 0U)
        {
            /* REF 失效后差分电流不可用，直接请求回到高挡。 */
            if (ref_bad)
            {
                next_range = HIGH_CUR;
                quiet_blocks = 0U;
            }
            else
            {
                next_range = AutoRange_Next(current_range, peak_a, current_rail, allow_down,
                                            &quiet_blocks);
            }
        }
        else
        {
            quiet_blocks = 0U;
        }

        /* 切换期间先发布过渡状态，让 UI 暂停显示测量数值。 */
        if (next_range != current_range)
        {
            result.status = MEASUREMENT_SWITCHING;
        }

        /* 用短临界区成组发布，避免 UI 同时读到不同采样块的字段。 */
        taskENTER_CRITICAL();
        for (uint32_t ch = 0U; ch < ADC_CHANNELS; ch++)
        {
            adc_average_raw[ch] = averages[ch];
        }
        adc_high_diff_raw = averages[ADC_IDX_HIGH] - averages[ADC_IDX_REF];
        latest_measurement = result;
        adc_processed_block_count++;
        taskEXIT_CRITICAL();

        /* 换挡和等待在临界区外执行。重启失败时结束采集任务并保留错误状态。 */
        if (next_range != current_range && !ADC_ChangeRange(next_range, AUTO_SETTLE_TICKS))
        {
            taskENTER_CRITICAL();
            latest_measurement.range = Gate_get_status();
            latest_measurement.status = MEASUREMENT_ADC_ERROR;
            taskEXIT_CRITICAL();
            osThreadExit();
        }
    }
}


/* 当前工程为 1000 Hz，下面的时间单位为 RTOS tick。 */
#define PPS_DEFAULT_MV         5000U
#define PPS_DEFAULT_MA         1000U
#define PPS_MIN_MA_LIMIT        100U
#define PPS_REFRESH_TICKS      5000U

enum
{
    PD_POLL_TICKS                   = 2U,
    PD_VBUS_TIMEOUT_TICKS           = 1600U,
    PD_VBUS_LOSS_DEBOUNCE_TICKS     = 50U,
    PD_TX_TIMEOUT_TICKS             = 15U,
    PD_ACCEPT_WAIT_TICKS            = 35U,
    PD_PS_RDY_WAIT_TICKS            = 600U,
    PPS_REFRESH_MAX_TICKS           = 9000U,
    PD_RETRY_DELAY_TICKS            = 120U,
    PD_RETRY_MAX_TICKS              = 1000U,
    PD_MAX_WAIT_RETRIES             = 2U,
};

/* Data 与 Control 分别按对象数区分，两类消息可以有相同的类型值。 */
enum
{
    PD_MSG_TYPE_MASK       = 0x1FU,
    PD_REV_MASK            = 3U << 6,
    PD_MSG_ID_SHIFT        = 9U,
    PD_MSG_ID_MASK         = 0x07U,
    PD_DATA_SOURCE_CAP     = 1U,
    PD_CTRL_GOOD_CRC       = 1U,
    PD_CTRL_ACCEPT         = 3U,
    PD_CTRL_REJECT         = 4U,
    PD_CTRL_PS_RDY         = 6U,
    PD_CTRL_WAIT           = 12U,
    PD_CTRL_SOFT_RESET     = 13U,
    PD_CTRL_NOT_SUPPORTED  = 16U,
    PD_RDO_NO_USB_SUSPEND  = 1UL << 24,
    PD_PDO_TYPE_SHIFT      = 30U,
    PD_PDO_TYPE_FIXED      = 0U,
    PD_PDO_TYPE_MASK       = 0x03U,
    PD_APDO_PPS_PREFIX     = 0xCU
};

typedef enum
{
    PD_WAIT_SOURCE_CAP,
    PD_WAIT_TX,
    PD_WAIT_ACCEPT,
    PD_WAIT_PS_RDY,
    PD_CONTRACT_READY,
    PD_WAIT_RETRY
} PD_State_t;

typedef enum
{
    PD_SESSION_RECONNECT = 0,
    PD_SESSION_HARD_RESET,
    PD_SESSION_DISABLED
} PD_SessionResult_t;

typedef struct
{
    bool enabled;
    pd_req_mode_t mode;
    uint16_t target_mv;
    uint16_t target_ma;
} pd_desired_cfg_t;

typedef struct
{
    bool pps_supported;
    uint8_t fixed_mask;
    uint16_t pps_min_mv;
    uint16_t pps_max_mv;
    uint16_t pps_max_ma;
} pd_cap_info_t;

static void PD_ApplyCmd(const pd_cmd_t *cmd, pd_desired_cfg_t *desired, bool *target_dirty)
{
    if (cmd->type == PD_CMD_SET_ENABLE)
    {
        desired->enabled = cmd->enabled;
    }
    else if (cmd->type == PD_CMD_SET_TARGET)
    {
        desired->mode = cmd->mode;
        desired->target_mv = cmd->target_mv;
        desired->target_ma = cmd->target_ma;
        if (target_dirty != NULL)
        {
            *target_dirty = true;
        }
    }
}

/* 从 PD_CmdQueue 非阻塞消费全部积压指令，保留最新状态。 */
static void PD_DrainCommands(pd_desired_cfg_t *desired, bool *target_dirty)
{
    pd_cmd_t cmd;
    while (PD_CmdQueue != NULL &&
           osMessageQueueGet(PD_CmdQueue, &cmd, NULL, 0U) == osOK)
    {
        PD_ApplyCmd(&cmd, desired, target_dirty);
    }
}

static void PD_UpdateSnapshot(pd_display_state_t state,
                              const pd_desired_cfg_t *desired,
                              const pd_cap_info_t *cap,
                              pd_req_mode_t active_mode,
                              uint16_t negotiated_mv,
                              uint16_t negotiated_ma)
{
    pd_display_data_t snap = { .state = state };
    snap.enabled = desired->enabled;
    snap.active_mode = active_mode;
    snap.negotiated_mv = negotiated_mv;
    snap.negotiated_ma = negotiated_ma;
    snap.target_mv = desired->target_mv;
    snap.target_ma = desired->target_ma;
    if (cap != NULL)
    {
        snap.pps_supported = cap->pps_supported;
        snap.fixed_mask = cap->fixed_mask;
        snap.pps_min_mv = cap->pps_min_mv;
        snap.pps_max_mv = cap->pps_max_mv;
        snap.pps_max_ma = cap->pps_max_ma;
    }
    PD_PublishDisplayData(&snap);
}

/* 解析 Source_Capabilities 中 5V/9V/12V 固定档及 PPS 能力范围。 */
static void PD_ParseSourceCaps(const FUSB302_Packet_t *packet, pd_cap_info_t *cap)
{
    uint8_t count = packet->object_count;
    bool is_pd3 = (packet->header & PD_REV_MASK) == PD_SPEC_REV_30;

    cap->pps_supported = false;
    cap->fixed_mask = 0U;
    cap->pps_min_mv = 0U;
    cap->pps_max_mv = 0U;
    cap->pps_max_ma = 0U;

    if (count > FUSB302_MAX_DATA_OBJECTS)
    {
        count = FUSB302_MAX_DATA_OBJECTS;
    }

    for (uint8_t i = 0U; i < count; ++i)
    {
        uint32_t pdo = packet->data_objects[i];
        uint32_t pdo_type = (pdo >> PD_PDO_TYPE_SHIFT) & PD_PDO_TYPE_MASK;

        if (pdo_type == PD_PDO_TYPE_FIXED)
        {
            uint32_t mv = ((pdo >> 10U) & 0x3FFU) * 50U;
            if (mv == 5000U)
            {
                cap->fixed_mask |= PD_FIXED_5V_BIT;
            }
            else if (mv == 9000U)
            {
                cap->fixed_mask |= PD_FIXED_9V_BIT;
            }
            else if (mv == 12000U)
            {
                cap->fixed_mask |= PD_FIXED_12V_BIT;
            }
        }
        else if (is_pd3 && (pdo >> 28U) == PD_APDO_PPS_PREFIX)
        {
            uint16_t min_mv = (uint16_t)(((pdo >> 8U) & 0xFFU) * 100U);
            uint16_t max_mv = (uint16_t)(((pdo >> 17U) & 0xFFU) * 100U);
            uint16_t max_ma = (uint16_t)((pdo & 0x7FU) * 50U);

            if (!cap->pps_supported)
            {
                cap->pps_supported = true;
                cap->pps_min_mv = min_mv;
                cap->pps_max_mv = max_mv;
                cap->pps_max_ma = max_ma;
            }
            else
            {
                if (min_mv < cap->pps_min_mv)
                {
                    cap->pps_min_mv = min_mv;
                }
                if (max_mv > cap->pps_max_mv)
                {
                    cap->pps_max_mv = max_mv;
                }
                if (max_ma > cap->pps_max_ma)
                {
                    cap->pps_max_ma = max_ma;
                }
            }
        }
    }
}

/* 按固定档或 PPS 目标构造 RDO；源端不支持目标档位时返回 false。 */
static bool PD_BuildTargetRdo(const FUSB302_Packet_t *packet,
                              pd_req_mode_t mode,
                              uint16_t target_mv,
                              uint16_t target_ma,
                              uint32_t *rdo_out,
                              uint16_t *spec_rev_out,
                              bool *used_pps_out,
                              uint16_t *actual_mv_out,
                              uint16_t *actual_ma_out)
{
    uint8_t count = packet->object_count;
    uint16_t src_rev = packet->header & PD_REV_MASK;
    uint16_t tx_rev = (src_rev == PD_SPEC_REV_30) ? PD_SPEC_REV_30 : PD_SPEC_REV_20;

    if (count > FUSB302_MAX_DATA_OBJECTS)
    {
        count = FUSB302_MAX_DATA_OBJECTS;
    }

    if (mode == PD_REQ_MODE_FIXED)
    {
        for (uint8_t i = 0U; i < count; ++i)
        {
            uint32_t pdo = packet->data_objects[i];
            if (((pdo >> PD_PDO_TYPE_SHIFT) & PD_PDO_TYPE_MASK) == PD_PDO_TYPE_FIXED)
            {
                uint32_t pdo_mv = ((pdo >> 10U) & 0x3FFU) * 50U;
                if (pdo_mv == target_mv)
                {
                    /* 固定档以该档最大电流字段请求，避免产生 Capability Mismatch。 */
                    uint32_t max_i_10ma = pdo & 0x3FFU;
                    *rdo_out = ((uint32_t)(i + 1U) << 28U) |
                               PD_RDO_NO_USB_SUSPEND |
                               (max_i_10ma << 10U) |
                               max_i_10ma;
                    *spec_rev_out = tx_rev;
                    *used_pps_out = false;
                    *actual_mv_out = (uint16_t)pdo_mv;
                    *actual_ma_out = (uint16_t)(max_i_10ma * 10U);
                    return true;
                }
            }
        }
        return false;
    }

    if (src_rev != PD_SPEC_REV_30)
    {
        return false;
    }

    uint16_t req_mv = (uint16_t)((target_mv / 20U) * 20U);
    uint16_t req_ma = (uint16_t)((target_ma / 50U) * 50U);
    if (req_ma < PPS_MIN_MA_LIMIT)
    {
        req_ma = PPS_MIN_MA_LIMIT;
    }

    int8_t best_idx = -1;
    uint16_t best_max_ma = 0U;
    for (uint8_t i = 0U; i < count; ++i)
    {
        uint32_t apdo = packet->data_objects[i];
        uint16_t min_mv = (uint16_t)(((apdo >> 8U) & 0xFFU) * 100U);
        uint16_t max_mv = (uint16_t)(((apdo >> 17U) & 0xFFU) * 100U);
        uint16_t max_ma = (uint16_t)((apdo & 0x7FU) * 50U);

        if ((apdo >> 28U) == PD_APDO_PPS_PREFIX &&
            min_mv <= req_mv && req_mv <= max_mv && max_ma >= PPS_MIN_MA_LIMIT)
        {
            if (best_idx < 0 || max_ma > best_max_ma)
            {
                best_idx = (int8_t)i;
                best_max_ma = max_ma;
            }
        }
    }

    if (best_idx < 0)
    {
        return false;
    }

    if (req_ma > best_max_ma)
    {
        req_ma = best_max_ma;
    }

    *rdo_out = ((uint32_t)((uint8_t)best_idx + 1U) << 28U) |
               PD_RDO_NO_USB_SUSPEND |
               (((uint32_t)req_mv / 20U) << 9U) |
               ((uint32_t)req_ma / 50U);
    *spec_rev_out = PD_SPEC_REV_30;
    *used_pps_out = true;
    *actual_mv_out = req_mv;
    *actual_ma_out = req_ma;
    return true;
}

static PD_SessionResult_t PD_RunSession(pd_desired_cfg_t *desired)
{
    PD_State_t state = PD_WAIT_SOURCE_CAP;
    FUSB302_Packet_t last_cap = {0};
    pd_cap_info_t cap_info = {0};
    uint8_t tx_id = 0U;
    uint8_t last_rx_id = UINT8_MAX; /* 新会话允许接收任何有效的首个消息序号。 */
    uint8_t wait_retries = 0U;
    uint32_t state_tick = osKernelGetTickCount();
    uint32_t request_tick = 0U;
    uint32_t vbus_low_tick = 0U;
    uint32_t active_rdo = 0U;
    uint16_t active_rev = PD_SPEC_REV_20;
    pd_req_mode_t active_mode = PD_REQ_MODE_FIXED;
    uint16_t active_mv = 0U;
    uint16_t active_ma = 0U;
    uint32_t cand_rdo = 0U;
    uint16_t cand_rev = PD_SPEC_REV_20;
    pd_req_mode_t cand_mode = PD_REQ_MODE_FIXED;
    uint16_t cand_mv = 0U;
    uint16_t cand_ma = 0U;
    bool cand_is_pps = false;
    bool pending_is_refresh = false;
    bool target_dirty = false;
    bool have_cap = false;
    bool vbus_seen = false;
    bool vbus_low_active = false;
    bool have_contract = false;
    bool contract_is_pps = false;

    for (;;)
    {
        PD_DrainCommands(desired, &target_dirty);
        if (!desired->enabled)
        {
            return PD_SESSION_DISABLED;
        }

        FUSB302_PdStatus_t status;
        if (FUSB302_ReadPdStatus(&status) != HAL_OK)
        {
            return PD_SESSION_RECONNECT;
        }
        if (status.hard_reset)
        {
            PD_UpdateSnapshot(PD_DISPLAY_REQUESTING, desired, &cap_info, active_mode, 0U, 0U);
            return FUSB302_ResetPd() == HAL_OK ? PD_SESSION_HARD_RESET : PD_SESSION_RECONNECT;
        }

        uint32_t now = osKernelGetTickCount();
        if (!status.vbus_ok)
        {
            if (!vbus_seen)
            {
                if ((uint32_t)(now - state_tick) >= PD_VBUS_TIMEOUT_TICKS)
                {
                    return PD_SESSION_RECONNECT;
                }
                osDelay(PD_POLL_TICKS);
                continue;
            }

            /* 已建立会话后允许 VBUS 短时下陷，连续超时才判定掉电。 */
            if (!vbus_low_active)
            {
                vbus_low_tick = now;
                vbus_low_active = true;
            }
            if ((uint32_t)(now - vbus_low_tick) >= PD_VBUS_LOSS_DEBOUNCE_TICKS)
            {
                return PD_SESSION_RECONNECT;
            }
            osDelay(PD_POLL_TICKS);
            continue;
        }
        vbus_seen = true;
        vbus_low_active = false;

        if (state == PD_WAIT_TX)
        {
            if (status.tx_failed)
            {
                return PD_SESSION_RECONNECT;
            }
            if (!status.tx_acked)
            {
                if ((uint32_t)(now - state_tick) >= PD_TX_TIMEOUT_TICKS)
                {
                    return PD_SESSION_RECONNECT;
                }
                osDelay(PD_POLL_TICKS);
                continue;
            }

            /* 硬件已收到 GoodCRC。FIFO 中可能已有对端的 Accept。 */
            tx_id = (uint8_t)((tx_id + 1U) & PD_MSG_ID_MASK);
            request_tick = now;
            state_tick = now;
            state = PD_WAIT_ACCEPT;
        }

        FUSB302_Packet_t packet;
        bool received;
        bool send_request = false;
        if (FUSB302_ReadPacket(&packet, &received) != HAL_OK)
        {
            return PD_SESSION_RECONNECT;
        }
        now = osKernelGetTickCount();

        if (received)
        {
            uint8_t type = (uint8_t)(packet.header & PD_MSG_TYPE_MASK);
            uint8_t rx_id = (uint8_t)((packet.header >> PD_MSG_ID_SHIFT) & PD_MSG_ID_MASK);
            bool control = packet.object_count == 0U;

            if (control && type == PD_CTRL_SOFT_RESET)
            {
                return PD_SESSION_RECONNECT;
            }
            /* GoodCRC 回显本机发送序号，源端重复帧也须跳过策略处理。 */
            if ((!control || type != PD_CTRL_GOOD_CRC) && rx_id != last_rx_id)
            {
                last_rx_id = rx_id;
                if (!control && type == PD_DATA_SOURCE_CAP)
                {
                    /* 新公告会改变对象位置，保存能力表并按最新列表请求。 */
                    last_cap = packet;
                    have_cap = true;
                    PD_ParseSourceCaps(&last_cap, &cap_info);
                    PD_UpdateSnapshot(PD_DISPLAY_SOURCE_CAP, desired, &cap_info,
                                      active_mode, active_mv, active_ma);

                    cand_mode = desired->mode;
                    bool built = PD_BuildTargetRdo(&last_cap, desired->mode,
                                                   desired->target_mv, desired->target_ma,
                                                   &cand_rdo, &cand_rev, &cand_is_pps,
                                                   &cand_mv, &cand_ma);
                    if (!built)
                    {
                        /* 首次建链若不支持默认/目标档位，则回退 5V 固定档维持合规连接。 */
                        cand_mode = PD_REQ_MODE_FIXED;
                        built = PD_BuildTargetRdo(&last_cap, PD_REQ_MODE_FIXED,
                                                  PPS_DEFAULT_MV, PPS_DEFAULT_MA,
                                                  &cand_rdo, &cand_rev, &cand_is_pps,
                                                  &cand_mv, &cand_ma);
                    }
                    target_dirty = false;
                    pending_is_refresh = false;
                    wait_retries = 0U;
                    state = PD_WAIT_SOURCE_CAP;
                    send_request = built;
                }
                else if (control && state == PD_WAIT_ACCEPT)
                {
                    if (type == PD_CTRL_ACCEPT)
                    {
                        state = PD_WAIT_PS_RDY;
                        state_tick = now;
                    }
                    else if (type == PD_CTRL_WAIT && wait_retries < PD_MAX_WAIT_RETRIES)
                    {
                        ++wait_retries;
                        state = PD_WAIT_RETRY;
                        state_tick = now;
                    }
                    else if (type == PD_CTRL_REJECT || type == PD_CTRL_WAIT ||
                             type == PD_CTRL_NOT_SUPPORTED)
                    {
                        if (have_contract)
                        {
                            /* 调压被拒时保留现有有效合约，并向界面反馈拒绝状态。 */
                            state = PD_CONTRACT_READY;
                            PD_UpdateSnapshot(PD_DISPLAY_REJECTED, desired, &cap_info,
                                              active_mode, active_mv, active_ma);
                        }
                        else
                        {
                            state = PD_WAIT_SOURCE_CAP;
                        }
                    }
                }
                else if (control && type == PD_CTRL_PS_RDY && state == PD_WAIT_PS_RDY)
                {
                    /* 源端已完成电源切换，至此提交新合约状态。 */
                    have_contract = true;
                    wait_retries = 0U;
                    active_rdo = cand_rdo;
                    active_rev = cand_rev;
                    active_mode = cand_mode;
                    active_mv = cand_mv;
                    active_ma = cand_ma;
                    contract_is_pps = cand_is_pps;
                    state = PD_CONTRACT_READY;
                    PD_UpdateSnapshot(contract_is_pps ? PD_DISPLAY_PPS_READY : PD_DISPLAY_FIXED_READY,
                                      desired, &cap_info, active_mode, active_mv, active_ma);
                }
            }
        }

        uint32_t elapsed = now - state_tick;
        if ((state == PD_WAIT_ACCEPT && elapsed >= PD_ACCEPT_WAIT_TICKS) ||
            (state == PD_WAIT_PS_RDY && elapsed >= PD_PS_RDY_WAIT_TICKS) ||
            (state == PD_WAIT_RETRY && elapsed >= PD_RETRY_MAX_TICKS))
        {
            return PD_SESSION_RECONNECT;
        }

        if (state == PD_CONTRACT_READY)
        {
            bool need_sink_tx_ok = have_cap && (last_cap.header & PD_REV_MASK) == PD_SPEC_REV_30;
            bool bus_ready = !received && (!need_sink_tx_ok || status.sink_tx_ok);

            if (target_dirty && have_cap && bus_ready)
            {
                target_dirty = false;
                cand_mode = desired->mode;
                if (PD_BuildTargetRdo(&last_cap, desired->mode,
                                      desired->target_mv, desired->target_ma,
                                      &cand_rdo, &cand_rev, &cand_is_pps,
                                      &cand_mv, &cand_ma))
                {
                    pending_is_refresh = false;
                    wait_retries = 0U;
                    send_request = true;
                }
                else
                {
                    PD_UpdateSnapshot(PD_DISPLAY_REJECTED, desired, &cap_info,
                                      active_mode, active_mv, active_ma);
                }
            }
            else if (contract_is_pps)
            {
                uint32_t since_request = now - request_tick;
                if (since_request >= PPS_REFRESH_MAX_TICKS)
                {
                    return PD_SESSION_RECONNECT;
                }
                /* PPS 合约空闲时周期刷新请求，不触发 UI 请求中闪烁。 */
                if (!received && status.sink_tx_ok && since_request >= PPS_REFRESH_TICKS)
                {
                    cand_rdo = active_rdo;
                    cand_rev = active_rev;
                    cand_mode = active_mode;
                    cand_is_pps = true;
                    cand_mv = active_mv;
                    cand_ma = active_ma;
                    pending_is_refresh = true;
                    send_request = true;
                }
            }
        }
        else if (state == PD_WAIT_RETRY)
        {
            bool need_sink_tx_ok = have_cap && (last_cap.header & PD_REV_MASK) == PD_SPEC_REV_30;
            send_request = !received && elapsed >= PD_RETRY_DELAY_TICKS &&
                           (!have_contract || !need_sink_tx_ok || status.sink_tx_ok);
        }

        if (send_request)
        {
            if (FUSB302_SendRequestRdo(cand_rdo, cand_rev, tx_id) != HAL_OK)
            {
                PD_UpdateSnapshot(PD_DISPLAY_ERROR, desired, &cap_info,
                                  active_mode, active_mv, active_ma);
                return PD_SESSION_RECONNECT;
            }
            if (!pending_is_refresh)
            {
                PD_UpdateSnapshot(PD_DISPLAY_REQUESTING, desired, &cap_info,
                                  active_mode, active_mv, active_ma);
            }
            state_tick = osKernelGetTickCount();
            state = PD_WAIT_TX;
        }

        osDelay(PD_POLL_TICKS);
    }
}

void PDTask(void *argument)
{
    pd_desired_cfg_t desired = {
        .enabled = false,
        .mode = PD_REQ_MODE_PPS,
        .target_mv = PPS_DEFAULT_MV,
        .target_ma = PPS_DEFAULT_MA
    };
    bool reconnecting = false;

    (void)argument;

    for (;;)
    {
        /* 关闭状态：断开 PB10 并等待 GUI 发来开启指令。 */
        while (!desired.enabled)
        {
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
            PD_UpdateSnapshot(PD_DISPLAY_OFF, &desired, NULL, PD_REQ_MODE_FIXED, 0U, 0U);
            reconnecting = false;

            pd_cmd_t cmd;
            if (PD_CmdQueue != NULL &&
                osMessageQueueGet(PD_CmdQueue, &cmd, NULL, osWaitForever) == osOK)
            {
                PD_ApplyCmd(&cmd, &desired, NULL);
            }
            else
            {
                osDelay(50U);
            }
        }

        PD_DrainCommands(&desired, NULL);
        if (!desired.enabled)
        {
            (void)FUSB302_Disable();
            continue;
        }

        PD_UpdateSnapshot(PD_DISPLAY_IDLE, &desired, NULL, PD_REQ_MODE_FIXED, 0U, 0U);
        if (reconnecting)
        {
            /* 会话恢复时先断开 CC 200ms，让源端识别断开后重新协商。 */
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
            osDelay(200U);
            PD_DrainCommands(&desired, NULL);
            if (!desired.enabled)
            {
                (void)FUSB302_Disable();
                continue;
            }
        }

        if (FUSB302_StartSinkDetection() != HAL_OK)
        {
            PD_UpdateSnapshot(PD_DISPLAY_ERROR, &desired, NULL, PD_REQ_MODE_FIXED, 0U, 0U);
            reconnecting = true;
            osDelay(100U);
            continue;
        }
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
        reconnecting = true;

        uint8_t togss;
        while (FUSB302_ReadToggleStatus(&togss) == HAL_OK)
        {
            PD_DrainCommands(&desired, NULL);
            if (!desired.enabled)
            {
                (void)FUSB302_Disable();
                HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
                break;
            }

            if (togss != 0U)
            {
                if (FUSB302_ConfigurePdRx(togss) == HAL_OK)
                {
                    PD_UpdateSnapshot(PD_DISPLAY_CC_ATTACHED, &desired, NULL,
                                      PD_REQ_MODE_FIXED, 0U, 0U);
                    PD_SessionResult_t res;
                    do
                    {
                        res = PD_RunSession(&desired);
                    } while (res == PD_SESSION_HARD_RESET);

                    if (res == PD_SESSION_DISABLED)
                    {
                        (void)FUSB302_Disable();
                        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
                    }
                }
                break;
            }
            osDelay(5U); /* 插线前让出 CPU，等待 CC 自动检测完成。 */
        }
    }
}
