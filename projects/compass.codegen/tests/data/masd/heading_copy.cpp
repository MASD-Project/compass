/* -*-  -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * Licence.
 */
/**
 * AUTO-GENERATED FILE - DO NOT EDIT MANUALLY
 * Template: masd_cpp_copy.cpp.mustache
 * To modify, update the template and regenerate.
 */
#include "compass.db/io/heading_copy.hpp"

namespace compass::db::io {

void write_copy(ops::copy_writer& w,
    const store::types::blob_id& hash,
    std::size_t ord,
    const types::heading_row& r) {
    w.field(hash);
    w.field(ord);
    w.field(r.parent);
    w.field(r.state);
    w.field(r.tags);
    w.end();
}

}
