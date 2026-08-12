#pragma once

#include <string>
#include <unordered_map>

class UserProfileSource {
public:
    struct Profile {
        std::string role;
        std::string start_date;
        std::string expiry_date;
    };

    explicit UserProfileSource(const std::string& path);

    Profile resolve(const std::string& employeeCode) const;

private:
    std::string defaultRole_;
    std::unordered_map<std::string, Profile> contractors_;
};
