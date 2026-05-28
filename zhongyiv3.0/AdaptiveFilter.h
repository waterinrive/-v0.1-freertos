#ifndef ADAPTIVE_FILTER_H
#define ADAPTIVE_FILTER_H

#include <cstdint>
#include <cstring>

class AdaptiveFilter {
public:
    /**
     * @param order Number of filter taps (delay line length)
     * @param mu    Learning rate (normalized step size). Default 0.1
     * @param epsilon Small constant to prevent division by zero in normalization
     */
    AdaptiveFilter(uint8_t order = 16, float mu = 0.1f, float epsilon = 1e-6f);

    /**
     * Destructor: free heap-allocated buffers
     */
    ~AdaptiveFilter();

    /**
     * Process one sample: predict vibration component and cancel it.
     * @param reference  Reference signal d(n) — motor current RMS (0.0-1.0 normalized)
     * @param desired    Desired signal x(n) — FSR reading with vibration noise
     * @return float     Clean output e(n) = desired - predicted vibration
     *
     * Algorithm:
     *   1. Shift delay line: d_buf[i] = d_buf[i-1]
     *   2. Insert new reference: d_buf[0] = reference
     *   3. Predict: y = sum(w[i] * d_buf[i]) for i in 0..order-1
     *   4. Error: e = desired - y
     *   5. Normalized energy: energy = sum(d_buf[i]^2) + epsilon
     *   6. Update weights: w[i] += mu * e * d_buf[i] / energy
     *   7. Return e
     */
    float update(float reference, float desired);

    /**
     * Reset filter state: clear delay line, reset weights to zero.
     */
    void reset();

    /**
     * Set learning rate (0.0 to 1.0, typical 0.01-0.3)
     */
    void setMu(float mu);

    /**
     * Get current learning rate
     */
    float getMu() const;

    /**
     * Get filter order
     */
    uint8_t getOrder() const;

private:
    uint8_t m_order;               // Filter taps
    float m_mu;                    // Learning rate
    float m_epsilon;               // Normalization divisor guard
    float* m_weights;              // Adaptive weights [order]
    float* m_delayLine;            // Reference signal delay line [order]
    bool m_allocated;              // Heap allocation flag
};

#endif // ADAPTIVE_FILTER_H
