#include "cachyos/installer_config.hpp"

#include "cachyos/disk.hpp"
#include "cachyos/headless_plan.hpp"
#include "cachyos/installer_data.hpp"
#include "cachyos/packages.hpp"
#include "cachyos/system.hpp"
#include "cachyos/validators.hpp"
#include "detail/bootloader_name.hpp"
#include "detail/fs_name.hpp"

// import gucc
#include "gucc/bootloader.hpp"
#include "gucc/keyboard.hpp"
#include "gucc/locale.hpp"
#include "gucc/luks.hpp"
#include "gucc/ranges_utils.hpp"

#include <cstdint>  // for uint16_t

#include <algorithm>         // for contains, all_of
#include <array>             // for array
#include <expected>          // for expected, unexpected
#include <functional>        // for not_fn
#include <initializer_list>  // for initializer_list
#include <optional>          // for optional
#include <ranges>            // for ranges::*
#include <span>              // for span
#include <string>            // for string
#include <string_view>       // for string_view
#include <tuple>             // for tuple
#include <utility>           // for pair, move
#include <vector>            // for vector

#include <spdlog/spdlog.h>  // for warn

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wuseless-cast"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#endif

#include <rapidjson/document.h>
#include <rapidjson/istreamwrapper.h>

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <fmt/compile.h>
#include <fmt/format.h>
#include <fmt/ranges.h>

using namespace std::string_view_literals;

namespace {

// NOTE: all our valid keys
constexpr std::array kKnownKeys{
    "menus"sv,
    "install_type"sv,
    "headless_mode"sv,
    "server_mode"sv,
    "allow_auto_partition"sv,
    "partition_edits"sv,
    "encrypt_swap"sv,
    "hostcache"sv,
    "device"sv,
    "fs_name"sv,
    "mount_opts"sv,
    "partitions"sv,
    "subvolumes"sv,
    "zfs_passphrase"sv,
    "luks_passphrase"sv,
    "hostname"sv,
    "locale"sv,
    "formats_locale"sv,
    "xkbmap"sv,
    "xkb_model"sv,
    "xkb_variant"sv,
    "console_keymap"sv,
    "keymap"sv,
    "timezone"sv,
    "user_name"sv,
    "username"sv,
    "user_full_name"sv,
    "user_pass"sv,
    "user_password"sv,
    "user_shell"sv,
    "root_pass"sv,
    "root_password"sv,
    "kernel"sv,
    "desktop"sv,
    "bootloader"sv,
    "additional_packages"sv,
    "excluded_packages"sv,
    "post_install"sv,
    "server_profile"sv,
    "net_profiles_path"sv,
    "ssh_authorized_keys"sv,
    "server_extra_packages"sv,
    "server_extra_tcp_ports"sv,
    "server_extra_udp_ports"sv,
    "autologin"sv,
    "user_groups"sv,
    "hw_clock"sv,
    "chwd"sv,
    "carry_network"sv,
    "os_prober"sv,
    "netinstall_groups"sv,
    "config_version"sv,
};

auto parse_optional_bool(auto&& doc, const char* key, bool& out) noexcept -> std::optional<std::string> {
    if (!doc.HasMember(key)) {
        return std::nullopt;
    }
    if (!doc[key].IsBool()) {
        return fmt::format(FMT_COMPILE("'{}' must be a boolean"), key);
    }
    out = doc[key].GetBool();
    return std::nullopt;
}

auto parse_optional_string(auto&& doc, const char* key, std::optional<std::string>& out) noexcept -> std::optional<std::string> {
    if (!doc.HasMember(key)) {
        return std::nullopt;
    }
    if (!doc[key].IsString()) {
        return fmt::format(FMT_COMPILE("'{}' must be a string"), key);
    }
    out = doc[key].GetString();
    return std::nullopt;
}

auto parse_optional_string_array(auto&& doc, const char* key, std::vector<std::string>& out) noexcept -> std::optional<std::string> {
    if (!doc.HasMember(key)) {
        return std::nullopt;
    }
    if (!doc[key].IsArray()) {
        return fmt::format(FMT_COMPILE("'{}' must be an array of strings"), key);
    }
    for (const auto& elem : doc[key].GetArray()) {
        if (!elem.IsString()) {
            return fmt::format(FMT_COMPILE("'{}' must be an array of strings"), key);
        }
        out.emplace_back(elem.GetString());
    }
    return std::nullopt;
}

auto parse_optional_port_array(auto&& doc, const char* key, std::vector<std::uint16_t>& out) noexcept -> std::optional<std::string> {
    if (!doc.HasMember(key)) {
        return std::nullopt;
    }
    if (!doc[key].IsArray()) {
        return fmt::format(FMT_COMPILE("'{}' must be an array of port numbers"), key);
    }
    for (const auto& elem : doc[key].GetArray()) {
        if (!elem.IsInt() || elem.GetInt() < 1 || elem.GetInt() > 65535) {
            return fmt::format(FMT_COMPILE("'{}' must be 1-65535"), key);
        }
        out.emplace_back(static_cast<std::uint16_t>(elem.GetInt()));
    }
    return std::nullopt;
}

auto apply_string_alias(auto&& doc, const char* canonical, const char* alias, std::optional<std::string>& field) noexcept -> std::optional<std::string> {
    if (!doc.HasMember(alias)) {
        return std::nullopt;
    }
    if (doc.HasMember(canonical)) {
        return fmt::format(FMT_COMPILE("'{}' and its alias '{}' cannot both be set"), canonical, alias);
    }
    if (!doc[alias].IsString()) {
        return fmt::format(FMT_COMPILE("'{}' must be a string"), alias);
    }
    field = doc[alias].GetString();
    return std::nullopt;
}

using cachyos::installer::PartitionEditsConfig;
using cachyos::installer::PartitionOp;
using cachyos::installer::StagedMount;

auto key_ref(std::string_view key) noexcept {
    return rapidjson::StringRef(key.data(), key.size());
}

// accept a key or reject it
void check_keys(const rapidjson::Value& obj, std::string_view where, std::span<const std::string_view> required,
    std::span<const std::string_view> optional, std::vector<std::string>& problems) {
    for (auto member = obj.MemberBegin(); member != obj.MemberEnd(); ++member) {
        const auto name = std::string_view{member->name.GetString(), member->name.GetStringLength()};
        if (!std::ranges::contains(required, name) && !std::ranges::contains(optional, name)) {
            problems.push_back(fmt::format(FMT_COMPILE("{}: unknown key '{}'"), where, name));
        }
    }
    for (const auto key : required) {
        if (!obj.HasMember(key_ref(key))) {
            problems.push_back(fmt::format(FMT_COMPILE("{}: '{}' is required"), where, key));
        }
    }
}

// typed field readers. absent keys keep the default, wrong types are reported
class FieldReader final {
 public:
    FieldReader(const rapidjson::Value& obj, std::string where, std::vector<std::string>& problems) noexcept
      : m_obj(obj), m_where(std::move(where)), m_problems(problems) { }

