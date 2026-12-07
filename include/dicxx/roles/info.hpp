// What the launcher tells the components of an application about the launch.
//
// After roles/info.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026 Septimal Mind)
// at revision 742f5dd.
#pragma once

#include <ostream>
#include <string>
#include <string_view>
#include <syncstream>
#include <vector>

#include "dicxx/dicxx.hpp"
#include "dicxx/roles/role.hpp"

namespace dicxx::roles {

// Info tells which roles the application has and which of them this launch runs. The launcher
// makes it available as a component.
struct Info {
    // available are all roles of the application, sorted by name.
    std::vector<Role> available;
    // required are the roles of this launch, in the order in which they were asked for.
    std::vector<Role> required;

    // find returns the available role of a name, or nullptr.
    constexpr const Role* find(std::string_view id) const {
        for (const Role& role : available) {
            if (role.descriptor().id == id) {
                return &role;
            }
        }
        return nullptr;
    }

    // to_string lists the available roles, one per line, with "[+]" in front of those that run.
    constexpr std::string to_string() const {
        std::vector<std::string> lines;
        for (const Role& role : available) {
            bool runs = false;
            for (const Role& asked : required) {
                runs = runs || asked.descriptor().id == role.descriptor().id;
            }
            lines.push_back((runs ? "[+] " : "[ ] ") + role.to_string());
        }
        return detail::join(lines, "\n");
    }
};

namespace detail {

// role_list renders the roles of an application for the message that refuses a command line.
constexpr std::string role_list(const std::vector<Role>& available) {
    if (available.empty()) {
        return "the application declares no roles";
    }
    return "Available roles:\n" + Info{available, {}}.to_string();
}

// format_axes renders axes as "repo:(prod|dummy) world:(real|mock)". An axis is given by one of
// its choices, as Module::axes gives it.
constexpr std::string format_axes(const std::vector<Choice>& axes) {
    std::vector<std::string> parts;
    for (const Choice& axis : axes) {
        parts.push_back(text(axis.axis_name()) + ":(" + join(axis.choice_names(), "|") + ")");
    }
    return join(parts, " ");
}

}  // namespace detail

// ActivationInfo lists the axes of the application with their choices. The launcher makes it
// available as a component.
struct ActivationInfo {
    // axes has one choice of every axis: it stands for the axis and gives the name of the axis and
    // the names of its choices.
    std::vector<Choice> axes;

    // to_string renders the axes as "repo:(prod|dummy) world:(real|mock)".
    constexpr std::string to_string() const { return detail::format_axes(axes); }
};

// AppInfo names the running application. The launcher makes it available as a component.
struct AppInfo {
    std::string name;
    std::string version;

    constexpr bool operator==(const AppInfo&) const = default;
};

// Output is where the roles of an application print what they are asked for, such as the text of
// ":help". The launcher makes it available as a component; its own log goes elsewhere.
struct Output {
    std::ostream& stream;
    // colors tells that the stream is a terminal that shows colors.
    bool colors = false;

    // print writes a text as a whole and hands it on at once, so that what several threads print
    // does not mix and a reader at the other end of a pipe sees it.
    void print(std::string_view text) const { std::osyncstream(stream) << text << std::flush; }
};

}  // namespace dicxx::roles
