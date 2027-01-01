#ifndef TYPES_H
#define TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef int8_t  i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;

typedef float  f32;
typedef double f64;

typedef size_t size;

typedef struct GlobalMemory GlobalMemory;
typedef void (*ReadMemory)(GlobalMemory *memory, u16 addr, u8 *val);
typedef void (*WriteMemory)(GlobalMemory *memory, u16 addr, const u8 val);

typedef enum NesRegion : u8 { NTSC, PAL, DENDY } NesRegion;
typedef enum NesMirroring : u8 {
  HORIZONTAL,
  VERTICAL,
  FOURSCREEN,
  SINGLE0,
  SINGLE1
} NesMirroring;

typedef struct Memory {
  u8  *content;
  size qty;
} Memory;

static inline Memory Memory_new(size qty) {
  Memory mem = {
    (u8 *)calloc(qty, sizeof(u8)),
    qty,
  };

  if (!mem.content) {
    mem.content = NULL;
    mem.qty     = 0;
  }

  return mem;
}

static inline void Memory_dump(Memory *mem) {
  if (mem) {
    if (mem->content) {
      free(mem->content);
      mem->content = NULL;
    }

    mem->qty = 0;
  }
}

typedef u32 framebuffer[61440];

static const f64 PULSE_OUT[31] = {
  0.0,  0.01, 0.02, 0.03, 0.04, 0.06, 0.07, 0.08, 0.09, 0.1,  0.1,
  0.11, 0.12, 0.13, 0.14, 0.15, 0.16, 0.17, 0.17, 0.18, 0.19, 0.2,
  0.2,  0.21, 0.22, 0.22, 0.23, 0.24, 0.24, 0.25, 0.26,
};

static const f64 TND_OUT[203] = {
  0.0,  0.01, 0.01, 0.02, 0.03, 0.03, 0.04, 0.05, 0.05, 0.06, 0.06, 0.07, 0.08,
  0.08, 0.09, 0.1,  0.1,  0.11, 0.11, 0.12, 0.12, 0.13, 0.14, 0.14, 0.15, 0.15,
  0.16, 0.16, 0.17, 0.17, 0.18, 0.18, 0.19, 0.2,  0.2,  0.21, 0.21, 0.22, 0.22,
  0.23, 0.23, 0.24, 0.24, 0.25, 0.25, 0.26, 0.26, 0.26, 0.27, 0.27, 0.28, 0.28,
  0.29, 0.29, 0.3,  0.3,  0.31, 0.31, 0.32, 0.32, 0.32, 0.33, 0.33, 0.34, 0.34,
  0.35, 0.35, 0.35, 0.36, 0.36, 0.37, 0.37, 0.37, 0.38, 0.38, 0.39, 0.39, 0.39,
  0.4,  0.4,  0.41, 0.41, 0.41, 0.42, 0.42, 0.42, 0.43, 0.43, 0.43, 0.44, 0.44,
  0.45, 0.45, 0.45, 0.46, 0.46, 0.46, 0.47, 0.47, 0.47, 0.48, 0.48, 0.48, 0.49,
  0.49, 0.49, 0.5,  0.5,  0.5,  0.51, 0.51, 0.51, 0.52, 0.52, 0.52, 0.53, 0.53,
  0.53, 0.53, 0.54, 0.54, 0.54, 0.55, 0.55, 0.55, 0.56, 0.56, 0.56, 0.56, 0.57,
  0.57, 0.57, 0.58, 0.58, 0.58, 0.58, 0.59, 0.59, 0.59, 0.6,  0.6,  0.6,  0.6,
  0.61, 0.61, 0.61, 0.61, 0.62, 0.62, 0.62, 0.62, 0.63, 0.63, 0.63, 0.63, 0.64,
  0.64, 0.64, 0.64, 0.65, 0.65, 0.65, 0.65, 0.66, 0.66, 0.66, 0.66, 0.67, 0.67,
  0.67, 0.67, 0.68, 0.68, 0.68, 0.68, 0.68, 0.69, 0.69, 0.69, 0.69, 0.7,  0.7,
  0.7,  0.7,  0.7,  0.71, 0.71, 0.71, 0.71, 0.72, 0.72, 0.72, 0.72, 0.72, 0.73,
  0.73, 0.73, 0.73, 0.73, 0.74, 0.74, 0.74, 0.74,
};

