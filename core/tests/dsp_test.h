/* Ported from ngage-emu, Copyright 2026 Michael Fitzmayer, MIT licence:
 * see THIRD-PARTY-NOTICES.md. */
#ifndef ITERUM_DSP_TEST_H
#define ITERUM_DSP_TEST_H

#include "../src/audio_ints.h"

#define CHECK_EQ(name, got, want) check_eq(__FILE__, __LINE__, name, (u32)(got), (u32)(want))
void check_eq(const char *file, int line, const char *name, u32 got, u32 want);

void test_dsp_cpu(void);
void test_dsp_chip(void);
void test_radio_dsp(void);

#endif
