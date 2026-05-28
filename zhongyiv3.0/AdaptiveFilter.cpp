#include "AdaptiveFilter.h"
#include <cmath>
#include <new>

AdaptiveFilter::AdaptiveFilter(uint8_t order, float mu, float epsilon)
    : m_order(order)
    , m_mu(mu)
    , m_epsilon(epsilon)
    , m_weights(nullptr)
    , m_delayLine(nullptr)
    , m_allocated(false)
{
    if (m_order < 1) m_order = 1;
    m_weights = new (std::nothrow) float[m_order];
    m_delayLine = new (std::nothrow) float[m_order];
    if (m_weights != nullptr && m_delayLine != nullptr) {
        m_allocated = true;
        reset();
    }
}

AdaptiveFilter::~AdaptiveFilter() {
    delete[] m_weights;
    delete[] m_delayLine;
}

void AdaptiveFilter::reset() {
    if (!m_allocated) return;
    for (uint8_t i = 0; i < m_order; i++) {
        m_weights[i] = 0.0f;
        m_delayLine[i] = 0.0f;
    }
}

float AdaptiveFilter::update(float reference, float desired) {
    if (!m_allocated) return desired;

    for (uint8_t i = m_order - 1; i > 0; i--) {
        m_delayLine[i] = m_delayLine[i - 1];
    }
    m_delayLine[0] = reference;

    float y = 0.0f;
    float energy = 0.0f;
    for (uint8_t i = 0; i < m_order; i++) {
        y += m_weights[i] * m_delayLine[i];
        energy += m_delayLine[i] * m_delayLine[i];
    }

    float e = desired - y;

    float norm = energy + m_epsilon;
    float mu_norm = m_mu / norm;
    for (uint8_t i = 0; i < m_order; i++) {
        m_weights[i] += mu_norm * e * m_delayLine[i];
    }

    return e;
}

void AdaptiveFilter::setMu(float mu) {
    if (mu >= 0.0f && mu <= 1.0f) {
        m_mu = mu;
    }
}

float AdaptiveFilter::getMu() const {
    return m_mu;
}

uint8_t AdaptiveFilter::getOrder() const {
    return m_order;
}
