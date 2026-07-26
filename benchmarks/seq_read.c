#include <stdlib.h>
#include <unistd.h>

int main() {
    // 10 MB allocated with calloc to ensure physical pages are mapped by the kernel
    size_t size = 10 * 1024 * 1024;
    volatile char *arr = calloc(size, 1);
    
    // dummy variable to force the CPU to perform the read operation
    volatile long sum = 0;

    // we perform multiple passes to collect enough PEBS samples for the live plot
    for (int pass = 0; pass < 50; pass++) {
        for (size_t i = 0; i < size; i++) {
            sum += arr[i]; 
        }
        // 100ms pause after each 10MB pass to slow down the animation for the UI
        usleep(100000); 
    }
    
    free((void*)arr);
    return 0;
}