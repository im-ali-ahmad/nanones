#ifndef NANONES_SERIAL_H
#define NANONES_SERIAL_H

#include "core/types.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SerialMode {
  SERIAL_COUNT,
  SERIAL_WRITE,
  SERIAL_CHECK,
  SERIAL_LOAD
} SerialMode;

typedef struct Serial {
  SerialMode mode;
  u8        *out;
  const u8  *in;
  size       cap;
  size       pos;
  bool       ok;
} Serial;

static inline Serial
serial_make(SerialMode mode, u8 *out, const u8 *in, size cap) {
  Serial s = {
    .mode = mode, .out = out, .in = in, .cap = cap, .pos = 0, .ok = true
  };

  if (
    (mode == SERIAL_WRITE && out == NULL) ||
    ((mode == SERIAL_CHECK || mode == SERIAL_LOAD) && in == NULL)
  ) {
    s.ok = false;
  }

  return s;
}

static inline Serial serial_counter(void) {
  return serial_make(SERIAL_COUNT, NULL, NULL, SIZE_MAX);
}

static inline Serial serial_writer(u8 *out, size cap) {
  return serial_make(SERIAL_WRITE, out, NULL, cap);
}

static inline Serial serial_reader(SerialMode mode, const u8 *in, size cap) {
  return serial_make(mode, NULL, in, cap);
}

static inline bool serial_reading(const Serial *s) {
  return s->mode == SERIAL_CHECK || s->mode == SERIAL_LOAD;
}

static inline bool serial_commit(const Serial *s) {
  return s->mode == SERIAL_LOAD && s->ok;
}

static inline bool serial_reserve(Serial *s, size qty) {
  if (!s->ok || s->pos > s->cap || qty > s->cap - s->pos) {
    s->ok = false;
    return false;
  }

  return true;
}

static inline void serial_require(Serial *s, bool condition) {
  if (serial_reading(s) && !condition) {
    s->ok = false;
  }
}

static inline u64 serial_uint(Serial *s, u64 value, unsigned width) {
  if (width == 0 || width > 8 || !serial_reserve(s, width)) {
    s->ok = false;
    return value;
  }

  if (s->mode == SERIAL_WRITE) {
    for (unsigned i = 0; i < width; i++) {
      s->out[s->pos + i] = (u8)(value >> (i * 8));
    }
  } else if (serial_reading(s)) {
    value = 0;

    for (unsigned i = 0; i < width; i++) {
      value |= (u64)s->in[s->pos + i] << (i * 8);
    }
  }

  s->pos += width;
  return value;
}

static inline void serial_u8(Serial *s, u8 *value) {
  u64 result = serial_uint(s, *value, 1);

  if (serial_commit(s)) {
    *value = (u8)result;
  }
}

static inline void serial_u16(Serial *s, u16 *value) {
  u64 result = serial_uint(s, *value, 2);

  if (serial_commit(s)) {
    *value = (u16)result;
  }
}

static inline void serial_u32(Serial *s, u32 *value) {
  u64 result = serial_uint(s, *value, 4);

  if (serial_commit(s)) {
    *value = (u32)result;
  }
}

static inline void serial_u64(Serial *s, u64 *value) {
  u64 result = serial_uint(s, *value, 8);

  if (serial_commit(s)) {
    *value = result;
  }
}

static inline void serial_i8(Serial *s, i8 *value) {
  u8 result = (u8)*value;

  serial_u8(s, &result);

  if (serial_commit(s)) {
    *value = (i8)result;
  }
}

static inline void serial_i16(Serial *s, i16 *value) {
  u16 result = (u16)*value;

  serial_u16(s, &result);

  if (serial_commit(s)) {
    *value = (i16)result;
  }
}

static inline void serial_i32(Serial *s, i32 *value) {
  u32 result = (u32)*value;

  serial_u32(s, &result);

  if (serial_commit(s)) {
    *value = (i32)result;
  }
}

static inline void serial_i64(Serial *s, i64 *value) {
  u64 result = (u64)*value;

  serial_u64(s, &result);

  if (serial_commit(s)) {
    *value = (i64)result;
  }
}

