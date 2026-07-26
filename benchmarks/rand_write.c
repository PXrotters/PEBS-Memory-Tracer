#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>

// PRNG for random index generation and doesn't pollute memory traces
static inline uint32_t fast_rand(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

int main() {
    size_t size = 10 * 1024 * 1024;
    volatile char *arr = calloc(size, 1);
    uint32_t rng_state = 12345;

    // split 50 million operations into 50 chunks of 1 million each
    for (int chunk = 0; chunk < 50; chunk++) {
        for (size_t i = 0; i < 1000000; i++) {
            size_t idx = fast_rand(&rng_state) % size;
            // perform a random write
            arr[idx] = 'W'; 
        }
        // 100ms pause after every million writes to allow the UI to refresh
        usleep(100000); 
    }
    
    free((void*)arr);
    return 0;
}