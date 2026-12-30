/* Project ITERUM: runs the checks of the ported DSP cores. */
#include "dsp_test.h"

#include <stdio.h>

static int checks, failures;

void check_eq(const char *file, int line, const char *name, u32 got, u32 want)
{
    checks++;
    if (got != want) {
        failures++;
        fprintf(stderr, "%s:%d: %s: got %08X, want %08X\n", file, line, name, (unsigned)got, (unsigned)want);
    }
}

int main(void)
{
    test_dsp_cpu();
    test_dsp_chip();
    test_radio_dsp();
    if (failures) {
        fprintf(stderr, "%d of %d DSP checks failed\n", failures, checks);
        return 1;
    }
    printf("%d DSP checks passed\n", checks);
    return 0;
}
