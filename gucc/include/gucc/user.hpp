#ifndef USER_HPP
#define USER_HPP

#include "gucc/export.hpp"

#include "gucc/display_manager.hpp"
#include "gucc/error.hpp"

#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view
#include <vector>       // for vector

GUCC_EXPORT_BEGIN

namespace gucc::user {

// TODO(vnepogodin): make exposed component with name and dependencies order

struct UserInfo final {
    std::string_view username;
    std::string_view password;
    std::string_view shell;
    std::string_view sudoers_group;
};

struct UserAllInfo final {
    std::vector<UserInfo> users_info;
    std::vector<std::string> default_groups;
    std::string_view root_password;
    std::string_view hostname;
    std::optional<display_manager::Kind> display_manager;
    bool autologin = false;
};

// Create group on the system
auto create_group(std::string_view group, std::string_view mountpoint, bool is_system = false) noexcept -> Result<void>;

// Set user password on the system
auto set_user_password(std::string_view username, std::string_view password, std::string_view mountpoint) noexcept -> Result<void>;

// Create user on the system
auto create_new_user(const user::UserInfo& user_info, const std::vector<std::string>& default_groups, std::string_view mountpoint) noexcept -> Result<void>;

// Set system hostname
auto set_hostname(std::string_view hostname, std::string_view mountpoint) noexcept -> Result<void>;

// Set system hosts
auto set_hosts(std::string_view hostname, std::string_view mountpoint) noexcept -> Result<void>;

// Set password for root user
auto set_root_password(std::string_view password, std::string_view mountpoint) noexcept -> Result<void>;

// Setup user environment from provided data
auto setup_user_environment(const UserAllInfo& info, std::string_view mountpoint) noexcept -> Result<void>;

}  // namespace gucc::user

GUCC_EXPORT_END

#endif  // USER_HPP
