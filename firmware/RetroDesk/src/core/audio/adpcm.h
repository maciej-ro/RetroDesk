// RetroDesk – IMA ADPCM (as in WAV format 0x11, mono): 4 bits per sample.
// A block of 256 bytes holds 505 samples: a 4-byte header (first sample, step index) + 504 nibbles.
#pragma once
#include <stdint.h>

namespace adpcm {
static const int BLOCK_BYTES = 256;
static const int BLOCK_SAMPLES = 505;

static const int8_t INDEX_TAB[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
static const int16_t STEP_TAB[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,    31,
                                     34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,   130,   143,
                                     157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,   544,   598,   658,
                                     724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,
                                     3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487, 12635, 13899,
                                     15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

struct State {
  int pred = 0;
  int index = 0;
};

inline int decodeNibble(State &s, int nib) {
  int step = STEP_TAB[s.index];
  int diff = step >> 3;
  if (nib & 4) diff += step;
  if (nib & 2) diff += step >> 1;
  if (nib & 1) diff += step >> 2;
  s.pred += (nib & 8) ? -diff : diff;
  if (s.pred > 32767) s.pred = 32767;
  if (s.pred < -32768) s.pred = -32768;
  s.index += INDEX_TAB[nib];
  if (s.index < 0) s.index = 0;
  if (s.index > 88) s.index = 88;
  return s.pred;
}

inline int encodeNibble(State &s, int sample) {
  int step = STEP_TAB[s.index];
  int diff = sample - s.pred, nib = 0;
  if (diff < 0) nib = 8, diff = -diff;
  if (diff >= step) nib |= 4, diff -= step;
  if (diff >= (step >> 1)) nib |= 2, diff -= step >> 1;
  if (diff >= (step >> 2)) nib |= 1;
  decodeNibble(s, nib);   // keep the encoder's prediction identical to the decoder's
  return nib;
}

// 505 samples -> 256 bytes
inline void encodeBlock(State &s, const int16_t *in, uint8_t *out) {
  s.pred = in[0];
  out[0] = (uint8_t)(in[0] & 0xFF);
  out[1] = (uint8_t)((uint16_t)in[0] >> 8);
  out[2] = (uint8_t)s.index;
  out[3] = 0;
  for (int i = 0; i < (BLOCK_SAMPLES - 1) / 2; i++) {
    int lo = encodeNibble(s, in[1 + i * 2]);
    int hi = encodeNibble(s, in[2 + i * 2]);
    out[4 + i] = (uint8_t)(lo | hi << 4);
  }
}

// One mono block (blockBytes long) -> samples written to out; returns the count
inline int decodeBlock(const uint8_t *in, int blockBytes, int16_t *out) {
  if (blockBytes < 4) return 0;
  State s;
  s.pred = (int16_t)(in[0] | in[1] << 8);
  s.index = in[2] > 88 ? 88 : in[2];
  int n = 0;
  out[n++] = (int16_t)s.pred;
  for (int i = 4; i < blockBytes; i++) {
    out[n++] = (int16_t)decodeNibble(s, in[i] & 15);
    out[n++] = (int16_t)decodeNibble(s, in[i] >> 4);
  }
  return n;
}
}  // namespace adpcm
