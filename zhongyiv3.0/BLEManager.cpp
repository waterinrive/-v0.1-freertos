#include "BLEManager.h"
#include "main.h"

BLEManager* BLEManager::s_instance = nullptr;

const char* BLEManager::DEVICE_NAME = "TCM-Pulse";
const char* BLEManager::SERVICE_UUID = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
const char* BLEManager::MODE_CHAR_UUID = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";
const char* BLEManager::PRESSURE_CHAR_UUID = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";

namespace {
class ServerCallbacksImpl : public NimBLEServerCallbacks {
public:
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
        (void)pServer;
        (void)connInfo;
        if (BLEManager::s_instance != nullptr) {
            BLEManager::s_instance->setConnected(true);
            if (BLEManager::s_instance->getLogStream() != nullptr) {
                BLEManager::s_instance->getLogStream()->println("[BLE] Client connected");
            }
        }
    }

    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
        (void)connInfo;
        (void)reason;
        if (BLEManager::s_instance != nullptr) {
            BLEManager::s_instance->setConnected(false);
            if (BLEManager::s_instance->getLogStream() != nullptr) {
                BLEManager::s_instance->getLogStream()->println("[BLE] Client disconnected");
            }
            if (BLEManager::s_instance->isEnabled() && BLEManager::s_instance->isAdvertisingActive()) {
                pServer->startAdvertising();
            }
        }
    }
};

class ModeCharacteristicCallbacks : public NimBLECharacteristicCallbacks {
public:
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override {
        (void)connInfo;
        if (BLEManager::s_instance == nullptr) {
            return;
        }

        std::string value = pCharacteristic->getValue();
        if (value.empty()) {
            return;
        }

        BLEManager::s_instance->handleModeCommand(static_cast<uint8_t>(value[0]));
    }
};

ServerCallbacksImpl s_serverCallbacks;
ModeCharacteristicCallbacks s_modeCallbacks;
}

BLEManager::BLEManager(Stream* logStream, QueueHandle_t commandQueue, SemaphoreHandle_t i2cMutex)
    : m_logStream(logStream)
    , m_commandQueue(commandQueue)
    , m_i2cMutex(i2cMutex)
    , m_server(nullptr)
    , m_modeCharacteristic(nullptr)
    , m_pressureCharacteristic(nullptr)
    , m_advertising(nullptr)
    , m_initialized(false)
    , m_enabled(false)
    , m_connected(false)
    , m_advertisingActive(false)
{
    s_instance = this;
}

BLEManager::~BLEManager() {
    if (m_initialized) {
        NimBLEDevice::deinit(true);
    }
    s_instance = nullptr;
}

bool BLEManager::begin() {
    if (m_initialized) {
        return true;
    }

    NimBLEDevice::init(DEVICE_NAME);
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);
    NimBLEDevice::setSecurityAuth(false, false, false);

    m_server = NimBLEDevice::createServer();
    m_server->setCallbacks(&s_serverCallbacks);

    NimBLEService* pService = m_server->createService(SERVICE_UUID);

    m_modeCharacteristic = pService->createCharacteristic(
        MODE_CHAR_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    m_modeCharacteristic->setCallbacks(&s_modeCallbacks);

    m_pressureCharacteristic = pService->createCharacteristic(
        PRESSURE_CHAR_UUID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY
    );

    pService->start();

    m_advertising = NimBLEDevice::getAdvertising();
    m_advertising->addServiceUUID(SERVICE_UUID);
    m_advertising->setAppearance(0x00);
    m_advertising->setMinInterval(0x100);
    m_advertising->setMaxInterval(0x200);

    m_initialized = true;

    if (m_logStream != nullptr) {
        m_logStream->println("[BLE] NimBLE initialized");
    }

    return true;
}

void BLEManager::startAdvertising() {
    if (!m_initialized || m_advertisingActive) {
        return;
    }

    m_enabled = true;
    NimBLEDevice::startAdvertising();
    m_advertisingActive = true;

    if (m_logStream != nullptr) {
        m_logStream->println("[BLE] Advertising started");
    }
}

void BLEManager::stopAdvertising() {
    if (!m_initialized || !m_advertisingActive) {
        return;
    }

    NimBLEDevice::stopAdvertising();
    m_advertisingActive = false;
    m_enabled = false;

    if (m_logStream != nullptr) {
        m_logStream->println("[BLE] Advertising stopped");
    }
}

void BLEManager::notifyPressureData(const PressLevel* levels) {
    if (!m_initialized || !m_connected || m_pressureCharacteristic == nullptr || levels == nullptr) {
        return;
    }

    uint8_t data[3] = {
        static_cast<uint8_t>(levels[0]),
        static_cast<uint8_t>(levels[1]),
        static_cast<uint8_t>(levels[2])
    };

    m_pressureCharacteristic->setValue(data, sizeof(data));
    m_pressureCharacteristic->notify();
}

void BLEManager::notifySystemState(SystemState state) {
    (void)state;
}

void BLEManager::handleModeCommand(uint8_t command) {
    if (m_commandQueue == nullptr) {
        return;
    }

    QueueMessage msg;
    msg.type = QueueMessage::MSG_BLE_COMMAND;
    msg.timestamp = millis();
    msg.data.ble.command = command;
    msg.data.ble.value = 0;

    xQueueSend(m_commandQueue, &msg, pdMS_TO_TICKS(100));

    if (m_logStream != nullptr) {
        m_logStream->printf("[BLE] Received command: %u\n", command);
    }
}
