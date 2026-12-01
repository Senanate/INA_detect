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

/**
 * @brief 将完整的 PD 显示快照原子发布给界面任务。
 * @param data 要发布的状态、能力和协商数据；允许为空指针。
 * @note 结构体整体复制位于临界区内，避免 UI 读取到不同协商阶段的字段。
 */
static void PD_PublishDisplayData(const pd_display_data_t *data)
{
    if (data == NULL)
    {
        return;
    }

    /* 结构体一次性更新，保证读取方看到同一时刻的一组字段。 */
    taskENTER_CRITICAL();
    pd_display_data = *data;
    taskEXIT_CRITICAL();
}

/**
 * @brief 读取 PDTask 发布的显示数据快照。
 * @param data 输出缓冲区，必须为有效指针。
 * @retval true 成功复制快照。
 * @retval false 参数为空，未读取数据。
 */
bool PD_GetDisplayData(pd_display_data_t *data)
{
    if (data == NULL)
    {
        return false;
    }

    /* 与发布端使用同一临界区，确保复制到完整且一致的快照。 */
    taskENTER_CRITICAL();
    *data = pd_display_data;
    taskEXIT_CRITICAL();
    return true;
}

/**
 * @brief 非阻塞地向 PDTask 投递一条控制命令。
 * @param cmd 启停或目标电压/电流命令，必须为有效指针。
 * @retval true 命令已成功进入队列。
 * @retval false 参数无效、队列尚未创建或队列已满。
 * @note 队列满时立即返回，不阻塞 GUI/LVGL 任务。
 */
bool PD_SendCommand(const pd_cmd_t *cmd)
{
    if (cmd == NULL || PD_CmdQueue == NULL)
    {
        return false;
    }

    /* timeout 为 0，按键处理不会等待 PDTask 腾出队列空间。 */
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
 * @pre quiet_blocks 必须指向有效的计数变量。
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
    /* 降档使用回差、配置许可和连续块确认，避免临界点附近来回切换。 */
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

    /* 清零触发计数，使 ADC/DMA 从缓冲区起点恢复后首个周期完整。 */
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




/**
 * @brief 周期扫描按键并将按键事件投递给 GUI 任务。
 * @param argument 任务参数，当前未使用。
 * @note 队列满时丢弃本次事件并累计丢弃计数；扫描周期由 KEY_SCAN_DELAY_TICKS 决定。
 */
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
 * @brief 初始化 LCD/LVGL 并统一处理界面、按键反馈及周期刷新。
 * @param argument 任务参数，当前未使用。
 * @note LVGL 对象只在本任务中访问；毫秒计数由 HAL 时基提供。
 */
void LCDTestTask(void *argument)
{
    uint32_t last_refresh_tick = 0U;
    uint32_t beep_start_tick = 0U;
    bool meter_needs_refresh = true;
    bool beep_active = false;
    key_event_t key_event;

    (void)argument;

    /* 等待硬件初始化任务先完成，避免 LCD 初始化与底层外设初始化冲突。 */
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
        /* 一次取完当前积压事件，减少队列延迟；各事件仍按入队顺序处理。 */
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

        /* 处理 PPS 调节的延迟提交等与按键事件无关的界面定时逻辑。 */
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

            /* 与 ADC 任务同步读取整组结果，绘图留在临界区外以缩短关中断时间。 */
            taskENTER_CRITICAL();
            snapshot = latest_measurement;
            if (adc_error_code != HAL_ADC_ERROR_NONE)
            {
                snapshot.status = MEASUREMENT_ADC_ERROR;
            }
            taskEXIT_CRITICAL();

            /* PD 数据通过独立快照读取，避免 UI 直接访问 PDTask 的会话状态。 */
            (void)PD_GetDisplayData(&pd_snapshot);
            MeasurementView_Update(snapshot, pd_snapshot);
        }

        lv_timer_handler();
        osDelay(LCD_LVGL_DELAY_TICKS);
    }
}
/**
 * @brief 处理 DMA 采样块，按当前物理挡位发布测量结果，并在 AUTO 模式下执行切挡。
 * @param argument 任务参数，当前未使用。
 * @note 队列接收超时时发布超时状态并继续等待，切挡重启失败时结束任务。
 * @note 测量快照在短临界区中发布；模拟流路切换和稳定等待均在临界区外执行。
 */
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

        /* 累加各通道采样值，并统计所选电流通道的峰值及 ADC 饱和标志。 */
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

