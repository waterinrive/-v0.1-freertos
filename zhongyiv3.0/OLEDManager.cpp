#include "OLEDManager.h"
#include "TCA9548A.h"

OLEDManager::OLEDManager(TwoWire* wire, TCA9548A* mux, SemaphoreHandle_t i2cMutex)
    : m_wire(wire)
    , m_mux(mux)
    , m_i2cMutex(i2cMutex)
    , m_display(nullptr)
    , m_displayMode(MODE_NORMAL)
    , m_pulseMode(MODE_FLOATING)
    , m_pulseRate(70)
    , m_initialized(false)
    , m_awake(true)
    , m_teachingMode(false)
    , m_lastUpdateTime(0)
{
    memset(m_levels, 0, sizeof(m_levels));
    memset(m_featureText, 0, sizeof(m_featureText));
    memset(m_diagnosisHint, 0, sizeof(m_diagnosisHint));
}

OLEDManager::~OLEDManager() {
    if (m_display != nullptr) {
        delete m_display;
        m_display = nullptr;
    }
}

bool OLEDManager::begin() {
    if (m_initialized) {
        return true;
    }

    m_display = new U8G2_SH1106_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    m_display->begin();
    m_display->setFont(u8g2_font_unifont_t_chinese2);
    m_display->setFlipMode(0);

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    m_initialized = true;
    m_awake = true;
    Serial.println("[OLED] U8g2 initialized");
    return true;
}

void OLEDManager::setMode(int mode) {
    if (mode >= 0 && mode < MODE_COUNT) {
        m_pulseMode = static_cast<PulseMode>(mode);
    }
}

void OLEDManager::setPressureLevels(const PressLevel* levels) {
    if (levels == nullptr) {
        return;
    }
    for (int i = 0; i < CHANNEL_COUNT; i++) {
        m_levels[i] = levels[i];
    }
}

void OLEDManager::setFeatureText(const char* text) {
    if (text != nullptr) {
        strncpy(m_featureText, text, sizeof(m_featureText) - 1);
        m_featureText[sizeof(m_featureText) - 1] = '\0';
    }
}

void OLEDManager::setDiagnosisHint(const char* text) {
    if (text != nullptr) {
        strncpy(m_diagnosisHint, text, sizeof(m_diagnosisHint) - 1);
        m_diagnosisHint[sizeof(m_diagnosisHint) - 1] = '\0';
    }
}

void OLEDManager::setPulseRate(int rate) {
    m_pulseRate = rate;
}

void OLEDManager::update() {
    if (!m_initialized || !m_awake) {
        return;
    }

    uint32_t now = millis();
    if (now - m_lastUpdateTime < 100) {
        return;
    }
    m_lastUpdateTime = now;

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    selectChannel();
    m_display->clearBuffer();

    if (m_teachingMode) {
        renderTeachingMode();
    } else {
        renderNormalMode();
    }

    m_display->sendBuffer();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }
}

void OLEDManager::enterTeachingMode() {
    m_teachingMode = true;
    m_displayMode = MODE_TEACHING;
}

void OLEDManager::exitTeachingMode() {
    m_teachingMode = false;
    m_displayMode = MODE_NORMAL;
}

void OLEDManager::sleep() {
    if (!m_awake) {
        return;
    }

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    selectChannel();
    m_display->sleepOn();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    m_awake = false;
    Serial.println("[OLED] Sleep mode");
}

void OLEDManager::wake() {
    if (m_awake) {
        return;
    }

    if (m_i2cMutex != nullptr) {
        xSemaphoreTake(m_i2cMutex, portMAX_DELAY);
    }

    selectChannel();
    m_display->sleepOff();

    if (m_i2cMutex != nullptr) {
        xSemaphoreGive(m_i2cMutex);
    }

    m_awake = true;
    Serial.println("[OLED] Wake up");
}

void OLEDManager::selectChannel() {
    if (m_mux != nullptr) {
        m_mux->selectChannel(TCA9548A_CH3);
    }
}

void OLEDManager::renderNormalMode() {
    m_display->setFont(u8g2_font_unifont_t_chinese2);

    char header[32];
    snprintf(header, sizeof(header), "%s %d/min", getModeName(m_pulseMode), m_pulseRate);
    m_display->drawStr(0, 12, header);

    m_display->drawHLine(0, 16, 128);

    const char* labels[3] = { "Cun:", "Guan:", "Chi:" };
    const char* levelTexts[4] = { "None", "Light", "Med", "Heavy" };

    for (int i = 0; i < 3; i++) {
        int y = 30 + i * 14;
        m_display->drawStr(0, y, labels[i]);

        int barWidth = 0;
        if (m_levels[i] == PRESS_LIGHT) barWidth = 30;
        else if (m_levels[i] == PRESS_MEDIUM) barWidth = 60;
        else if (m_levels[i] == PRESS_HEAVY) barWidth = 90;

        m_display->drawBox(30, y - 10, barWidth, 10);
        m_display->drawStr(100, y, levelTexts[m_levels[i]]);
    }

    m_display->drawHLine(0, 54, 128);

    m_display->setFont(u8g2_font_unifont_t_chinese2);
    m_display->drawStr(0, 62, m_featureText);
}

void OLEDManager::renderTeachingMode() {
    m_display->setFont(u8g2_font_unifont_t_chinese2);

    char header[32];
    snprintf(header, sizeof(header), "[TEACH] %s", getModeName(m_pulseMode));
    m_display->drawStr(0, 12, header);

    m_display->drawHLine(0, 16, 128);

    m_display->drawStr(0, 30, "Diagnosis Guide:");

    m_display->drawStr(0, 46, m_diagnosisHint);
}

const char* OLEDManager::getLevelText(PressLevel level) {
    switch (level) {
        case PRESS_NONE:   return "None";
        case PRESS_LIGHT:  return "Light";
        case PRESS_MEDIUM: return "Med";
        case PRESS_HEAVY:  return "Heavy";
        default:           return "None";
    }
}

const char* OLEDManager::getModeName(PulseMode mode) {
    switch (mode) {
        case MODE_FLOATING:  return "Floating";
        case MODE_DEEP:      return "Deep";
        case MODE_SLOW:      return "Slow";
        case MODE_RAPID:     return "Rapid";
        case MODE_SLIPPERY:  return "Slippery";
        case MODE_CHOPPY:    return "Choppy";
        case MODE_FLOODING:  return "Flooding";
        default:             return "Unknown";
    }
}
