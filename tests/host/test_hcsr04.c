/*
 * Host unit test for the HC-SR04 distance conversion (no hardware needed).
 *
 * Reference points from the course handout:
 *   5824 us at 20.0 degC -> 1000 mm
 *   5824 us at  0.0 degC ->  965 mm
 *   5824 us at 30.0 degC -> 1018 mm
 *    116 us at 20.0 degC ->   20 mm (2 cm, minimum)
 *  23295 us at 20.0 degC -> 4000 mm (4 m, maximum)
 *
 * Build and run:  make -C tests/host
 */
#include <assert.h>
#include <stdio.h>

#include "../../Core/Inc/hcsr04_math.h"

int main(void)
{
    assert(hcsr04_echo_to_mm(582u, 200)  == 100u);    /* 10 cm */
    assert(hcsr04_echo_to_mm(2912u, 200) == 500u);    /* 50 cm */
    assert(hcsr04_echo_to_mm(5824u, 200) == 1000u);   /* 1 m  */
    assert(hcsr04_echo_to_mm(5824u, 0)   == 965u);
    assert(hcsr04_echo_to_mm(5824u, 300) == 1018u);
    assert(hcsr04_echo_to_mm(116u, 200)  == 20u);
    assert(hcsr04_echo_to_mm(23295u, 200) == 4000u);

    printf("test_hcsr04: 5824 us @ 20.0 C = %lu mm\n",
           (unsigned long)hcsr04_echo_to_mm(5824u, 200));
    puts("test_hcsr04: OK");
    return 0;
}
