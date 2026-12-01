#include "Task_Init.h"
#include "Hardware_InitTask.h"

// bsp
#include "key.h"
#include "adc.h"

//user任务
#include "User_Tasks.h"

//宏定义
#define ADC_QUEUE_DEPTH    2U // ADC DMA采集数据队列深度
#define KEY_QUEUE_DEPTH    8U // 缓冲整屏重绘时到达的按键事件
#define PD_CMD_QUEUE_DEPTH 4U // GUI 发送给 PDTask 的启停与调压指令队列深度


/*队列定义-------------------------*/
// Key task 中发送出的按键信息的消息队列
// 流向为 KeyTask -> LVGLtask
osMessageQueueId_t Key_MessageQueue;
// ADC DMA采集数据队列
// 流向为 ADC DMA 回调 -> ADCTask
osMessageQueueId_t ADC_MessageQueue;
// GUI -> PDTask 控制指令队列
osMessageQueueId_t PD_CmdQueue;
/* Tasks ---------------------------------------------------------------------*/
//硬件初始化任务
osThreadId_t Hardware_Init_Handle;
const osThreadAttr_t Hardware_Init_attributes = {
  .name = "Hardware_InitTask",
  .stack_size = 128 * 10,
  .priority = (osPriority_t) osPriorityHigh,
};


//按键任务初始化
osThreadId_t KeyTaskHandle;
const osThreadAttr_t KeyTask_attributes = {
  .name = "KeyTask",
  .stack_size = 128 * 10,
  .priority = (osPriority_t) osPriorityNormal,
};

//ADC采集任务初始化
osThreadId_t ADCTaskHandle;
const osThreadAttr_t ADCTask_attributes = {
  .name = "ADCTask",
  .stack_size = 128 * 10,
  .priority = (osPriority_t) osPriorityAboveNormal,
};

//LCD屏幕 LVGL显示任务初始化
osThreadId_t LCDTestTaskHandle;
const osThreadAttr_t LCDTestTask_attributes = {
  .name = "LCDTestTask",
  .stack_size = 4096, // LVGL绘制及文本格式化需要额外任务栈空间，单位为字节
  .priority = (osPriority_t) osPriorityLow,
};

// PD任务初始化
osThreadId_t PDTaksHandle;
const osThreadAttr_t PDTaks_attributes = {
  .name = "PDTaks",
  .stack_size = 128 * 10,
  .priority = (osPriority_t) osPriorityNormal,
};




void Task_Init(void *argument)
{
    /*创建消息队列*/
    Key_MessageQueue = osMessageQueueNew(KEY_QUEUE_DEPTH, sizeof(key_event_t), NULL);
    ADC_MessageQueue = osMessageQueueNew(ADC_QUEUE_DEPTH, sizeof(ADC_Block_t), NULL);//创建ADC DMA采集数据队列,每个队列消息保存一半 DMA 缓冲区的数据
    PD_CmdQueue = osMessageQueueNew(PD_CMD_QUEUE_DEPTH, sizeof(pd_cmd_t), NULL);
    if (Key_MessageQueue == NULL || ADC_MessageQueue == NULL || PD_CmdQueue == NULL)
    {
        Error_Handler();
    }
    /*创建任务*/
    Hardware_Init_Handle = osThreadNew(Hardware_InitTask, NULL, &Hardware_Init_attributes);
    KeyTaskHandle = osThreadNew(KeyTask, NULL, &KeyTask_attributes);
    LCDTestTaskHandle = osThreadNew(LCDTestTask, NULL, &LCDTestTask_attributes);
    PDTaksHandle = osThreadNew(PDTask, NULL, &PDTaks_attributes);
    if (KeyTaskHandle == NULL || LCDTestTaskHandle == NULL || PDTaksHandle == NULL)
    {
        Error_Handler();
    }
    ADCTaskHandle = osThreadNew(ADCTask, NULL, &ADCTask_attributes);
}
