/* Project ITERUM: logging for the DSP core. Quiet by default; the bridge
 * raises the level when the DSP is being traced. */
#ifndef ITERUM_DSP_LOG_H
#define ITERUM_DSP_LOG_H

typedef enum {
 DSP_LOG_ERROR = 0,
 DSP_LOG_WARN = 1,  /* the DSP did something unmodelled */
 DSP_LOG_INFO = 2,  /* start-up, devices starting and stopping */
 DSP_LOG_DEBUG = 3, /* each message and setting between the chips */
 DSP_LOG_TRACE = 4  /* each instruction */
} DspLogLevel;

/* Lets the compiler check the arguments of printf-like functions. */
#if defined(__MINGW32__) && !defined(__clang__)
#define DSP_PRINTF(fmt, args) __attribute__((format(gnu_printf, fmt, args)))
#elif defined(__GNUC__) || defined(__clang__)
#define DSP_PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define DSP_PRINTF(fmt, args)
#endif

#ifdef __cplusplus
extern "C" {
#endif
void dsp_log_set_level(DspLogLevel level);
int dsp_log_enabled(DspLogLevel level);
DSP_PRINTF(2, 3)
void dsp_log(DspLogLevel level, const char *fmt, ...);
#ifdef __cplusplus
}
#endif

#endif
