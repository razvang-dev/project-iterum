/* Project ITERUM: logging for the DSP core; see dsp_log.h. */
#include "dsp_log.h"
#include <stdarg.h>
#include <stdio.h>

static DspLogLevel g_level = DSP_LOG_WARN; /* errors and warnings only */

void dsp_log_set_level(DspLogLevel level)
{
    g_level = level;
}

int dsp_log_enabled(DspLogLevel level)
{
    return level <= g_level;
}

void dsp_log(DspLogLevel level, const char *fmt, ...)
{
    va_list ap;
    if (level > g_level) {
        return;
    }
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}
