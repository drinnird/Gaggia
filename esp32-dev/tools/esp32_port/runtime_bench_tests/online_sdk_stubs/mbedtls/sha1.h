#pragma once
#include <cstddef>
// Compile declarations only; SHA-1 and converter are not exercised by this fixture.
struct mbedtls_sha1_context {int placeholder;};
void mbedtls_sha1_init(mbedtls_sha1_context*);void mbedtls_sha1_free(mbedtls_sha1_context*);
int mbedtls_sha1_starts_ret(mbedtls_sha1_context*);
int mbedtls_sha1_update_ret(mbedtls_sha1_context*,const unsigned char*,size_t);
int mbedtls_sha1_finish_ret(mbedtls_sha1_context*,unsigned char*);
