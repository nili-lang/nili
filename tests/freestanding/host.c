// stands in for the boot loader: calls into the kernel object and gives it a way to print
#include <stdint.h>
#include <stdio.h>

uint32_t kmain(uint32_t *buffer, int64_t count);
int64_t kfail(int64_t i);

void host_putc(uint8_t c) {
    putchar(c);
    fflush(stdout);
}

int main(void) {
    uint32_t buffer[3] = {1, 2, 3};
    printf("%u\n", kmain(buffer, 3));
    printf("%u %u %u\n", buffer[0], buffer[1], buffer[2]);
    fflush(stdout);
    kfail(5);
    return 0;
}
