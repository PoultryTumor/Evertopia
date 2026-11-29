/*
 * Vendored zero-dependency single-header audio decoders for Evertopia's
 * Custom Soundtrack System:
 *   - dr_flac.h  (FLAC + Vorbis comment metadata)
 *   - dr_mp3.h   (MP3 streaming + seeking)
 *   - dr_wav.h   (WAV streaming + seeking)
 *   - stb_vorbis.c (OGG Vorbis streaming + Vorbis comment metadata)
 *
 * All four libraries are public domain / MIT-0 / MIT licensed.
 */

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wtype-limits"
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wunused-but-set-variable"
#endif
#endif

#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"

#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"

#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"

#include "stb_vorbis.c"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
