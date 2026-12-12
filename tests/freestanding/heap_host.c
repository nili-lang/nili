// gives the kernel from heap.nili a heap and a serial port, both from libc here
#include <stdint.h>
#include <stdio.h>

void kheap(void);

void host_putc(uint8_t c) {
    putchar(c);
}

int main(void) {
    kheap();
    return 0;
}
