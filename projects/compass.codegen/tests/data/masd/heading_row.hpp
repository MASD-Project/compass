/* -*-  -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * Licence.
 */
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_row.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_DB_TYPES_HEADING_ROW_HPP
#define COMPASS_DB_TYPES_HEADING_ROW_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace compass::db::types {

/**
 * @brief The values of corpus.heading.state.
 */
enum class heading_state : std::uint8_t { open, closed };

/**
 * @brief Each value of heading_state as corpus.heading stores it.
 */
[[nodiscard]] constexpr std::string_view to_string(heading_state v) noexcept {
    switch (v) {
    case heading_state::open: return "open";
    case heading_state::closed: return "closed";
    }
    return "open";
}

/**
 * @brief The heading_state @p text names, or none for any other text.
 */
[[nodiscard]] constexpr std::optional<heading_state> heading_state_of(
    std::string_view text) noexcept {
    if (text == "open")
        return heading_state::open;
    if (text == "closed")
        return heading_state::closed;
    return std::nullopt;
}

/**
 * @brief A row of corpus.heading.
 */
struct heading_row {
    std::optional<std::int32_t> parent;
    heading_state state = heading_state::closed;
    std::vector<std::string> tags;

    bool operator==(const heading_row&) const = default;
};

}

#endif