    [[nodiscard]] auto where() const noexcept -> std::string_view { return m_where; }

    auto string(std::string_view key) -> std::string {
        const auto* value = find(key);
        if (value == nullptr) {
            return {};
        }
        if (!value->IsString()) {
            report(key, "a string"sv);
            return {};
        }
        return value->GetString();
    }

    auto boolean(std::string_view key, bool fallback) -> bool {
        const auto* value = find(key);
        if (value == nullptr) {
            return fallback;
        }
        if (!value->IsBool()) {
            report(key, "a boolean"sv);
            return fallback;
        }
        return value->GetBool();
    }

    auto bytes(std::string_view key) -> std::uint64_t {
        const auto* value = find(key);
        if (value == nullptr) {
            return 0;
        }
        if (!value->IsUint64()) {
            report(key, "a byte count"sv);
            return 0;
        }
        return value->GetUint64();
    }

    auto number(std::string_view key) -> std::uint32_t {
        const auto* value = find(key);
        if (value == nullptr) {
            return 0;
        }
        if (!value->IsUint() || value->GetUint() == 0) {
            report(key, "a partition number from 1"sv);
            return 0;
        }
        return value->GetUint();
    }

    auto strings(std::string_view key) -> std::vector<std::string> {
        const auto* value = find(key);
        if (value == nullptr) {
            return {};
        }
        const auto all_strings = value->IsArray() && std::ranges::all_of(value->GetArray(), &rapidjson::Value::IsString);
        if (!all_strings) {
            report(key, "an array of strings"sv);
            return {};
        }
        return value->GetArray()
            | std::ranges::views::transform([](const rapidjson::Value& elem) { return std::string{elem.GetString(), elem.GetStringLength()}; })
            | std::ranges::to<std::vector<std::string>>();
    }

 private:
    auto find(std::string_view key) const -> const rapidjson::Value* {
        const auto member = m_obj.FindMember(key_ref(key));
        return member == m_obj.MemberEnd() ? nullptr : &member->value;
    }

    void report(std::string_view key, std::string_view type) {
        m_problems.push_back(fmt::format(FMT_COMPILE("{}: '{}' must be {}"), m_where, key, type));
    }