/**
 * @brief 将一条界面命令应用到 PDTask 的期望配置。
 * @param cmd 待应用命令。
 * @param desired PDTask 当前期望的启停和输出目标。
 * @param target_dirty 可选输出标志；目标变化时置 true，传空指针表示无需跟踪。
 * @note 调用方保证 cmd 和 desired 有效；SET_TARGET 会标记需要重新发送 Request。
 */
static void PD_ApplyCmd(const pd_cmd_t *cmd, pd_desired_cfg_t *desired, bool *target_dirty)
{
    if (cmd->type == PD_CMD_SET_ENABLE)
    {
        /* 启停命令只改变运行意图，PB10 由 PDTask 主循环统一控制。 */
        desired->enabled = cmd->enabled;
    }
    else if (cmd->type == PD_CMD_SET_TARGET)
    {
        /* 仅更新目标配置；会话状态机在合适的发送时机重新构造 RDO。 */
        desired->mode = cmd->mode;
        desired->target_mv = cmd->target_mv;
        desired->target_ma = cmd->target_ma;
        if (target_dirty != NULL)
        {
            *target_dirty = true;
        }
    }
}

/**
 * @brief 非阻塞取出命令队列中的全部积压命令并依次应用。
 * @param desired PDTask 当前期望配置。
 * @param target_dirty 可选目标变更标志，传空指针时只更新配置。
 * @note 按队列顺序应用命令，最终配置对应最后一条相关命令。
 */
static void PD_DrainCommands(pd_desired_cfg_t *desired, bool *target_dirty)
{
    pd_cmd_t cmd;
    /* 清空当前积压命令，避免过期的连续调节值拖慢最新目标的应用。 */
    while (PD_CmdQueue != NULL &&
           osMessageQueueGet(PD_CmdQueue, &cmd, NULL, 0U) == osOK)
    {
        PD_ApplyCmd(&cmd, desired, target_dirty);
    }
}

/**
 * @brief 组装并发布 PD 协商状态、能力信息和目标/已协商参数。
 * @param state 要发布的协议阶段或错误状态。
 * @param desired PDTask 当前期望配置，用于发布启用状态和目标值。
 * @param cap 当前 Source_Capabilities 解析结果；为空时能力字段保持为零。
 * @param active_mode 当前已生效合约的模式。
 * @param negotiated_mv 已确认合约的电压，单位 mV。
 * @param negotiated_ma 已确认合约的电流，单位 mA。
 * @note 只更新供界面显示的快照，不发送 PD 报文，也不改变协商状态机。
 */
