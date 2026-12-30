#ifndef ITERUM_COMPANION_SENSE_H
#define ITERUM_COMPANION_SENSE_H
#include "ng_types.h"
#define NG_ADC_CHANNELS 14u
#define NG_ADC_BSI 6u
#define NG_ADC_VCHAR 9u
#define NG_ADC_ICHAR 10u
#define NG_ADC_VBAT 12u
#define NG_ADC_MAX 0x3ffu
#define NG_CHARGE_ON 256
typedef struct NgSense {
 u16 adc[NG_ADC_CHANNELS];u32 adc_reads[NG_ADC_CHANNELS];
 u16 zocus_ref,zocus_sample;u32 zocus_reads;int charger,charge_switch;
 int qd; /* which phone: the N-Gage QD */
} NgSense;
void ng_asic_sense_defaults(NgSense*,int qd);
#endif
