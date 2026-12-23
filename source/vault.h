// NSMBW-3DS - the console lock. A full build is made for up to three consoles: its
// game files are scrambled (ChaCha20) and only those consoles have the key. The first
// course's files are left as they are, so any console can play that far.
// tools/vault.py is the builder's half. Portable; tested on the host (tests/vault_test.c).
//
//   lock.bin       "NSMBWKEY", 8 bytes of the rest's SHA-256, then: how many consoles (u32,
//                  little-endian), 8 bytes to know the right key by, and per console a salt
//                  (16) and the key wrapped for it (32)
//   scrambled file "NSMBWLK1", nonce (8), the contents
//
// A console is known by a code made from the name of its folder on the SD card. The
// name itself is never stored, and can't be worked back out of the code.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define VAULT_CODE 20                                   // "XXXX-XXXX-XXXX-XXXX" and its end

void vault_code_of(const char *id0, char out[VAULT_CODE]);

typedef enum { VAULT_NONE, VAULT_OPEN, VAULT_LOCKED } VaultState;   // none: nothing is scrambled

// Reads lock.bin (from the first path that has one) with this console's code.
VaultState vault_unlock(const char *const paths[], int n, const char *code);
// No lock found, but this file is scrambled? Then the lock was taken out: locked.
VaultState vault_expect(const char *path);
VaultState vault_state(void);
const char *vault_code(void);                           // as given to vault_unlock

// fopen(path, "rb"), unscrambled on the way. NULL if it is scrambled and there is no key.
FILE *vault_fopen(const char *path);

// The next n bytes, straight into buf: a file read in small pieces takes many times as long.
size_t vault_read(FILE *f, void *buf, size_t n);

// for the tests
void vault_sha256(const void *data, size_t n, uint8_t out[32]);
void vault_chacha(const uint8_t key[32], const uint8_t nonce[8], uint64_t at, uint8_t *buf, size_t n);
