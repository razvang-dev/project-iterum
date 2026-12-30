#include "sense.h"
#include <string.h>
/* Read on an N-Gage and on an N-Gage QD (docs/HARDWARE.md, "ADC"). The QD was on
 * a charger: without one its channel 9 is taken to read as the N-Gage's. */
void ng_asic_sense_defaults(NgSense* s,int qd){
 static const u16 ngage[]={0,288,1007,1010,682,5,480,505,328,1,14,0,650,1002};
 static const u16 other[]={21,302,1001,301,1004,6,451,463,453,1,3,10,650,999};
 memset(s,0,sizeof(*s));memcpy(s->adc,qd?other:ngage,sizeof(ngage));
 s->zocus_ref=qd?1359:1437;s->zocus_sample=qd?797:795;s->qd=qd;
}
