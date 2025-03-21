#include "netconnect.h"

#ifdef __DREAMCAST__
#include <ppp/ppp.h>
#endif

bool has_network_device() {
#ifdef __DREAMCAST__
    return (bool(net_default_dev) && net_default_dev->ip_addr[0]) || modem_init() > 0;
#else
    return true;
#endif
}

bool network_device_needs_connection_to_work() {
#ifdef __DREAMCAST__
    /* This is a modem if there's no default device or the name is modem */
    return has_network_device() && (!net_default_dev || strcmp(net_default_dev->name, "ppp") == 0);
#else
    return false;
#endif
}

bool network_device_is_connected() {
#ifdef __DREAMCAST__
    if(!net_default_dev) {
        return false;
    } else if(net_default_dev && strcmp(net_default_dev->name, "ppp") == 0) {
        return modem_is_connected() && smlt::network::internet_available();
    } else {
        return smlt::network::internet_available();
    }
#else
    return true;
#endif
}


bool network_device_disconnect() {
#ifdef __DREAMCAST__
    ppp_shutdown();
#endif
    return true;
}
