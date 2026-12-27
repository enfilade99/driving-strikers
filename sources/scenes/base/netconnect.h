#pragma once

#include <simulant/simulant.h>

#include "../../networking/network_manager.h"

class NetConnect {
protected:
    bool establish_connection() {
        auto connected = smlt::network::internet_available();

        if(!connected) {
            S_INFO("Internet unavailable, attempting to establish a connection");
            progress_.status = smlt::network::CONNECTION_STATUS_CONNECTING;

            /* We yield for a while, because the first yield will result in the cancelation
             * of the message box, and the second yield will update the text */
            smlt::cr_yield_for(smlt::Seconds(0.1f));

            if(!smlt::network::establish_internet_connection(&progress_)) {
                S_ERROR("Unable to establish a connection :(");
                progress_.status = smlt::network::CONNECTION_STATUS_DISCONNECTED;
                smlt::cr_yield_for(smlt::Seconds(0.1f));
                return false;
            }
        }

        S_INFO("Connection complete. Checking connectivity.");
        /* DC99: was a fixed 3 second wait and then a single try */
        bool online = connected;
        for(int i = 0; !online && i < 4; ++i) {
            smlt::cr_yield_for(smlt::Seconds(0.3f));
            online = smlt::network::internet_available();
        }

        if(!online) {
            S_ERROR("Internet is still unavailable after connection");
            progress_.status = smlt::network::CONNECTION_STATUS_DISCONNECTED;
            smlt::cr_yield_for(smlt::Seconds(0.1f));

            return false;
        }

        progress_.status = smlt::network::CONNECTION_STATUS_CONNECTED;
        smlt::cr_yield_for(smlt::Seconds(0.1f));

        return true;
    }

    smlt::network::ConnectionProgress progress_;
    smlt::network::ConnectionStatus last_status_ = smlt::network::CONNECTION_STATUS_INITIALIZING;
    smlt::PlayingSoundPtr modem_sound_;
};


bool has_network_device();

/* DC99: a broadband/LAN/W5500 adapter, as opposed to the modem. Looks once, then remembers */
bool has_lan_adapter();
/* Gets it an address, waiting (yielding) up to 20 seconds. Call from a coroutine */
bool start_lan(const bool* stop = nullptr);
bool network_device_needs_connection_to_work();
bool network_device_is_connected();
bool network_device_disconnect();
