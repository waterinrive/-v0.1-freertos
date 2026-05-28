#ifndef BLE_MANAGER_H
#define BLE_MANAGER_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <NimBLEServer.h>
#include <NimBLEDevice.h>
#include <NimBLEUtils.h>
#include <NimBLEAdvertising.h>
#include "CommonTypes.h"

class BLEManager {
public:
    BLEManager(Stream* logStream, QueueHandle_t commandQueue, SemaphoreHandle_t i2cMutex = nullptr);
    ~BLEManager();

    bool begin();
    void startAdvertising();
    void stopAdvertising();
    bool isConnected() const { return m_connected; }
    bool isEnabled() const { return m_enabled; }
    void setConnected(bool connected) { m_connected = connected; }
    bool isAdvertisingActive() const { return m_advertisingActive; }

    void notifyPressureData(const PressLevel* levels);
    void notifySystemState(SystemState state);
    void handleModeCommand(uint8_t command);
    Stream* getLogStream() const { return m_logStream; }

    static const char* DEVICE_NAME;
    static const char* SERVICE_UUID;
    static const char* MODE_CHAR_UUID;
    static const char* PRESSURE_CHAR_UUID;

    static BLEManager* s_instance;

private:
    Stream* m_logStream;
    QueueHandle_t m_commandQueue;
    SemaphoreHandle_t m_i2cMutex;

    NimBLEServer* m_server;
    NimBLECharacteristic* m_modeCharacteristic;
    NimBLECharacteristic* m_pressureCharacteristic;
    NimBLEAdvertising* m_advertising;

    bool m_initialized;
    bool m_enabled;
    bool m_connected;
    bool m_advertisingActive;
};

#endif
