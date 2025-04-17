#ifndef __APP_WEB_SERVER_H__
#define __APP_WEB_SERVER_H__
#include <stdbool.h>
#include "osal/osal.h"
#include "ln_at.h"

ln_at_err_t ln_tcpip_webserver_start(bool start);

#endif
