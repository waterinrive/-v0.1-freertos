#ifndef MAIN_H
#define MAIN_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "CommonTypes.h"

extern TaskHandle_t xHardwareTaskHandle;

extern QueueHandle_t xBLEQueue;
extern SemaphoreHandle_t xI2C_Mutex;

class TCA9548A;
class PressureSensor;
class DRV2605LManager;
class OLEDManager;
class BLEManager;
class SysCtrl;

extern TCA9548A* g_mux;
extern PressureSensor* g_pressureSensor;
extern DRV2605LManager* g_hapticManager;
extern OLEDManager* g_displayManager;
extern BLEManager* g_bleManager;
extern SysCtrl* g_sysCtrl;

void HardwareTask(void* parameter);

#endif
