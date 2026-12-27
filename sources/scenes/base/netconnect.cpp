#include "netconnect.h"

#ifdef __DREAMCAST__
#include <ppp/ppp.h>
#endif

#ifdef __DREAMCAST__
#include <atomic>
#include <kos/net.h>
#include <kos/thread.h>
extern "C" void eth_init(void);
extern "C" int net_dhcp_request(uint32_t required_address);

bool has_lan_adapter() {
    static int found = -1;
    if(found < 0) {
        found = 0;
        eth_init();     /* makes the drivers known, nothing more */
        netif_t* dev;
        LIST_FOREACH(dev, &net_if_list, if_list) {
            if(strcmp(dev->name, "ppp") != 0 && dev->if_detect(dev) >= 0) {
                found = 1;
                break;
            }
        }
    }
    return found;
}

/* KOS waits up to a minute for an address, so that happens on a thread of its own */
static std::atomic<bool> ASKING = {false};

static void* ask_for_address(void*) {
    static bool started = false;
    if(!started) {
        started = true;
        net_init(0);
    } else {
        net_dhcp_request(0);
    }
    ASKING = false;
    return nullptr;
}

static bool lan_ready() {
    return net_default_dev && net_default_dev->ip_addr[0];
}

bool start_lan(const bool* stop) {
    if(!has_lan_adapter()) return false;
    if(lan_ready() && !ASKING) return true;

    if(!ASKING) {
        ASKING = true;
        if(!thd_create(true, ask_for_address, nullptr)) {
            ASKING = false;
            return false;
        }
    }

    /* A lost first question costs 4 s, a second one 8 more, and some switches need 30 s to wake up */
    const auto give_up = smlt::TimeKeeper::now_in_us() + 50 * 1000000ull;
    while(ASKING && !(stop && *stop) && smlt::TimeKeeper::now_in_us() < give_up) smlt::cr_yield_for(smlt::Seconds(0.05f));
    return !ASKING && lan_ready();
}
#else
bool has_lan_adapter() { return true; }
bool start_lan(const bool*) { return true; }
#endif

bool has_network_device() {
#ifdef __DREAMCAST__
    if(has_lan_adapter()) return true;

    /* DC99: looking for the modem resets it, which takes a while. Once is enough */
    static int has_modem = -1;
    if(has_modem < 0) has_modem = modem_init() > 0;
    return has_modem;
#else
    return true;
#endif
}

bool network_device_needs_connection_to_work() {
#ifdef __DREAMCAST__
    return !has_lan_adapter() && has_network_device();
#else
    return false;
#endif
}

bool network_device_is_connected() {
#ifdef __DREAMCAST__
    if(has_lan_adapter()) return lan_ready();
    return net_default_dev && modem_is_connected();   /* DC99: logging in right after this is the real test */
#else
    return true;
#endif
}


bool network_device_disconnect() {
#ifdef __DREAMCAST__
    if(!has_lan_adapter()) ppp_shutdown();
#endif
    return true;
}