static inline void serial_bool(Serial *s, bool *value) {
  u8 result = *value ? 1 : 0;

  serial_u8(s, &result);
  serial_require(s, result <= 1);

  if (serial_commit(s)) {
    *value = result != 0;
  }
}

static inline void serial_u8_max(Serial *s, u8 *value, u8 max) {
  u8 result = *value;

  serial_u8(s, &result);
  serial_require(s, result <= max);

  if (serial_commit(s)) {
    *value = result;
  }
}

static inline void serial_u16_max(Serial *s, u16 *value, u16 max) {
  u16 result = *value;

  serial_u16(s, &result);
  serial_require(s, result <= max);

  if (serial_commit(s)) {
    *value = result;
  }
}

static inline void serial_u32_max(Serial *s, u32 *value, u32 max) {
  u32 result = *value;

  serial_u32(s, &result);
  serial_require(s, result <= max);

  if (serial_commit(s)) {
    *value = result;
  }
}

static inline void serial_u64_max(Serial *s, u64 *value, u64 max) {
  u64 result = *value;

  serial_u64(s, &result);
  serial_require(s, result <= max);

  if (serial_commit(s)) {
    *value = result;
  }
}

static inline void serial_expect_u8(Serial *s, u8 expected) {
  u8 value = expected;

  serial_u8(s, &value);
  serial_require(s, value == expected);
}

static inline void serial_expect_u16(Serial *s, u16 expected) {
  u16 value = expected;

  serial_u16(s, &value);
  serial_require(s, value == expected);
}

static inline void serial_expect_u32(Serial *s, u32 expected) {
  u32 value = expected;

  serial_u32(s, &value);
  serial_require(s, value == expected);
}

static inline void serial_expect_u64(Serial *s, u64 expected) {
  u64 value = expected;

  serial_u64(s, &value);
  serial_require(s, value == expected);
}

static inline void serial_bytes(Serial *s, void *data, size qty) {
  if (!serial_reserve(s, qty)) {
    return;
  }

  if (qty != 0 && s->mode == SERIAL_WRITE) {
    memcpy(s->out + s->pos, data, qty);
  } else if (qty != 0 && s->mode == SERIAL_LOAD) {
    memcpy(data, s->in + s->pos, qty);
  }

  s->pos += qty;
}

static inline void serial_f64(Serial *s, double *value) {
  u64    bits;
  double result;

  memcpy(&bits, value, sizeof(bits));
  bits = serial_uint(s, bits, 8);
  memcpy(&result, &bits, sizeof(result));

  serial_require(s, isfinite(result));

  if (serial_commit(s)) {
    *value = result;
  }
}

static inline void serial_flags(Serial *s, bool *flags, size qty) {
  size bytes = qty / 8 + (qty % 8 != 0);

  if (!serial_reserve(s, bytes)) {
    return;
  }

  if (s->mode == SERIAL_WRITE || s->mode == SERIAL_COUNT) {
    for (size i = 0; i < bytes; i++) {
      u8 bits = 0;

      for (unsigned bit = 0; bit < 8; bit++) {
        size index = i * 8 + bit;

        if (index < qty && flags[index]) {
          bits |= (u8)(1u << bit);
        }
      }

      if (s->mode == SERIAL_WRITE) {
        s->out[s->pos + i] = bits;
      }
    }
  } else {
    for (size i = 0; i < bytes; i++) {
      u8 bits = s->in[s->pos + i];

      if (i == bytes - 1 && qty % 8 != 0) {
        u8 mask = (u8)(0xFFu << (qty % 8));
        serial_require(s, (bits & mask) == 0);
      }

      if (s->mode == SERIAL_LOAD && s->ok) {
        for (unsigned bit = 0; bit < 8; bit++) {
          size index = i * 8 + bit;

          if (index < qty) {
            flags[index] = ((bits >> bit) & 1u) != 0;
          }
        }
      }
    }
  }

  s->pos += bytes;
}

static inline bool serial_finish(Serial *s) {
  return s->ok && s->pos == s->cap;
}

#ifdef __cplusplus
}
#endif

#endif