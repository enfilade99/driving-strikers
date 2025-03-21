#include <string>
#include <unistd.h>
#include <sys/time.h>

#include <simulant/logging.h>

#include "upnp.h"
#include "../utils.h"
#include "../http/client.h"

namespace smlt {
namespace network {

ForwardingRuleID UPNPServer::counter_ = 0;

const char* SEARCH_REQ = "M-SEARCH * HTTP/1.1\r\nHOST:239.255.255.250:1900\r\nMAN:\"ssdp:discover\"\r\nST:urn:schemas-upnp-org:service:WANIPConnection:1\r\nMX:3\r\n\r\n";

const char* PORT_FORWARD_REQ = R"(<?xml version="1.0"?>
<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">
<s:Body>
<u:AddPortMapping xmlns:u="urn:schemas-upnp-org:service:WANIPConnection:1">
    <NewRemoteHost></NewRemoteHost>
    <NewExternalPort>{0}</NewExternalPort>
    <NewProtocol>{1}</NewProtocol>
    <NewInternalPort>{2}</NewInternalPort>
    <NewInternalClient>{3}</NewInternalClient>
    <NewEnabled>1</NewEnabled>
    <NewPortMappingDescription>{4}</NewPortMappingDescription>
    <NewLeaseDuration>0</NewLeaseDuration>
</u:AddPortMapping>
</s:Body>"
</s:Envelope>
</xml>
)";


const char* PORT_FORWARD_DEL_REQ = R"(<?xml version="1.0"?>
<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">
<s:Body>
<u:DeletePortMapping xmlns:u="urn:schemas-upnp-org:service:WANIPConnection:1">
<NewRemoteHost></NewRemoteHost>
<NewExternalPort>{0}</NewExternalPort>
<NewProtocol>{1}</NewProtocol>
</u:DeletePortMapping>
</s:Body>
</s:Envelope>
</xml>
)";


UPNPServerPtr upnp_discover() {
    auto s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(1900);

    inet_pton(AF_INET, "239.255.255.250", &addr.sin_addr.s_addr);

#ifdef __WIN32__
    DWORD tv = 3 * 1000;
#else
    struct timeval tv;
    tv.tv_sec = 3;
    tv.tv_usec = 0;
#endif

    const int on = 1;

    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*) &on, sizeof(on));
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*) &tv, sizeof(tv));

    sendto(s, SEARCH_REQ, strlen(SEARCH_REQ), 0, (const sockaddr*) &addr, sizeof(addr));

    uint8_t recv_buf[2048];
    int bytes = recv(s, (char*) recv_buf, sizeof(recv_buf), 0);

    if(!bytes) {
        S_ERROR("No upnp broadcast response");
        return UPNPServerPtr();
    }

    auto resp = std::string(recv_buf, recv_buf + bytes);
    const char* location_tag = "LOCATION: ";

    if(resp.find("urn:schemas-upnp-org:service:WANIPConnection:1") != std::string::npos && resp.find(location_tag) != std::string::npos) {
        auto l = strlen(location_tag);
        auto s = resp.find(location_tag) + l;
        auto e = resp.find("\n", s);
        if(e == std::string::npos) {
            S_ERROR("Couldn't find end of service location url");
            return UPNPServerPtr();
        }

        std::string service_url = smlt::strip(resp.substr(s, e - s));
        return UPNPServerPtr(new UPNPServer(service_url.c_str()));
    }

    return UPNPServerPtr();
}

ForwardingRuleID UPNPServer::forward_port(ProtocolType protocol, int port, const char* desc) {
    auto local_ip = get_local_ip_address();
    if(!local_ip) {
        return -1;
    }

    std::string content = _F(PORT_FORWARD_REQ).format(
        port,
        (protocol == PROTOCOL_TYPE_UDP) ? "UDP" : "TCP",
        port,
        local_ip.value().to_string(),
        std::string(desc)
    );

    auto ret = make_soap_request(
        "AddPortMapping",
        content
    );

    if(ret.second != 200) {
        S_ERROR(
            "Failed to make successful port forwarding request. Content was {0}. Status: {1}",
            ret.first, ret.second
        );
        return -1;
    }

    auto id = ++counter_;
    forwarding_rules_.insert(std::make_pair(id, ForwardingRule{protocol, port, desc}));
    return id;
}

void UPNPServer::remove_forwarding_rule(ForwardingRuleID id) {
    auto rule = forwarding_rules_.find(id);
    if(rule == forwarding_rules_.end()) {
        // FIXME: return indication of failure
        return;
    }

    std::string content = _F(PORT_FORWARD_DEL_REQ).format(
        rule->second.port,
        rule->second.protocol == PROTOCOL_TYPE_UDP ? "UDP" : "TCP"
    );

    make_soap_request("DeletePortMapping", content);
    forwarding_rules_.erase(id);
}

std::pair<std::string, int> UPNPServer::make_soap_request(const char* function, const std::string& content) {
    auto ret = smlt::http::post(
        service_url_,
        smlt::http::QueryParams(),
        content,
        smlt::http::Headers({
            {"SOAPACTION", _F("\"urn:schemas-upnp-org:service:WANIPConnection:1#{0}\"").format(function)},
            {"Content-Type", "text/xml; charset=\"utf-8\""}
        })
    );

    printf("%s\n", content.c_str());
    printf("%s\n", ret.first.content.c_str());
    printf("%d\n", ret.first.status_code);

    return std::make_pair(ret.first.content, ret.first.status_code);
}

}
}
