/* qr.c - a QR code of version 3, level L: 29 x 29, up to 53 bytes in one block. Enough for a key, and the same shape each time.
 * After ISO/IEC 18004. */
#include "app.h"

#define DATA 55
#define ECC 15

static u8 mul(u8 a, u8 b) { u32 r = 0, x = a; while (b) { if (b & 1) r ^= x; x <<= 1; if (x & 256) x ^= 0x11d; b >>= 1; } return (u8)r; }

int qr_make(const char *text, u8 q[QR_SIZE][QR_SIZE])
{
  static u8 taken[QR_SIZE][QR_SIZE];
  u8 w[DATA + ECC], gen[ECC], root = 1;
  u32 n = st_len(text), i, j, bit = 0, bits, fmt;
  int x, y, k, up = 1;
  if (n > 53) return 0;
  /* the text: mode "bytes", its length, the letters, an end, and filling */
  memset(w, 0, sizeof w);
  w[0] = (u8)(0x40 | n >> 4); w[1] = (u8)(n << 4);
  for (i = 0; i < n; i++) { w[i + 1] |= (u8)((u8)text[i] >> 4); w[i + 2] = (u8)((u8)text[i] << 4); }
  for (i = n + 2, j = 0; i < DATA; i++, j ^= 1) w[i] = j ? 0x11 : 0xec;
  /* Reed-Solomon */
  memset(gen, 0, sizeof gen); gen[ECC - 1] = 1;
  for (i = 0; i < ECC; i++) {
    for (j = 0; j < ECC; j++) { gen[j] = mul(gen[j], root); if (j + 1 < ECC) gen[j] ^= gen[j + 1]; }
    root = mul(root, 2);
  }
  for (i = 0; i < DATA; i++) {
    u8 f = w[i] ^ w[DATA];
    for (j = 0; j + 1 < ECC; j++) w[DATA + j] = w[DATA + j + 1];
    w[DATA + ECC - 1] = 0;
    for (j = 0; j < ECC; j++) w[DATA + j] ^= mul(gen[j], f);
  }
  /* what is always there: three corners, the lines between them, the small square, one dark dot */
  memset(q, 0, QR_SIZE * QR_SIZE); memset(taken, 0, sizeof taken);
  for (i = 0; i < QR_SIZE; i++) { q[6][i] = q[i][6] = !(i & 1); taken[6][i] = taken[i][6] = 1; }
  for (k = 0; k < 3; k++) for (y = -1; y < 8; y++) for (x = -1; x < 8; x++) {
    int X = x + (k == 1 ? QR_SIZE - 7 : 0), Y = y + (k == 2 ? QR_SIZE - 7 : 0), dx = x < 3 ? 3 - x : x - 3, dy = y < 3 ? 3 - y : y - 3, d = dx > dy ? dx : dy;
    if (X < 0 || Y < 0 || X >= QR_SIZE || Y >= QR_SIZE) continue;
    q[Y][X] = d != 2 && d != 4; taken[Y][X] = 1;
  }
  for (y = -2; y < 3; y++) for (x = -2; x < 3; x++) { int d = x * x > y * y ? x * x : y * y; q[22 + y][22 + x] = d != 1; taken[22 + y][22 + x] = 1; }
  /* level L and mask 0, twice */
  fmt = 1u << 3; bits = fmt;
  for (i = 0; i < 10; i++) bits = bits << 1 ^ (bits >> 9) * 0x537;
  fmt = (fmt << 10 | bits) ^ 0x5412;
  for (i = 0; i < 15; i++) {
    u8 v = fmt >> i & 1;
    int a = i < 6 ? (int)i : i < 8 ? (int)i + 1 : 0;
    if (i < 8) { q[a][8] = v; taken[a][8] = 1; } else { a = i == 8 ? 7 : 14 - (int)i; q[8][a] = v; taken[8][a] = 1; }
    if (i < 8) { q[8][QR_SIZE - 1 - i] = v; taken[8][QR_SIZE - 1 - i] = 1; } else { q[QR_SIZE - 15 + i][8] = v; taken[QR_SIZE - 15 + i][8] = 1; }
  }
  q[QR_SIZE - 8][8] = 1; taken[QR_SIZE - 8][8] = 1;
  /* the bits, in pairs of columns from the right, up and down */
  for (x = QR_SIZE - 1; x > 0; x -= 2, up = !up) {
    if (x == 6) x--;
    for (k = 0; k < QR_SIZE; k++) for (j = 0; j < 2; j++) {
      int X = x - (int)j, Y = up ? QR_SIZE - 1 - k : k;
      if (taken[Y][X]) continue;
      q[Y][X] = (bit < 8 * (DATA + ECC) ? w[bit / 8] >> (7 - bit % 8) & 1 : 0) ^ !((X + Y) & 1);
      bit++;
    }
  }
  return 1;
}
