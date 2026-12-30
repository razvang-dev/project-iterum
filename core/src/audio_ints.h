/* Project ITERUM: fixed-width integer aliases for the C audio core (the
 * synthesizer and the DSP core). Kept separate from the C++ side so the
 * synthesizer compiles as plain C99. */
#ifndef ITERUM_AUDIO_INTS_H
#define ITERUM_AUDIO_INTS_H

#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

/* Small helpers the compiler should copy into each caller, so that constant
 * arguments fold away there. */
#if defined(__GNUC__) || defined(__clang__)
#define DSP_ALWAYS_INLINE static inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define DSP_ALWAYS_INLINE static __forceinline
#else
#define DSP_ALWAYS_INLINE static inline
#endif
#define DSP_UNUSED(x) ((void)(x))

#endif