    const rapidjson::Value& m_obj;
    std::string m_where;
    std::vector<std::string>& m_problems;
};

struct OpKeys final {
    std::string_view name;
    PartitionOp::Kind kind;
    std::vector<std::string_view> required;
    std::vector<std::string_view> optional;
};

auto parse_partition_op(const rapidjson::Value& value, std::size_t index, std::vector<std::string>& problems) -> PartitionOp {
    using Kind = PartitionOp::Kind;
    static const std::array<OpKeys, 7> kOps{{
        {.name = "new_table"sv, .kind = Kind::NewTable, .required = {"op"sv, "table_type"sv}, .optional = {}},
        {.name = "create"sv, .kind = Kind::Create, .required = {"op"sv, "start_bytes"sv, "end_bytes"sv}, .optional = {"fs_name"sv, "label"sv, "flags"sv}},
        {.name = "delete"sv, .kind = Kind::Delete, .required = {"op"sv, "number"sv}, .optional = {}},
        {.name = "resize"sv, .kind = Kind::Resize, .required = {"op"sv, "number"sv, "end_bytes"sv, "size_bytes"sv, "fs_name"sv}, .optional = {}},
        {.name = "format"sv, .kind = Kind::Format, .required = {"op"sv, "number"sv, "fs_name"sv}, .optional = {"label"sv}},
        {.name = "set_flag"sv, .kind = Kind::SetFlag, .required = {"op"sv, "number"sv, "flag"sv}, .optional = {"state"sv}},
        {.name = "set_label"sv, .kind = Kind::SetLabel, .required = {"op"sv, "number"sv, "fs_name"sv, "label"sv}, .optional = {}},
    }};

    const auto where = fmt::format(FMT_COMPILE("partition_edits.ops[{}]"), index);
    if (!value.IsObject()) {
        problems.push_back(fmt::format(FMT_COMPILE("{}: must be an object"), where));
        return {};
    }
    FieldReader field{value, where, problems};
    const auto name  = field.string("op"sv);
    const auto* keys = gucc::utils::find_ptr(kOps, std::string_view{name}, &OpKeys::name);
    if (keys == nullptr) {
        problems.push_back(fmt::format(FMT_COMPILE("{}: 'op' must be one of {}, got '{}'"), where,
            fmt::join(kOps | std::ranges::views::transform(&OpKeys::name), ", "), name));
        return {};
    }
    check_keys(value, where, keys->required, keys->optional, problems);

    PartitionOp op{
        .kind        = keys->kind,
        .number      = field.number("number"sv),
        .start_bytes = field.bytes("start_bytes"sv),
        .end_bytes   = field.bytes("end_bytes"sv),
        .size_bytes  = field.bytes("size_bytes"sv),
        .fstype      = field.string("fs_name"sv),
        .label       = field.string("label"sv),
        .flags       = keys->kind == Kind::SetFlag ? field.string("flag"sv) : fmt::format(FMT_COMPILE("{}"), fmt::join(field.strings("flags"sv), ",")),
        .flag_state  = field.boolean("state"sv, true),
        .table_type  = field.string("table_type"sv),
    };
    if (op.kind == Kind::NewTable && op.table_type != "gpt"sv && op.table_type != "msdos"sv) {
        problems.push_back(fmt::format(FMT_COMPILE("{}: 'table_type' must be 'gpt' or 'msdos', got '{}'"), where, op.table_type));
    }
    return op;
}

auto parse_staged_mount(const rapidjson::Value& value, std::size_t index, std::vector<std::string>& problems) -> StagedMount {
    static const std::vector kRequired{"device"sv, "mountpoint"sv};
    static const std::vector kOptional{"fs_name"sv, "format"sv, "mount_opts"sv, "esp"sv, "luks_passphrase"sv, "luks_mapper"sv, "luks_version"sv};

    const auto where = fmt::format(FMT_COMPILE("partition_edits.mounts[{}]"), index);
    if (!value.IsObject()) {
        problems.push_back(fmt::format(FMT_COMPILE("{}: must be an object"), where));
        return {};
    }
    check_keys(value, where, kRequired, kOptional, problems);

    FieldReader field{value, where, problems};
    StagedMount mount{
        .created          = false,
        .device           = field.string("device"sv),
        .mountpoint       = field.string("mountpoint"sv),
        .fstype           = field.string("fs_name"sv),
        .format_requested = field.boolean("format"sv, false),
        .mount_opts       = field.string("mount_opts"sv),
        .is_esp           = field.boolean("esp"sv, false),
        .luks             = value.HasMember("luks_passphrase"),
        .luks_passphrase  = field.string("luks_passphrase"sv),
        .luks_mapper_name = field.string("luks_mapper"sv),
    };

    const bool has_luks_settings = value.HasMember("luks_mapper") || value.HasMember("luks_version");
    if (!mount.luks && has_luks_settings) {
        problems.push_back(fmt::format(FMT_COMPILE("{}: 'luks_mapper' and 'luks_version' need 'luks_passphrase'"), where));
    }
    if (mount.luks && mount.luks_mapper_name.empty()) {
        // the mapper name the auto layouts use, so crypttab looks the same
        if (mount.mountpoint == "/"sv) {
            mount.luks_mapper_name = cachyos::installer::kLuksRootMapper;
        } else {
            problems.push_back(fmt::format(FMT_COMPILE("{}: 'luks_mapper' is required for an encrypted '{}'"), where, mount.mountpoint));
        }
    }
    if (const auto version = field.string("luks_version"sv); version == "luks1"sv) {
        mount.luks_version = gucc::crypto::LuksVersion::Luks1;
    } else if (!version.empty() && version != "luks2"sv) {
        problems.push_back(fmt::format(FMT_COMPILE("{}: 'luks_version' must be 'luks1' or 'luks2', got '{}'"), where, version));
    }
    return mount;
}

auto parse_partition_edits(const rapidjson::Value& value) -> std::expected<PartitionEditsConfig, std::string> {
    static const std::vector kRequired{"mounts"sv};
    static const std::vector kOptional{"ops"sv};

    if (!value.IsObject()) {
        return std::unexpected("'partition_edits' must be an object");
    }
    std::vector<std::string> problems;
    check_keys(value, "partition_edits"sv, kRequired, kOptional, problems);

    // rapidjson arrays are contiguous
    const auto rows = [&value, &problems](const char* key) -> std::span<const rapidjson::Value> {
        if (!value.HasMember(key)) {
            return {};
        }
        if (!value[key].IsArray()) {
            problems.push_back(fmt::format(FMT_COMPILE("partition_edits: '{}' must be an array"), key));
            return {};
        }
        return {value[key].Begin(), value[key].Size()};
    };
    PartitionEditsConfig edits;
    for (const auto& [index, row] : rows("ops") | std::ranges::views::enumerate) {
        edits.ops.push_back(parse_partition_op(row, static_cast<std::size_t>(index), problems));
    }
    for (const auto& [index, row] : rows("mounts") | std::ranges::views::enumerate) {
        edits.mounts.push_back(parse_staged_mount(row, static_cast<std::size_t>(index), problems));
    }

    if (!problems.empty()) {
        return std::unexpected(fmt::format(FMT_COMPILE("invalid 'partition_edits':\n  - {}"), fmt::join(problems, "\n  - ")));
    }
    return edits;
}

// pacman package name: lowercase alphanumerics and @._+-, not leading with - or .
constexpr auto is_package_name(std::string_view name) noexcept -> bool {
    constexpr auto is_name_char = [](char chr) {
        return (chr >= 'a' && chr <= 'z') || (chr >= '0' && chr <= '9') || std::string_view{"@._+-"}.contains(chr);
    };
    return !name.empty() && !name.starts_with('-') && !name.starts_with('.') && std::ranges::all_of(name, is_name_char);
}

auto package_list_problems(const cachyos::installer::InstallerConfig& config) -> std::vector<std::string> {
    std::vector<std::string> problems;
    for (const auto& [key, list] : std::initializer_list<std::pair<std::string_view, const std::vector<std::string>*>>{
             {"additional_packages"sv, &config.additional_packages},
             {"excluded_packages"sv, &config.excluded_packages},
         }) {
        for (const auto& name : *list | std::ranges::views::filter(std::not_fn(is_package_name))) {
            problems.push_back(fmt::format(FMT_COMPILE("'{}': '{}' is not a package name"), key, name));
        }
    }
    for (const auto& name : config.additional_packages | std::ranges::views::filter([&config](const std::string& pkg) { return std::ranges::contains(config.excluded_packages, pkg); })) {
        problems.push_back(fmt::format(FMT_COMPILE("'{}' is both in 'additional_packages' and 'excluded_packages'"), name));
    }
    return problems;
}

auto collect_unknown_keys(auto&& doc) noexcept -> std::vector<std::string> {
    std::vector<std::string> unknown_keys{};
    for (auto member = doc.MemberBegin(); member != doc.MemberEnd(); ++member) {
        const auto name = std::string_view{member->name.GetString(), member->name.GetStringLength()};
        if (!std::ranges::contains(kKnownKeys, name)) {
            unknown_keys.emplace_back(name);
        }
    }
    return unknown_keys;
}

// the lists come from the live system; one it cannot provide accepts anything
auto listed_value_problems(const cachyos::installer::InstallerConfig& config) -> std::vector<std::string> {
    std::vector<std::string> problems;
    if (config.xkb_model || config.xkb_variant) {
        const auto rules = gucc::keyboard::get_xkb_rules();
        if (config.xkb_model && !rules.models.empty() && !std::ranges::contains(rules.models, *config.xkb_model, &gucc::keyboard::XkbEntry::name)) {
            problems.push_back(fmt::format(FMT_COMPILE("unknown 'xkb_model': '{}'"), *config.xkb_model));
        }
        const auto layout = config.xkbmap.value_or("");
        if (config.xkb_variant && !rules.variants.empty()
            && std::ranges::none_of(rules.variants, [&](const gucc::keyboard::XkbVariant& variant) { return variant.layout == layout && variant.name == *config.xkb_variant; })) {
            problems.push_back(fmt::format(FMT_COMPILE("unknown 'xkb_variant' '{}' for layout '{}'"), *config.xkb_variant, layout));
        }
    }
    if (config.formats_locale) {
        const auto locales = gucc::locale::get_possible_locales();
        if (!locales.empty() && !std::ranges::contains(locales, *config.formats_locale)) {
            problems.push_back(fmt::format(FMT_COMPILE("unknown 'formats_locale': '{}'"), *config.formats_locale));
        }
    }
    return problems;
}

}  // namespace

