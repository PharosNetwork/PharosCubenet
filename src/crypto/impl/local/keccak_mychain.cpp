// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "keccak_chain.h"

namespace cubenet {
namespace mycrypto {

static const uint64_t RC[24] = {1ULL, 0x8082ULL, 0x800000000000808aULL, 0x8000000080008000ULL, 0x808bULL, 0x80000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL, 0x8aULL, 0x88ULL, 0x80008009ULL, 0x8000000aULL, 0x8000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL, 0x8000000000008002ULL, 0x8000000000000080ULL, 0x800aULL, 0x800000008000000aULL, 0x8000000080008081ULL, 0x8000000000008080ULL, 0x80000001ULL, 0x8000000080008008ULL};
static const uint8_t pi[24] = {10,  7, 11, 17, 18, 3, 5, 16,  8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22,  9, 6,  1};
static const uint8_t rho[24] = { 1,  3,   6, 10, 15, 21, 28, 36, 45, 55,  2, 14, 27, 41, 56,  8, 25, 43, 62, 18, 39, 61, 20, 44};

#define chain_rol(x, s) (((x) << s) | ((x) >> (64 - s)))
#define chain_REPEAT6(e) e e e e e e
#define chain_REPEAT24(e) chain_REPEAT6(e e e e)
#define chain_REPEAT5(e) e e e e e
#define chain_FOR5(v, s, e)  v = 0; chain_REPEAT5(e; v += s;)

static inline void keccakf_chain(void* state) {
  uint64_t* a = (uint64_t*)state;
  uint64_t b[5] = {0};
  uint64_t t = 0;
  uint8_t x, y;

  for (int i = 0; i < 24; i++) {
    // Theta
    chain_FOR5(x, 1,
         b[x] = 0;
         chain_FOR5(y, 5,
              b[x] ^= a[x + y]; ))
    chain_FOR5(x, 1,
         chain_FOR5(y, 5,
              a[y + x] ^= b[(x + 4) % 5] ^ chain_rol(b[(x + 1) % 5], 1); ))
    // Rho and pi
    t = a[1];
    x = 0;
    chain_REPEAT24(b[0] = a[pi[x]];
             a[pi[x]] = chain_rol(t, rho[x]);
             t = b[0];
             x++; )
    // Chi
    chain_FOR5(y,
       5,
       chain_FOR5(x, 1,
            b[x] = a[y + x];)
       chain_FOR5(x, 1,
            a[y + x] = b[x] ^ ((~b[(x + 1) % 5]) & b[(x + 2) % 5]); ))
    // Iota
    a[0] ^= RC[i];
  }
}

/******** The FIPS202-defined functions. ********/

#define chain_(S) do { S } while (0)
#define chain_mkapply_sd(NAME, S)  static inline void NAME(const uint8_t* src, uint8_t* dst, size_t len) { chain_FOR(i, 1, len, S); }
#define chain_mkapply_ds(NAME, S)  static inline void NAME(uint8_t* dst, const uint8_t* src, size_t len) { chain_FOR(i, 1, len, S); }
#define chain_FOR(i, ST, L, S) chain_(for (size_t i = 0; i < L; i += ST) { S; })

chain_mkapply_ds(xorin, dst[i] ^= src[i])  // xorin
chain_mkapply_sd(setout, dst[i] = src[i])  // setout

#define chain_Plen 200
#define chain_P keccakf_chain

#define chain_foldP(I, L, F)  while (L >= rate) { F(a, I, rate); chain_P(a); I += rate; L -= rate; }

static inline int chain_hash(uint8_t* out, size_t outlen, const uint8_t* in, size_t inlen, size_t rate, uint8_t delim) {
  if ((out == NULL) || ((in == NULL) && inlen != 0) || (rate >= chain_Plen)) {
    return -1;
  }
  uint8_t a[chain_Plen] = {0};
  // Absorb input.
  chain_foldP(in, inlen, xorin);
  // Xor in the DS and pad frame.
  a[inlen] ^= delim;
  a[rate - 1] ^= 0x80;
  // Xor in the last block.
  xorin(a, in, inlen);
  // Apply P
  chain_P(a);
  // Squeeze output.
  chain_foldP(out, outlen, setout);
  setout(a, out, outlen);
  //memset_s(a, 200, 0, 200);
  return 0;
}

#define chain_defsha3(bits)                                     \
  int sha3_##bits(uint8_t* out, size_t outlen, const uint8_t* in, size_t inlen) {              \
    if (outlen > (bits/8)) {                                      \
      return -1;                                                  \
    }                                                             \
    return chain_hash(out, outlen, in, inlen, 200 - (bits / 4), 0x06);  \
  }
#define chain_defshake(bits)                                    \
  int shake##bits(uint8_t* out, size_t outlen, const uint8_t* in, size_t inlen) {              \
    return chain_hash(out, outlen, in, inlen, 200 - (bits / 4), 0x1f);  \
  }
#define chain_defkeccak(bits)                                   \
  int keccak_##bits(uint8_t* out, size_t outlen, const uint8_t* in, size_t inlen) {            \
    if (outlen > (bits/8)) {                                      \
      return -1;                                                  \
    }                                                             \
    return chain_hash(out, outlen, in, inlen, 200 - (bits / 4), 0x01);  \
  }

/*** FIPS202 SHAKE VOFs ***/
chain_defshake(128)
chain_defshake(256)

/*** FIPS202 SHA3 FOFs ***/
chain_defsha3(224)
chain_defsha3(256)
chain_defsha3(384)
chain_defsha3(512)

chain_defkeccak(224)
chain_defkeccak(256)
chain_defkeccak(384)
chain_defkeccak(512)

}  // namespace mycrypto
}  // namespace cubenet
