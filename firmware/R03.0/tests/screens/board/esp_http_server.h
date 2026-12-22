#pragma once
#include <cstddef>
#include "esp_wifi.h"
typedef void* httpd_handle_t;struct httpd_req_t{size_t content_len;};
#define HTTPD_RESP_USE_STRLEN -1
enum{HTTP_GET,HTTP_POST};
struct httpd_config_t{int stack_size,max_open_sockets;bool lru_purge_enable;int recv_wait_timeout,send_wait_timeout;};
#define HTTPD_DEFAULT_CONFIG() httpd_config_t{}
struct httpd_uri_t{const char* uri;int method;esp_err_t(*handler)(httpd_req_t*);void* user_ctx;};
inline int httpd_resp_set_type(httpd_req_t*,const char*){return 0;}inline int httpd_resp_set_hdr(httpd_req_t*,const char*,const char*){return 0;}inline int httpd_resp_send(httpd_req_t*,const char*,int){return 0;}inline int httpd_resp_set_status(httpd_req_t*,const char*){return 0;}inline int httpd_resp_sendstr(httpd_req_t*,const char*){return 0;}inline int httpd_req_get_hdr_value_str(httpd_req_t*,const char*,char*,size_t){return -1;}inline int httpd_req_recv(httpd_req_t*,char*,size_t){return 0;}inline int httpd_stop(httpd_handle_t){return 0;}inline int httpd_start(httpd_handle_t*,httpd_config_t*){return 0;}inline int httpd_register_uri_handler(httpd_handle_t,httpd_uri_t*){return 0;}
