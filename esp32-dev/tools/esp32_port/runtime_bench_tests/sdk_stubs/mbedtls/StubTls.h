#pragma once
// Declaration-only test doubles for the pinned SDK API used by BenchNetwork.
// No cryptographic or target behavior is represented by these doubles.
#include <cstddef>
#include <cstdint>
#define MBEDTLS_SSL_IS_SERVER 1
#define MBEDTLS_SSL_TRANSPORT_STREAM 0
#define MBEDTLS_SSL_PRESET_DEFAULT 0
#define MBEDTLS_SSL_MAJOR_VERSION_3 3
#define MBEDTLS_SSL_MINOR_VERSION_3 3
#define MBEDTLS_SSL_VERIFY_NONE 0
#define MBEDTLS_SSL_RENEGOTIATION 1
#define MBEDTLS_SSL_RENEGOTIATION_DISABLED 0
#define MBEDTLS_SSL_HANDSHAKE_OVER 16
#define MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256 0xc02b
#define MBEDTLS_PK_ECKEY 2
#define MBEDTLS_ECP_DP_SECP256R1 3
#define MBEDTLS_MD_SHA256 6
#define MBEDTLS_X509_CRT_VERSION_3 2
#define MBEDTLS_X509_KU_DIGITAL_SIGNATURE 0x80
#define MBEDTLS_OID_SUBJECT_ALT_NAME "\x55\x1d\x11"
#define MBEDTLS_OID_SIZE(x) (sizeof(x)-1)
#define MBEDTLS_ERR_SSL_WANT_READ -1
#define MBEDTLS_ERR_SSL_WANT_WRITE -2
#define MBEDTLS_ERR_SSL_INTERNAL_ERROR -3
#define MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY -4
struct mbedtls_ssl_context {int state;};struct mbedtls_ssl_config {};struct mbedtls_pk_context {};struct mbedtls_x509_crt {struct {unsigned char* p;size_t len;} raw;};struct mbedtls_x509write_cert {};struct mbedtls_mpi {};
using rng_fn=int(*)(void*,unsigned char*,size_t);
void mbedtls_ssl_init(mbedtls_ssl_context*);void mbedtls_ssl_free(mbedtls_ssl_context*);void mbedtls_ssl_config_init(mbedtls_ssl_config*);void mbedtls_ssl_config_free(mbedtls_ssl_config*);void mbedtls_pk_init(mbedtls_pk_context*);void mbedtls_pk_free(mbedtls_pk_context*);void mbedtls_x509_crt_init(mbedtls_x509_crt*);void mbedtls_x509_crt_free(mbedtls_x509_crt*);
int mbedtls_ssl_config_defaults(mbedtls_ssl_config*,int,int,int);void mbedtls_ssl_conf_min_version(mbedtls_ssl_config*,int,int);void mbedtls_ssl_conf_max_version(mbedtls_ssl_config*,int,int);void mbedtls_ssl_conf_ciphersuites(mbedtls_ssl_config*,const int*);void mbedtls_ssl_conf_rng(mbedtls_ssl_config*,rng_fn,void*);void mbedtls_ssl_conf_authmode(mbedtls_ssl_config*,int);void mbedtls_ssl_conf_renegotiation(mbedtls_ssl_config*,int);int mbedtls_ssl_conf_own_cert(mbedtls_ssl_config*,mbedtls_x509_crt*,mbedtls_pk_context*);int mbedtls_sha256_ret(const unsigned char*,size_t,unsigned char*,int);
const void* mbedtls_pk_info_from_type(int);int mbedtls_pk_setup(mbedtls_pk_context*,const void*);void* mbedtls_pk_ec(mbedtls_pk_context);int mbedtls_ecp_gen_key(int,void*,rng_fn,void*);void mbedtls_x509write_crt_init(mbedtls_x509write_cert*);void mbedtls_x509write_crt_free(mbedtls_x509write_cert*);void mbedtls_mpi_init(mbedtls_mpi*);void mbedtls_mpi_free(mbedtls_mpi*);int mbedtls_mpi_read_binary(mbedtls_mpi*,const unsigned char*,size_t);void mbedtls_x509write_crt_set_subject_key(mbedtls_x509write_cert*,mbedtls_pk_context*);void mbedtls_x509write_crt_set_issuer_key(mbedtls_x509write_cert*,mbedtls_pk_context*);void mbedtls_x509write_crt_set_md_alg(mbedtls_x509write_cert*,int);void mbedtls_x509write_crt_set_version(mbedtls_x509write_cert*,int);int mbedtls_x509write_crt_set_serial(mbedtls_x509write_cert*,const mbedtls_mpi*);int mbedtls_x509write_crt_set_subject_name(mbedtls_x509write_cert*,const char*);int mbedtls_x509write_crt_set_issuer_name(mbedtls_x509write_cert*,const char*);int mbedtls_x509write_crt_set_validity(mbedtls_x509write_cert*,const char*,const char*);int mbedtls_x509write_crt_set_basic_constraints(mbedtls_x509write_cert*,int,int);int mbedtls_x509write_crt_set_key_usage(mbedtls_x509write_cert*,unsigned);int mbedtls_x509write_crt_set_extension(mbedtls_x509write_cert*,const char*,size_t,int,const unsigned char*,size_t);int mbedtls_x509write_crt_der(mbedtls_x509write_cert*,unsigned char*,size_t,rng_fn,void*);int mbedtls_x509_crt_parse_der(mbedtls_x509_crt*,const unsigned char*,size_t);
int mbedtls_ssl_setup(mbedtls_ssl_context*,const mbedtls_ssl_config*);void mbedtls_ssl_set_bio(mbedtls_ssl_context*,void*,int(*)(void*,const unsigned char*,size_t),int(*)(void*,unsigned char*,size_t),void*);int mbedtls_ssl_handshake_step(mbedtls_ssl_context*);int mbedtls_ssl_read(mbedtls_ssl_context*,unsigned char*,size_t);int mbedtls_ssl_write(mbedtls_ssl_context*,const unsigned char*,size_t);int mbedtls_ssl_close_notify(mbedtls_ssl_context*);