static u8
byte(bool b7, bool b6, bool b5, bool b4, bool b3, bool b2, bool b1, bool b0) {
  return (b7 ? 0x80 : 0) | (b6 ? 0x40 : 0) | (b5 ? 0x20 : 0) | (b4 ? 0x10 : 0) |
         (b3 ? 8 : 0) | (b2 ? 4 : 0) | (b1 ? 2 : 0) | (b0 ? 1 : 0);
}

static bool get_bit(u8 val, u8 bit) {
  return val & bit;
}

static void load_16_bit(u8 *d, size *index, u16 val) {
  size i = *index;
  d[i++] = (val >> 8) & 0xFF;
  d[i++] = val & 0xFF;
  *index = i;
}

static u16 unload_16_bit(u8 *d, size *index) {
  size i   = *index;
  u16  val = (u16)d[i++] << 8;
  val |= d[i++];
  *index = i;
  return val;
}

static void load_32_bit(u8 *d, size *index, u32 val) {
  load_16_bit(d, index, (val >> 16) & 0xFFFF);
  load_16_bit(d, index, val & 0xFFFF);
}

static u32 unload_32_bit(u8 *d, size *index) {
  u32 val = (u32)unload_16_bit(d, index) << 16;
  val |= unload_16_bit(d, index);
  return val;
}

static void load_64_bit(u8 *d, size *index, u64 val) {
  load_32_bit(d, index, (val >> 32) & 0xFFFFFFFF);
  load_32_bit(d, index, val & 0xFFFFFFFF);
}

static u64 unload_64_bit(u8 *d, size *index) {
  u64 val = (u64)unload_32_bit(d, index) << 32;
  val |= unload_32_bit(d, index);
  return val;
}

static void load_f64(u8 *d, size *index, f64 val) {
  u64 bits;
  memcpy(&bits, &val, sizeof(bits));
  load_64_bit(d, index, bits);
}

static f64 unload_f64(u8 *d, size *index) {
  u64 raw = unload_64_bit(d, index);
  f64 val;
  memcpy(&val, &raw, sizeof(val));
  return val;
}

const static u32 COLOR_PALETTE_NTSC[64] = {
  0xFF666666, 0xFF002A88, 0xFF1412A7, 0xFF3B00A4, 0xFF5C007E, 0xFF6E0040,
  0xFF6C0600, 0xFF561D00, 0xFF333500, 0xFF0B4800, 0xFF005200, 0xFF004F08,
  0xFF00404D, 0xFF000000, 0xFF000000, 0xFF000000, 0xFFADADAD, 0xFF155FD9,
  0xFF4240FF, 0xFF7527FE, 0xFFA01ACC, 0xFFB71E7B, 0xFFB53120, 0xFF994E00,
  0xFF6B6D00, 0xFF388700, 0xFF0C9300, 0xFF008F32, 0xFF007C8D, 0xFF000000,
  0xFF000000, 0xFF000000, 0xFFFFFEFF, 0xFF64B0FF, 0xFF9290FF, 0xFFC676FF,
  0xFFF36AFF, 0xFFFE6ECC, 0xFFFE8170, 0xFFEA9E22, 0xFFBCBE00, 0xFF88D800,
  0xFF5CE430, 0xFF45E082, 0xFF48CDDE, 0xFF4F4F4F, 0xFF000000, 0xFF000000,
  0xFFFFFEFF, 0xFFC0DFFF, 0xFFD3D2FF, 0xFFE8C8FF, 0xFFFBC2FF, 0xFFFEC4EA,
  0xFFFECCC5, 0xFFF2DAA3, 0xFFE4E4A4, 0xFFCCEB94, 0xFFB3F2AC, 0xFFA5ECB8,
  0xFFA9DFEF, 0xFFB8B8B8, 0xFF000000, 0xFF000000,
};

