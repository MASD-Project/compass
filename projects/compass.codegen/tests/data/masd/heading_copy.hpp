/* -*-  -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * Licence.
 */
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_copy.hpp.mustache
 * To modify, update the template and regenerate.
 */
#ifndef COMPASS_DB_IO_HEADING_COPY_HPP
#define COMPASS_DB_IO_HEADING_COPY_HPP

#include <cstddef>
#include <string_view>
#include "compass.db/ops/copy_text.hpp"
#include "compass.db/types/heading_row.hpp"
#include "compass.store/types/blob_id.hpp"

namespace compass::db::io {

/**
 * @brief The columns of corpus.heading that write_copy writes,
 * in its order, for the column list of a COPY ... FROM STDIN.
 */
inline constexpr std::string_view heading_copy_columns =
    "hash, ord, parent_ord, state, tags";

/**
 * @brief Writes a row of corpus.heading to @p w, in the order of
 * heading_copy_columns.
 */
void write_copy(ops::copy_writer& w,
    const store::types::blob_id& hash,
    std::size_t ord,
    const types::heading_row& r);

}

#endif
