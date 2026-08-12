#pragma once

#include <httplib.h>
#include <nlohmann/json.hpp>
#include <string>

// The Gateway sends multipart/form-data (compatible with embedded HTTP
// clients like libcurl); the browser-based Gateway Test page may send
// application/x-www-form-urlencoded instead. This reads a field from
// whichever form encoding was used.
namespace utils {

inline std::string formValue(const httplib::Request& req, const std::string& key) {
    if (req.is_multipart_form_data()) {
        return req.form.get_field(key);
    }
    return req.get_param_value(key);
}

// cpp-httplib leaves req.body empty for multipart/form-data requests (the
// parsed fields live in req.form instead), so the REST Log would otherwise
// show nothing for every Gateway call. This reconstructs a JSON view of
// whatever was actually submitted, for logging purposes.
inline std::string requestBodyForLog(const httplib::Request& req) {
    if (req.is_multipart_form_data()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [name, field] : req.form.fields) {
            obj[name] = field.content;
        }
        return obj.dump();
    }
    if (!req.params.empty() && req.body.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [name, value] : req.params) obj[name] = value;
        return obj.dump();
    }
    return req.body;
}

}  // namespace utils
