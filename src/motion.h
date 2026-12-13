#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

typedef struct {
    uint64_t start, last;
    unsigned count;
    float bands[8], mean, m2, score, threshold;
    bool ready, active;
} motion_t;

// 20 MHz LLTF: use bins -25..-2 and 2..25, skipping DC and the first word.
static inline bool sample(motion_t *m, const int8_t iq[128], uint64_t ms) {
    float bands[8] = {0}, total = 0;
    for (int i = 0; i < 48; i++) {
        int k = i < 24 ? 39+i : i-22;
        float amp = hypotf(iq[2*k], iq[2*k+1]);
        bands[i/6] += amp;
        total += amp;
    }
    if (total == 0) return false;
    if (!m->count || ms - m->last >= 1500) *m = (motion_t){.start = ms};
    m->last = ms;
    float delta = 0;
    for (int i = 0; i < 8; i++) {
        float v = bands[i] / total;
        delta += fabsf(v - m->bands[i]);
        m->bands[i] = v;
    }
    if (!m->count) {
        m->count = 1;
        return true;
    }
    m->score += 0.25f * (delta - m->score);
    if (!m->ready) {
        float d = delta - m->mean;
        m->mean += d / m->count;
        m->m2 += d * (delta - m->mean);
        if (++m->count >= 101 && ms - m->start >= 10000) {
            m->threshold = m->mean + fmaxf(0.025f, 3 * sqrtf(m->m2 / (m->count-2)));
            m->ready = true;
        }
    } else {
        float low = m->mean + (m->threshold - m->mean) * 0.55f;
        m->active = m->score > (m->active ? low : m->threshold);
    }
    return true;
}
