/*
  Netcode depends on libsodium - which looks to be a fantastic open-source encryption library, but for our usage it's
  very much overkill. Firstly netcode only uses the following functions from libsodium:

  - randombytes_buf
  - crypto_aead_xchacha20poly1305_ietf_encrypt
  - crypto_aead_chacha20poly1305_ietf_decrypt

  However, libsodium is a very large library - and it doesn't support all the platforms that Simulant supports. So the
  easiest thing is to somehow reimplement these three functions without the entireity of libsodium.

  Enter monocypher which is a header + source file library that implements the chacha20poly1305 cypher. We leverage this
  instead to implement those three functions. That means we can keep compatible with upstream changes to netcode (provided
  they don't start calling new functions) without having to compile the whole of libsodium.
*/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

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
);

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
);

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
);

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
);

void randombytes_buf(void * const buf, const size_t size);
int sodium_init();

#ifdef __cplusplus
}
#endif