const static u32 COLOR_PALETTE_PAL[64] = {
  0xFF717372, 0xFF002F8E, 0xFF1015B4, 0xFF3700AF, 0xFF62008E, 0xFF750047,
  0xFF710200, 0xFF5F1C00, 0xFF3B3800, 0xFF0E4B00, 0xFF005700, 0xFF005902,
  0xFF004649, 0xFF000000, 0xFF000000, 0xFF000000, 0xFFBEBEBE, 0xFF1068E2,
  0xFF3F45FF, 0xFF772AFF, 0xFFA81CE1, 0xFFC21E89, 0xFFC23128, 0xFFA65000,
  0xFF767300, 0xFF3F8E00, 0xFF0F9D00, 0xFF00992A, 0xFF00878E, 0xFF000000,
  0xFF000000, 0xFF000000, 0xFFFFFFFF, 0xFF6AC2FF, 0xFF999EFF, 0xFFD284FF,
  0xFFFF76FF, 0xFFFF78E5, 0xFFFF8B82, 0xFFFFAA2F, 0xFFD0CD00, 0xFF99E800,
  0xFF6AF730, 0xFF4CF384, 0xFF4EE1E8, 0xFF585A57, 0xFF000000, 0xFF000000,
  0xFFFFFFFF, 0xFFCEF3FF, 0xFFE4E7FF, 0xFFF8D9FF, 0xFFFFD4FF, 0xFFFFD6FF,
  0xFFFFDCD7, 0xFFFFEAB6, 0xFFF7F6A1, 0xFFE3FFA4, 0xFFCFFFB6, 0xFFC2FFD9,
  0xFFC4FFFF, 0xFFC9C9C9, 0xFF000000, 0xFF000000,
};

const static u32 COLOR_PALETTE_DENDY[64] = {
  0xFF717372, 0xFF002F8E, 0xFF1015B4, 0xFF3700AF, 0xFF62008E, 0xFF750047,
  0xFF710200, 0xFF5F1C00, 0xFF3B3800, 0xFF0E4B00, 0xFF005700, 0xFF005902,
  0xFF004649, 0xFF000000, 0xFF000000, 0xFF000000, 0xFFBEBEBE, 0xFF1068E2,
  0xFF3F45FF, 0xFF772AFF, 0xFFA81CE1, 0xFFC21E89, 0xFFC23128, 0xFFA65000,
  0xFF767300, 0xFF3F8E00, 0xFF0F9D00, 0xFF00992A, 0xFF00878E, 0xFF000000,
  0xFF000000, 0xFF000000, 0xFFFFFFFF, 0xFF6AC2FF, 0xFF999EFF, 0xFFD284FF,
  0xFFFF76FF, 0xFFFF78E5, 0xFFFF8B82, 0xFFFFAA2F, 0xFFD0CD00, 0xFF99E800,
  0xFF6AF730, 0xFF4CF384, 0xFF4EE1E8, 0xFF585A57, 0xFF000000, 0xFF000000,
  0xFFFFFFFF, 0xFFCEF3FF, 0xFFE4E7FF, 0xFFF8D9FF, 0xFFFFD4FF, 0xFFFFD6FF,
  0xFFFFDCD7, 0xFFFFEAB6, 0xFFF7F6A1, 0xFFE3FFA4, 0xFFCFFFB6, 0xFFC2FFD9,
  0xFFC4FFFF, 0xFFC9C9C9, 0xFF000000, 0xFF000000,
};

#endif
