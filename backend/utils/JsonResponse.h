#pragma once

#include <httplib.h>
#include <nlohmann/json.hpp>
#include <string>

// Builds the uniform {success, code, message, data} envelope used by every
// endpoint, per API-key.md's "HTTP Response Format" section.
namespace JsonResponse {

inline void ok(httplib::Response& res, const nlohmann::json& data,
                const std::string& message = "Success", int code = 200) {
    nlohmann::json body{{"success", true}, {"code", code}, {"message", message}, {"data", data}};
    res.status = code;
    res.set_content(body.dump(), "application/json");
}

inline void error(httplib::Response& res, int code, const std::string& message) {
    nlohmann::json body{{"success", false}, {"code", code}, {"message", message}};
    res.status = code;
    res.set_content(body.dump(), "application/json");
}

}  // namespace JsonResponse
