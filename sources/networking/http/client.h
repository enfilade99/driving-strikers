#pragma once

#include <simulant/simulant.h>
#include <string>
#include <vector>
#include <map>

namespace smlt {
namespace http {

enum Status {
    OK = 200,
    CREATED = 201,
    ACCEPTED = 202,
    NON_AUTHORITATIVE_INFO = 203,
    NO_CONTENT = 204,
    RESET_CONTENT = 205,
    PARTIAL_CONTENT = 206,
    MULTIPLE_CHOICE = 300,
    MOVED_PERMENANTLY = 301,
    FOUND = 302,
    SEE_OTHER = 303,
    NOT_MODIFIED = 304,
    BAD_REQUEST = 400,
    UNAUTHORIZED = 401,
    PAYMENT_REQUIRED = 402,
    FORBIDDEN = 403,
    NOT_FOUND = 404,
    METHOD_NOT_ALLOWED = 405,
    INTERNAL_SERVER_ERROR = 500,
    NOT_IMPLEMENTED = 501,
    BAD_GATEWAY = 502,
    SERVICE_UNAVAILABLE = 503,
    GATEWAY_TIMEOUT = 504,
    HTTP_VERSION_NOT_SUPPORTED = 505,
    VARIANT_ALSO_NEGOTIATES = 506,
    INSUFFICIENT_STORAGE = 507,
    LOOP_DETECTED = 508,
    NOT_EXTENDED = 510,
    NETWORK_AUTH_REQUIRED = 511
};

struct RequestSettings {
    bool follow_redirects = false;
    int timeout = 30;
    int connect_timeout = 12;   /* DC99 */
};

enum HttpError {
    HTTP_NO_ERROR = 0,
    HTTP_INVALID_URL,
    HTTP_INVALID_HOST,
    HTTP_INVALID_RESPONSE,
    HTTP_RESPONSE_TIMEOUT,
    HTTP_CONNECTION_FAILED,
    HTTP_SEND_FAILED,
    HTTP_RECEIVE_FAILED
};

struct Response {
    Response() = default;
    Response(const std::string& content, Status status_code=Status::OK):
        content(content), status_code(status_code) {}

    std::string content;
    Status status_code = OK;

    std::map<std::string, std::string> headers;
};

struct QueryParam {
    std::string name;
    std::string value;
};

typedef std::vector<QueryParam> QueryParams;
typedef std::map<std::string, std::string> Headers;
typedef std::map<std::string, std::string> Data;

std::string urlencode(const Data& data);

class DataOrBody {
public:
    DataOrBody(const std::string& body):
        body_(body) {}

    DataOrBody(const Data& data):
        data_(data) {}

    smlt::optional<std::string> body(const std::string& content_type="application/x-www-form-urlencoded") const;
private:
    std::string body_;
    Data data_;
};

std::pair<Response, HttpError> request(
    const std::string& method,
    const std::string& url,
    const QueryParams& params=QueryParams(),
    const DataOrBody& data=Data(),
    const Headers& headers=Headers(),
    const RequestSettings& settings=RequestSettings()
);

std::pair<Response, HttpError> get(
    const std::string& url,
    const QueryParams& params=QueryParams(),
    const DataOrBody& data=Data(),
    const Headers& headers=Headers(),
    const RequestSettings& settings=RequestSettings()
);

std::pair<Response, HttpError> post(
    const std::string& url,
    const QueryParams& params=QueryParams(),
    const DataOrBody& data=Data(),
    const Headers& headers=Headers(),
    const RequestSettings& settings=RequestSettings()
);


/** Configure a set of headers that are sent as part of every HTTP request */
void set_global_request_headers(const Headers& headers);

}
}
