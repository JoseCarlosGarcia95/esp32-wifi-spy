#include <assert.h>
#include "../src/motion.h"

int main(void) {
    motion_t m = {0};
    int8_t iq[128] = {0};
    iq[0] = 100; // invalid first word
    assert(!sample(&m, iq, 0));
    for (int i = 0; i <= 200; i++) {
        for (int k = 2; k < 64; k++) iq[2*k] = i%2 ? 10 : 30;
        assert(sample(&m, iq, i*50));
        if (i < 200) assert(!m.ready);
    }
    assert(m.ready && !m.active);
    for (int i = 201; i <= 220; i++) {
        for (int k = 2; k < 24; k++) iq[2*k] = i%2 ? 5 : 40;
        assert(sample(&m, iq, i*50));
    }
    assert(m.active);
    for (int i = 221; i <= 260; i++) sample(&m, iq, i*50);
    assert(!m.active && m.ready);
    sample(&m, iq, 15000);
    assert(!m.ready && !m.active);
}