namespace cachyos::installer {

auto partition_type_from_string(std::string_view type_str) noexcept
    -> std::optional<PartitionType> {
    if (type_str == "root"sv) {
        return PartitionType::Root;
    }
    if (type_str == "boot"sv) {
        return PartitionType::Boot;
    }
    if (type_str == "additional"sv) {
        return PartitionType::Additional;
    }
    return std::nullopt;
}

auto partition_type_to_string(PartitionType type) noexcept -> std::string_view {
    switch (type) {
    case PartitionType::Root:
        return "root"sv;
    case PartitionType::Boot:
        return "boot"sv;
    case PartitionType::Additional:
        return "additional"sv;
    }
    return "unknown"sv;
}

auto get_default_config() noexcept -> InstallerConfig {
    return InstallerConfig{
        .menus         = 2,
        .headless_mode = false,
        .server_mode   = false,
    };
}

auto parse_installer_config(std::string_view json_content) noexcept
    -> std::expected<InstallerConfig, std::string> {
    if (json_content.empty()) {
        return get_default_config();
    }

    rapidjson::Document doc;
    doc.Parse(json_content.data(), json_content.size());
    if (doc.HasParseError()) {
        return std::unexpected(fmt::format(FMT_COMPILE("JSON parse error at offset {}"), doc.GetErrorOffset()));
    }
    if (!doc.IsObject()) {
        return std::unexpected("JSON root must be an object");
    }

    // reject unknown keys instead of ignoring them
    if (const auto unknown = collect_unknown_keys(doc); !unknown.empty()) {
        return std::unexpected(fmt::format(FMT_COMPILE("unknown config keys: {}"), fmt::join(unknown, ", ")));
    }

    InstallerConfig config{};

    const bool has_menus        = doc.HasMember("menus");
    const bool has_install_type = doc.HasMember("install_type");
    if (has_menus && has_install_type) {
        return std::unexpected("'menus' and its alias 'install_type' cannot both be set");
    }
    if (has_install_type) {
        if (!doc["install_type"].IsString()) {
            return std::unexpected("'install_type' must be a string ('simple' or 'advanced')");
        }
        const auto value = std::string_view{doc["install_type"].GetString()};
        if (value == "simple"sv) {
            config.menus = 1;
        } else if (value == "advanced"sv) {
            config.menus = 2;
        } else {
            return std::unexpected(fmt::format(FMT_COMPILE("'install_type' must be 'simple' or 'advanced', got '{}'"), value));
        }
    } else {
        if (!has_menus || !doc["menus"].IsInt()) {
            return std::unexpected("'menus' (or its alias 'install_type') is required; 'menus' must be an integer");
        }
        config.menus = doc["menus"].GetInt();
    }

    // TODO(vnepogodin): refactor that shit later

    for (const auto& [key, out] : std::initializer_list<std::pair<const char*, bool*>>{
             {"headless_mode", &config.headless_mode},
             {"server_mode", &config.server_mode},
             {"allow_auto_partition", &config.allow_auto_partition},
             {"encrypt_swap", &config.encrypt_swap},
             {"hostcache", &config.hostcache},
             {"autologin", &config.autologin},
             {"chwd", &config.chwd},
             {"carry_network", &config.carry_network},
             {"os_prober", &config.os_prober},
         }) {
        if (auto err = parse_optional_bool(doc, key, *out)) {
            return std::unexpected(std::move(*err));
        }
    }

    for (const auto& [key, out] : std::initializer_list<std::pair<const char*, std::optional<std::string>*>>{
             {"device", &config.device},
             {"fs_name", &config.fs_name},
             {"mount_opts", &config.mount_opts},
             {"hostname", &config.hostname},
             {"locale", &config.locale},
             {"formats_locale", &config.formats_locale},
             {"xkbmap", &config.xkbmap},
             {"xkb_model", &config.xkb_model},
             {"xkb_variant", &config.xkb_variant},
             {"console_keymap", &config.console_keymap},
             {"timezone", &config.timezone},
             {"user_name", &config.user_name},
             {"user_full_name", &config.user_full_name},
             {"user_pass", &config.user_pass},
             {"user_shell", &config.user_shell},
             {"root_pass", &config.root_pass},
             {"zfs_passphrase", &config.zfs_passphrase},
             {"luks_passphrase", &config.luks_passphrase},
             {"kernel", &config.kernel},
             {"desktop", &config.desktop},
             {"bootloader", &config.bootloader},
             {"server_profile", &config.server_profile},
             {"net_profiles_path", &config.net_profiles_path},
             {"post_install", &config.post_install},
             {"hw_clock", &config.hw_clock},
         }) {
        if (auto err = parse_optional_string(doc, key, *out)) {
            return std::unexpected(std::move(*err));
        }
    }

    for (const auto& [key, out] : std::initializer_list<std::pair<const char*, std::vector<std::string>*>>{
             {"ssh_authorized_keys", &config.ssh_authorized_keys},
             {"server_extra_packages", &config.server_extra_packages},
             {"user_groups", &config.user_groups},
             {"netinstall_groups", &config.netinstall_groups},
             {"additional_packages", &config.additional_packages},
             {"excluded_packages", &config.excluded_packages},
         }) {
        if (auto err = parse_optional_string_array(doc, key, *out)) {
            return std::unexpected(std::move(*err));
        }
    }
    if (const auto problems = package_list_problems(config); !problems.empty()) {
        return std::unexpected(fmt::format(FMT_COMPILE("{}"), fmt::join(problems, "; ")));
    }

    for (const auto& [key, out] : std::initializer_list<std::pair<const char*, std::vector<std::uint16_t>*>>{
             {"server_extra_tcp_ports", &config.server_extra_tcp_ports},
             {"server_extra_udp_ports", &config.server_extra_udp_ports},
         }) {
        if (auto err = parse_optional_port_array(doc, key, *out)) {
            return std::unexpected(std::move(*err));
        }
    }

    // our aliases
    for (const auto& [canonical, alias, field] : std::initializer_list<std::tuple<const char*, const char*, std::optional<std::string>*>>{
             {"xkbmap", "keymap", &config.xkbmap},
             {"user_name", "username", &config.user_name},
             {"user_pass", "user_password", &config.user_pass},
             {"root_pass", "root_password", &config.root_pass},
         }) {
        if (auto err = apply_string_alias(doc, canonical, alias, *field)) {
            return std::unexpected(std::move(*err));
        }
    }

    // typed enums
    if (config.fs_name && !std::ranges::contains(data::available_filesystems, *config.fs_name)) {
        return std::unexpected(fmt::format(FMT_COMPILE("'fs_name' must be one of {}, got '{}'"), fmt::join(data::available_filesystems, ", "), *config.fs_name));
    }
    if (config.bootloader && !gucc::bootloader::bootloader_from_string(*config.bootloader)) {
        return std::unexpected(fmt::format(FMT_COMPILE("unknown 'bootloader': '{}'"), *config.bootloader));
    }
    if (config.hw_clock && *config.hw_clock != "utc"sv && *config.hw_clock != "localtime"sv) {
        return std::unexpected(fmt::format(FMT_COMPILE("'hw_clock' must be 'utc' or 'localtime', got '{}'"), *config.hw_clock));
    }

    // NOTE(vnepogodin): deprecated notice remove later
    const bool server_mode_present = doc.HasMember("server_mode");
    if (config.server_profile.has_value()) {
        if (server_mode_present && !config.server_mode) {
            return std::unexpected("server profile must be used only with enabled server mode");
        }
        config.server_mode = true;
    } else if (config.server_mode) {
        spdlog::warn("'server_mode' is deprecated. maped to server_profile minimal");
        config.server_profile = "minimal";
    }

    // Parse partitions (optional, but required in headless mode)
    if (doc.HasMember("partitions")) {
        if (!doc["partitions"].IsArray()) {
            return std::unexpected("'partitions' must be an array");
        }

        for (const auto& part_value : doc["partitions"].GetArray()) {
            if (!part_value.IsObject()) {
                return std::unexpected("Each partition must be an object");
            }

            const auto& part_obj = part_value.GetObject();

            // Validate required partition fields
            if (!part_obj.HasMember("name") || !part_obj["name"].IsString()) {
                return std::unexpected("Partition 'name' is required and must be a string");
            }
            if (!part_obj.HasMember("mountpoint") || !part_obj["mountpoint"].IsString()) {
                return std::unexpected("Partition 'mountpoint' is required and must be a string");
            }
            if (!part_obj.HasMember("size") || !part_obj["size"].IsString()) {
                return std::unexpected("Partition 'size' is required and must be a string");
            }
            if (!part_obj.HasMember("type") || !part_obj["type"].IsString()) {
                return std::unexpected("Partition 'type' is required and must be a string");
            }

            PartitionConfig part_config{};
            part_config.name       = part_obj["name"].GetString();
            part_config.mountpoint = part_obj["mountpoint"].GetString();
            part_config.size       = part_obj["size"].GetString();

            // Validate and parse partition type
            const auto& type_str = std::string_view{part_obj["type"].GetString()};
            auto part_type       = partition_type_from_string(type_str);
            if (!part_type) {
                return std::unexpected(fmt::format(FMT_COMPILE("Invalid partition type '{}'. Valid types: root, boot, additional"), type_str));
            }
            part_config.type = *part_type;

            // Parse fs_name (optional for root if global fs_name is set)
            if (part_obj.HasMember("fs_name")) {
                if (!part_obj["fs_name"].IsString()) {
                    return std::unexpected("Partition 'fs_name' must be a string");
                }
                part_config.fs_name = part_obj["fs_name"].GetString();
            } else if (part_config.type == PartitionType::Root && config.fs_name) {
                // For root partition, inherit from global fs_name if not specified
                part_config.fs_name = *config.fs_name;
            } else if (part_config.type != PartitionType::Root) {
                return std::unexpected(fmt::format(FMT_COMPILE("'fs_name' is required for partition type '{}'"), type_str));
            } else {
                return std::unexpected("'fs_name' is required for root partition when global fs_name is not set");
            }

            config.partitions.push_back(std::move(part_config));
        }
    }

    if (doc.HasMember("partition_edits")) {
        auto edits = parse_partition_edits(doc["partition_edits"]);
        if (!edits) {
            return std::unexpected(std::move(edits).error());
        }
        config.partition_edits = *std::move(edits);
    }

    // Parse subvolumes (optional)
    if (doc.HasMember("subvolumes")) {
        if (doc["subvolumes"].IsString()) {
            const auto& subvols_str = std::string_view{doc["subvolumes"].GetString()};
            if (!subvols_str.empty() && subvols_str != "default"sv) {
                return std::unexpected(fmt::format(FMT_COMPILE("'subvolumes' string must be 'default', got '{}'"), subvols_str));
            }
            config.use_default_subvolumes = true;
        } else if (doc["subvolumes"].IsArray()) {
            config.use_default_subvolumes = false;
            for (const auto& subvol_value : doc["subvolumes"].GetArray()) {
                if (!subvol_value.IsObject()) {
                    return std::unexpected("Each subvolume entry must be an object");
                }

                const auto& subvol_obj = subvol_value.GetObject();
                if (!subvol_obj.HasMember("subvolume") || !subvol_obj["subvolume"].IsString()) {
                    return std::unexpected("Subvolume 'subvolume' is required and must be a string");
                }
                if (!subvol_obj.HasMember("mountpoint") || !subvol_obj["mountpoint"].IsString()) {
                    return std::unexpected("Subvolume 'mountpoint' is required and must be a string");
                }

                SubvolumeConfig subvol_config{
                    .subvolume  = subvol_obj["subvolume"].GetString(),
                    .mountpoint = subvol_obj["mountpoint"].GetString(),
                };
                config.subvolumes.push_back(std::move(subvol_config));
            }
        } else {
            return std::unexpected("'subvolumes' must be a string ('default') or an array");
        }
    }

    // zfs handling
    const auto root_fs     = root_fs_name(config);
    const bool root_is_zfs = root_fs == "zfs"sv;
    if (config.zfs_passphrase && !root_is_zfs) {
        return std::unexpected(fmt::format(FMT_COMPILE("'zfs_passphrase' requires a zfs root filesystem, but root is '{}'"), root_fs));
    }
    if (!config.subvolumes.empty() && root_is_zfs) {
        return std::unexpected("'subvolumes' apply to a btrfs root only");
    }

    // headless defaults
    // NOTE: may adjust into own config similarly to calamares
    if (config.headless_mode) {
        if (!config.hostname) {
            config.hostname = "cachyos";
        }
        if (!config.locale) {
            config.locale = "en_US.UTF-8";
        }
        if (!config.xkbmap) {
            config.xkbmap = "us";
        }
        if (!config.timezone) {
            config.timezone = "UTC";
        }
        if (!config.hw_clock) {
            config.hw_clock = "utc";
        }
        if (!config.user_shell) {
            config.user_shell = "/bin/bash";
        }
        // server edition has own defaults
        if (!config.kernel && !config.server_profile) {
            config.kernel = "linux-cachyos";
        }
    }

    return config;
}

auto validate_headless_config(const InstallerConfig& config) noexcept
    -> std::expected<void, std::vector<std::string>> {
    if (!config.headless_mode) {
        return {};
    }

    const bool needs_layout = !config.allow_auto_partition;
    const bool is_server    = config.server_profile.has_value();

    const bool desktop_ok = is_server
        ? (!config.desktop.has_value() || config.desktop->empty())
        : config.desktop.has_value();

    const auto is_present = std::initializer_list<std::pair<std::string_view, bool>>{
        {"'device'"sv, config.device.has_value()},
        {"'fs_name'"sv, config.fs_name.has_value()},
        {"'partitions' or 'partition_edits'"sv, !needs_layout || !config.partitions.empty() || config.partition_edits.has_value()},
        {"'user_name'"sv, config.user_name.has_value()},
        {"'user_pass'"sv, config.user_pass.has_value()},
        {is_server ? "'desktop' cannot be used with server profile"sv : "'desktop'"sv, desktop_ok},
        {"'ssh_authorized_keys' required for server profile"sv, !is_server || !config.ssh_authorized_keys.empty()},
    };

    const auto missing_fields = is_present
        | std::ranges::views::filter([](const auto& entry) { return !entry.second; })
        | std::ranges::views::keys
        | std::ranges::to<std::vector<std::string_view>>();

    std::vector<std::string> problems{};
    if (!missing_fields.empty()) {
        problems.emplace_back(fmt::format(FMT_COMPILE("HEADLESS mode requires: {}"), fmt::join(missing_fields, ", ")));
    }

    // NOTE: checked here rather than at useradd/hostnamectl time.
    const auto check = [&problems](std::string_view key, const std::optional<std::string>& value, auto validate) {
        if (!value) {
            return;
        }
        if (auto res = validate(*value); !res) {
            problems.emplace_back(fmt::format(FMT_COMPILE("invalid '{}': {}"), key, res.error()));
        }
    };
    check("hostname"sv, config.hostname, validate_hostname);
    check("user_name"sv, config.user_name, validate_username);
    check("user_full_name"sv, config.user_full_name, validate_full_name);
    check("user_pass"sv, config.user_pass, validate_password);
    check("root_pass"sv, config.root_pass, validate_password);

    problems.append_range(listed_value_problems(config));

    if (!problems.empty()) {
        return std::unexpected(std::move(problems));
    }
    return {};
}

auto installer_config_inputs(const InstallerConfig& cfg) noexcept -> cachyos::installer::InstallerInputs {
    cachyos::installer::InstallerInputs inputs{};

    inputs.ctx.device          = cfg.device.value_or("");
    inputs.ctx.filesystem_name = cfg.fs_name.value_or("");
    inputs.ctx.server_mode     = cfg.server_mode;
    inputs.ctx.kernel          = cfg.kernel.value_or("");
    inputs.ctx.desktop         = cfg.desktop.value_or("");
    inputs.ctx.bootloader      = bootloader_from_name(cfg.bootloader);
    inputs.ctx.encrypt_swap    = cfg.encrypt_swap;
    inputs.ctx.hostcache       = cfg.hostcache;

    inputs.ctx.server_profile         = cfg.server_profile.value_or("");
    inputs.ctx.ssh_authorized_keys    = cfg.ssh_authorized_keys;
    inputs.ctx.server_extra_packages  = cfg.server_extra_packages;
    inputs.ctx.server_extra_tcp_ports = cfg.server_extra_tcp_ports;
    inputs.ctx.server_extra_udp_ports = cfg.server_extra_udp_ports;
    inputs.ctx.net_profiles_user_path = cfg.net_profiles_path.value_or("");

    inputs.ctx.install_chwd_profiles = cfg.chwd;
    inputs.ctx.carry_live_network    = cfg.carry_network;
    inputs.ctx.disable_os_prober     = !cfg.os_prober;
    inputs.ctx.netinstall_groups     = cfg.netinstall_groups;
    inputs.ctx.additional_packages   = cfg.additional_packages;
    inputs.ctx.excluded_packages     = cfg.excluded_packages;
    inputs.ctx.post_install_script   = cfg.post_install.value_or("");

    const auto& console_keymap = cfg.console_keymap ? cfg.console_keymap : cfg.xkbmap;
    if (console_keymap) {
        inputs.ctx.keymap = *console_keymap;
    }

    inputs.sys.hostname = cfg.hostname.value_or("");
    inputs.sys.locale         = cfg.locale.value_or("");
    inputs.sys.formats_locale = cfg.formats_locale.value_or("");
    inputs.sys.xkbmap         = cfg.xkbmap.value_or("");
    inputs.sys.xkb_model      = cfg.xkb_model.value_or("");
    inputs.sys.xkb_variant    = cfg.xkb_variant.value_or("");
    inputs.sys.keymap         = console_keymap.value_or("");
    inputs.sys.timezone       = cfg.timezone.value_or("");
    if (cfg.hw_clock) {
        inputs.sys.hw_clock = (*cfg.hw_clock == "localtime"sv)
            ? SystemSettings::HwClock::Localtime
            : SystemSettings::HwClock::UTC;
    }

    inputs.user.username  = cfg.user_name.value_or("");
    inputs.user.full_name = cfg.user_full_name.value_or("");
    inputs.user.password  = cfg.user_pass.value_or("");
    inputs.user.shell     = cfg.user_shell.value_or("");
    inputs.user.groups    = cfg.user_groups;
    inputs.user.autologin = cfg.autologin;

    // Calamares' "use the same password for the administrator account" default
    inputs.root_password = cfg.root_pass ? *cfg.root_pass : cfg.user_pass.value_or("");

    return inputs;
}

auto installer_config_to_inputs(const InstallerConfig& cfg) noexcept
    -> std::expected<cachyos::installer::InstallerInputs, std::string> {
    auto inputs = installer_config_inputs(cfg);

    const auto sysinfo = cachyos::installer::detect_system();
    if (!sysinfo) {
        return std::unexpected(fmt::format("detect_system failed: {}", sysinfo.error()));
    }
    inputs.ctx.system_mode = sysinfo->system_mode;

    auto strategy = headless_strategy_from_config(cfg, inputs.ctx.is_uefi());
    if (!strategy) {
        return std::unexpected(fmt::format(FMT_COMPILE("invalid partition configuration:\n  - {}"),
            fmt::join(strategy.error(), "\n  - ")));
    }
    inputs.ctx.strategy = std::move(*strategy);

    if (auto res = cachyos::installer::init_server_profile(inputs.ctx); !res) {
        return std::unexpected(std::move(res).error());
    }
    if (inputs.ctx.kernel.empty()) {
        const bool has_server_kernel = inputs.ctx.resolved_server && !inputs.ctx.resolved_server->default_kernel.empty();
        inputs.ctx.kernel            = has_server_kernel
            ? inputs.ctx.resolved_server->default_kernel
            : "linux-cachyos";
    }

    return inputs;
}

}  // namespace cachyos::installer
