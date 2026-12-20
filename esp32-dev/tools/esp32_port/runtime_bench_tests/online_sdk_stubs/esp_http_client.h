#pragma once
// Narrow host fixture for the IDF 4.4.7 client API, not an SDK replacement.
#include <cstddef>
using esp_err_t=int;
constexpr esp_err_t ESP_OK=0;
enum esp_http_client_transport_t {HTTP_TRANSPORT_UNKNOWN,HTTP_TRANSPORT_OVER_TCP,HTTP_TRANSPORT_OVER_SSL};
struct esp_http_client_config_t {
    const char* url; const char* cert_pem; size_t cert_len; const char* user_agent;
    int timeout_ms; bool disable_auto_redirect; int max_authorization_retries;
    esp_http_client_transport_t transport_type; int buffer_size;
    bool skip_cert_common_name_check; esp_err_t (*crt_bundle_attach)(void*);
};
struct esp_http_client;
using esp_http_client_handle_t=esp_http_client*;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t*);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t,const char*,const char*);
esp_err_t esp_http_client_open(esp_http_client_handle_t,int);
int esp_http_client_fetch_headers(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
int esp_http_client_read(esp_http_client_handle_t,char*,int);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t);
esp_err_t esp_http_client_close(esp_http_client_handle_t);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t);