static void PD_UpdateSnapshot(pd_display_state_t state,
                              const pd_desired_cfg_t *desired,
                              const pd_cap_info_t *cap,
                              pd_req_mode_t active_mode,
                              uint16_t negotiated_mv,
                              uint16_t negotiated_ma)
{
    /* 先在本地构造完整快照，再一次性发布，避免逐字段更新造成混合状态。 */
    pd_display_data_t snap = { .state = state };
    snap.enabled = desired->enabled;
    snap.active_mode = active_mode;
    snap.negotiated_mv = negotiated_mv;
    snap.negotiated_ma = negotiated_ma;
    snap.target_mv = desired->target_mv;
    snap.target_ma = desired->target_ma;
    /* 尚未收到能力报文时 cap 为空，能力成员由零初始化保持为无能力状态。 */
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

/**
 * @brief 解析 Source_Capabilities 中的固定 PDO 与 PPS APDO 能力。
 * @param packet 已接收的 Source_Capabilities 报文。
 * @param cap 输出能力摘要，函数会先清零再填入解析结果。
 * @note 调用方须保证两个指针有效；PDO 数量限制在 FUSB302_MAX_DATA_OBJECTS 内。
 */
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

    /* 固定 PDO 电压以 50mV 编码；PPS APDO 电压以 100mV、电流以 50mA 编码。 */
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

/**
 * @brief 按固定电压档或 PPS 目标构造 Request Data Object。
 * @param packet 充电器最近一次 Source_Capabilities 报文。
 * @param mode 请求模式，固定档或 PPS。
 * @param target_mv 目标电压，单位 mV。
 * @param target_ma 目标电流，单位 mA。
 * @param rdo_out 输出编码后的 32 位 RDO。
 * @param spec_rev_out 输出本次 Request 使用的 PD 版本。
 * @param used_pps_out 输出本次实际采用的请求模式。
 * @param actual_mv_out 输出按协议步进对齐后的目标电压。
 * @param actual_ma_out 输出经源端能力限制后的目标电流。
 * @retval true 成功找到匹配 PDO/APDO 并生成 RDO。
 * @retval false 目标无对应能力，或 PPS 请求不满足 PD 3.0 条件。
 * @note 调用方须保证 packet 和所有输出指针有效。
 */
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

    /* 固定档按电压精确匹配 PDO，并以 PDO 公布的最大电流填写 RDO。 */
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

    /* PPS RDO 电压步进为 20mV、电流步进为 50mA，均向下对齐。 */
    uint16_t req_mv = (uint16_t)((target_mv / 20U) * 20U);
    uint16_t req_ma = (uint16_t)((target_ma / 50U) * 50U);
    if (req_ma < PPS_MIN_MA_LIMIT)
    {
        req_ma = PPS_MIN_MA_LIMIT;
    }

    /* 多个 APDO 覆盖目标电压时，优先选择最大电流能力者。 */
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

/**
 * @brief 运行一次已接入 Sink 的 PD 会话并维持当前电源合约。
 * @param desired PDTask 期望的启停状态和输出目标，会在运行期间由命令队列更新。
 * @retval PD_SESSION_RECONNECT 会话异常或超时，需要重新检测 CC。
 * @retval PD_SESSION_HARD_RESET 已处理对端 Hard Reset，可在当前连接上重新协商。
 * @retval PD_SESSION_DISABLED 收到关闭命令，会话应结束并断开 CC。
 * @note 处理 VBUS 去抖、Source_Capabilities、Request/Accept/PS_RDY、目标变更及 PPS 刷新。
 */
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
        /* 每轮先处理新命令，关闭命令可尽快结束当前会话。 */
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
        /* 已观察到有效 VBUS 后才启用掉电去抖；短暂低电平不立即重连。 */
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

        /* FUSB302 确认 GoodCRC 后推进消息序号并开始等待 Accept。 */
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

        /* 按消息类型和 MessageID 分发报文，忽略重复消息及 GoodCRC 回显。 */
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

        /* 合约有效时处理新的调压命令；PPS 空闲期间按周期重发当前 RDO。 */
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

        /* 统一发送初始请求、用户调节请求和 PPS 周期刷新请求。 */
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

/**
 * @brief 管理 PD Sink 检测、GUI 启停命令和固定档/PPS 输出协商。
 * @param argument 任务参数，当前未使用。
 * @note 通过 PB10 接通或断开 CC 通路；异常退出后回到重连流程。
 */
void PDTask(void *argument)
{
    pd_desired_cfg_t desired = {
        .enabled = true,
        .mode = PD_REQ_MODE_PPS,
        .target_mv = PPS_DEFAULT_MV,
        .target_ma = PPS_DEFAULT_MA
    };
    bool reconnecting = false;

    (void)argument;

    for (;;)
    {
        /* 关闭状态保持 CC 断开，并阻塞等待 GUI 的开启命令。 */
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

        /* 先配置 FUSB302 的 Sink Toggle，再接通外部 CC 开关 PB10。 */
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
        /* 轮询自动 CC 检测结果；识别方向后配置接收并进入 PD 会话。 */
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
