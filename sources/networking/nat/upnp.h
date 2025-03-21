#ifndef UPNP_H
#define UPNP_H

#include <memory>
#include <string>
#include <map>

#include "../utils.h"

namespace smlt {
namespace network {


/* Basic uPNP client. Usage:
 *
 * auto server = upnp_discover();  // Rules will be removed on destruction
 * if(server) {
 *    auto rule = server.forward_port(UDP, 3099, "Some thing");
 *    if(rule != -1) {
 *      server.remove_forwarding_rule(rule);
 *    }
 * }
 */

typedef int32_t ForwardingRuleID;

enum ProtocolType {
    PROTOCOL_TYPE_TCP,
    PROTOCOL_TYPE_UDP
};

class UPNPServer {
private:
    friend std::shared_ptr<UPNPServer> upnp_discover();

    UPNPServer(const char* service_url):
        service_url_(service_url) {}

    std::string service_url_;

    struct ForwardingRule {
        ProtocolType protocol;
        int port;
        std::string desc;
    };

    static ForwardingRuleID counter_;

    std::map<ForwardingRuleID, ForwardingRule> forwarding_rules_;

public:    
    ForwardingRuleID forward_port(ProtocolType protocol, int port, const char* desc);
    void remove_forwarding_rule(ForwardingRuleID id);

    IPAddress external_ip() const;

    const std::string& service_url() const {
        return service_url_;
    }

    std::pair<std::string, int> make_soap_request(
        const char* function, const std::string& content
    );
};

typedef std::shared_ptr<UPNPServer> UPNPServerPtr;

UPNPServerPtr upnp_discover();


}
}

#endif // UPNP_H
