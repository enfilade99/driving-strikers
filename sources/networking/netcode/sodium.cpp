// Copyright (C) 2025 Reality Jump and LD2K
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.


/* This is a minimal reimplementation of the functions from libsodium that are
 * used by netcode, but built on the much more portable monocypher.
 *
 * These are not identical to the sodium implementations, one difference is that
 * monocypher uses a 32 byte tag to initialise the crypto_poly1305_ctx whereas
 * sodium uses a 64 byte equivalent. Also some of the state ordering is different
 * but I don't think that matters much as that's just used to generate the MAC
 *
 * I DO NOT GUARANTEE THESE FUNCTIONS ARE SECURE! I have had to learn how these
 * cyphers work to write these functions - I AM NOT AN EXPERT!
 *
 * Crypto experts are welcome to fix my code though!
*/

#include <random>
#include <cstring>

#include "sodium.h"
#include "monocypher.h"

#define ALIGN16(x) (0x10 - (x)) & 0xf

const static uint8_t zero[128] = {0};

static void store32_le(uint8_t out[4], uint32_t in)
{
    out[0] =  in        & 0xff;
    out[1] = (in >>  8) & 0xff;
    out[2] = (in >> 16) & 0xff;
    out[3] = (in >> 24) & 0xff;
}

static void store64_le(uint8_t out[8], uint64_t in)
{
    store32_le(out, (uint32_t)in);
    store32_le(out + 4, in >> 32);
}

int sodium_init() {
    return 0;
}

int crypto_aead_xchacha20poly1305_ietf_encrypt(
    unsigned char *c,
    unsigned long long *clen_p,
    const unsigned char *m,
    unsigned long long mlen,
    const unsigned char *ad,
    unsigned long long adlen,
    const unsigned char *nsec,
    const unsigned char *npub,
    const unsigned char *k
) {
    uint8_t block0[32];  /* Sodium uses a 64byte key... */
    uint8_t mac[16];

    crypto_xchacha20(c, m, mlen, k, npub);
    crypto_xchacha20(block0, NULL, 32, k, npub);

    uint8_t sizes[16];
    store64_le(sizes + 0, adlen);
    store64_le(sizes + 8, mlen);

    crypto_poly1305_ctx poly_ctx;
    crypto_poly1305_init  (&poly_ctx, block0);
    crypto_poly1305_update(&poly_ctx, ad, adlen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(adlen));
    crypto_poly1305_update(&poly_ctx, c, mlen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(mlen));
    crypto_poly1305_update(&poly_ctx, sizes, 16);
    crypto_poly1305_final (&poly_ctx, mac);

    std::memcpy(((c + mlen)), mac, sizeof(mac));

    if(clen_p) {
        *clen_p = (mlen + sizeof(mac));
    }

    return 0;
}

int crypto_aead_xchacha20poly1305_ietf_decrypt(
    unsigned char *m,
    unsigned long long *mlen_p,
    unsigned char *nsec,
    const unsigned char *c,
    unsigned long long clen,
    const unsigned char *ad,
    unsigned long long adlen,
    const unsigned char *npub,
    const unsigned char *k
) {
    uint8_t block0[32];  /* Sodium uses a 64byte key... */
    uint8_t mac[16];
    uint8_t old_mac[16];

    clen -= sizeof(mac);

    crypto_xchacha20(block0, NULL, 32, k, npub);

    uint8_t sizes[16];
    store64_le(sizes + 0, adlen);
    store64_le(sizes + 8, clen);

    crypto_poly1305_ctx poly_ctx;
    crypto_poly1305_init  (&poly_ctx, block0);
    crypto_poly1305_update(&poly_ctx, ad, adlen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(adlen));
    crypto_poly1305_update(&poly_ctx, c, clen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(clen));
    crypto_poly1305_update(&poly_ctx, sizes, 16);
    crypto_poly1305_final (&poly_ctx, mac);

    /* Do the conversion *after* calculating the mac incase m + c are
     * the same buffer */
    crypto_xchacha20(m, c, clen, k, npub);

    std::memcpy(old_mac, (c + clen), sizeof(old_mac));

    if(std::memcmp(mac, old_mac, 16) != 0) {
        return -1;
    }

    if(mlen_p) {
        *mlen_p = clen;
    }
    return 0;
}

int crypto_aead_chacha20poly1305_ietf_decrypt(
    unsigned char *m,
    unsigned long long *mlen_p,
    unsigned char *nsec,
    const unsigned char *c,
    unsigned long long clen,
    const unsigned char *ad,
    unsigned long long adlen,
    const unsigned char *npub,
    const unsigned char *k
) {

    uint8_t block0[32];  /* Sodium uses a 64byte key... */
    uint8_t mac[16];
    uint8_t old_mac[16];

    clen -= sizeof(mac);

    crypto_ietf_chacha20(block0, 0, 32, k, npub);

    uint8_t sizes[16];
    store64_le(sizes + 0, adlen);
    store64_le(sizes + 8, clen);

    crypto_poly1305_ctx poly_ctx;
    crypto_poly1305_init  (&poly_ctx, block0);
    crypto_poly1305_update(&poly_ctx, ad, adlen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(adlen));
    crypto_poly1305_update(&poly_ctx, c, clen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(clen));
    crypto_poly1305_update(&poly_ctx, sizes, 16);
    crypto_poly1305_final (&poly_ctx, mac);

    /* Do the conversion *after* calculating the mac incase m + c are
     * the same buffer */
    crypto_ietf_chacha20(m, c, clen, k, npub);

    std::memcpy(old_mac, (c + clen), 16);

    if(std::memcmp(mac, old_mac, 16) != 0) {
        return -1;
    }

    if(mlen_p) {
        *mlen_p = clen;
    }
    return 0;
}


int crypto_aead_chacha20poly1305_ietf_encrypt(
    unsigned char *c,
    unsigned long long *clen_p,
    const unsigned char *m,
    unsigned long long mlen,
    const unsigned char *ad,
    unsigned long long adlen,
    const unsigned char *nsec,
    const unsigned char *npub,
    const unsigned char *k
) {

    crypto_ietf_chacha20(c, m, mlen, k, npub);

    uint8_t block0[32];  /* Sodium uses a 64byte key... */
    uint8_t mac[16];

    crypto_ietf_chacha20(block0, 0, 32, k, npub);

    uint8_t sizes[16];
    store64_le(sizes + 0, adlen);
    store64_le(sizes + 8, mlen);

    crypto_poly1305_ctx poly_ctx;
    crypto_poly1305_init  (&poly_ctx, block0);
    crypto_poly1305_update(&poly_ctx, ad, adlen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(adlen));
    crypto_poly1305_update(&poly_ctx, c, mlen);
    crypto_poly1305_update(&poly_ctx, zero, ALIGN16(mlen));
    crypto_poly1305_update(&poly_ctx, sizes, 16);
    crypto_poly1305_final (&poly_ctx, mac);

    std::memcpy(((c + mlen)), mac, sizeof(mac));

    if(clen_p) {
        *clen_p = (mlen + sizeof(mac));
    }

    return 0;
}


/* FIXME: This is probably a terrible insecure
 * implementation of randomness */
void randombytes_buf(void * const buf, const size_t size) {
    std::random_device engine;

    char* dst = (char*) buf;
    for(std::size_t i = 0; i < size; ) {
        dst[i++] = (uint8_t) engine();
    }
}
