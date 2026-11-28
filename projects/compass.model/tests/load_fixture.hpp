/* -*- mode: c++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*-
 *
 * Copyright (C) 2026 Marco Craveiro <marco.craveiro@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation; either version 3 of the License, or (at your option) any later
 * version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program; if not, write to the Free Software Foundation, Inc., 51
 * Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */
#ifndef COMPASS_MODEL_TESTS_LOAD_FIXTURE_HPP
#define COMPASS_MODEL_TESTS_LOAD_FIXTURE_HPP

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>
#include "compass.ingest/org/parser.hpp"
#include "compass.model/io/json.hpp"
#include "compass.model/ops/load.hpp"
#include "compass.model/ops/masd_entity.hpp"

namespace compass::model::tests {

/**
 * @brief A checkout held in memory: documents by path, parsed when added.
 */
class checkout final {
public:
    void add(std::string path, std::string source) {
        auto& d = documents_.emplace_back();
        d.path = std::move(path);
        d.source = std::move(source);
        compass::ingest::org::parse(d.source, d.tables);
        d.view = compass::org::types::view(d.tables);
        index_[d.path] = &d;
    }

    /**
     * @brief Adds the documents of projects/modeling a model reads: the
     * simple-lookup profile and a custom type registry holding
     * cron_expression, each with the rows of ORE Studio's own that the
     * tests touch, so a model loads as it does there.
     */
    void add_modeling_documents() {
        add("projects/modeling/variability_simple_lookup.org",
            "#+title: variability_simple_lookup\n\n* Assignments\n\n"
            "| Feature | Value |\n|------+-------|\n"
            "| [[id:A7223BE6-4D0F-47CE-8E31-9D896D970CB3][has_tenant_id]] "
            "| true |\n"
            "| [[id:4F426ED0-E75D-47CC-B8E8-1775185D08D0][system_scope]] "
            "| false |\n"
            "| [[id:743EBB4F-46EE-48C2-AF8C-205FF7958AC2]"
            "[nullable_tenant_id]] | false |\n"
            "| [[id:9307F2AC-EFBE-4D4A-873A-C609CD94C363]"
            "[has_uuid_primary_key]] | false |\n"
            "| [[id:6EDA740C-D053-4E1B-98EB-E1AD87B6A639]"
            "[has_change_reason_cache]] | true |\n"
            "| [[id:26409919-470E-4820-B8C1-AC816181F894][has_pagination]] "
            "| true |\n");
        add("projects/modeling/cpp_custom_types.org",
            "#+title: cpp_custom_types\n\n* The registry\n\n"
            "| Type | Header |\n|------+--------|\n"
            "| =cron_expression= "
            "| =\"ores.scheduler.api/domain/cron_expression.hpp\"= |\n");
    }

    /**
     * @brief The canonical JSON of the model at @p path, loaded with every
     * other document of the checkout visible to it.
     */
    [[nodiscard]] std::string load_json(std::string_view path) const {
        const auto& d = *index_.at(std::string(path));
        const auto find = finder();
        const auto doc = document_of(d);
        const auto type = ops::model_type_of(ops::declared_type(doc));
        types::model_tables tables;
        ops::builder b(tables);
        ops::load_cache cache;
        const auto id = ops::load_model(b, doc, *type, find, lister(), cache);
        std::string out;
        io::write_json(out, tables, tables.models.roots[id]);
        return out;
    }

    /**
     * @brief Why load_model refuses the model at @p path, or empty when it
     * loads.
     */
    [[nodiscard]] std::string load_error(std::string_view path) const {
        const auto doc = document_of(*index_.at(std::string(path)));
        const auto type = ops::model_type_of(ops::declared_type(doc));
        types::model_tables tables;
        ops::builder b(tables);
        ops::load_cache cache;
        std::string error;
        std::ignore = ops::load_model(b, doc, *type, finder(), lister(),
            cache, &error);
        return error;
    }

    /**
     * @brief The masd.codegen.entity model at @p path, read with every
     * other document of the checkout visible to it.
     */
    [[nodiscard]] types::masd_entity masd_entity(std::string_view path) const {
        ops::load_cache cache;
        return ops::read_masd_entity(document_of(*index_.at(std::string(path))),
            finder(), cache);
    }

    /**
     * @brief The masd.codegen.operation model at @p path.
     */
    [[nodiscard]] types::masd_operation masd_operation(
        std::string_view path) const {
        ops::load_cache cache;
        return ops::read_masd_operation(
            document_of(*index_.at(std::string(path))), cache);
    }

    /**
     * @brief The masd.codegen.component model at @p path.
     */
    [[nodiscard]] types::masd_component masd_component(
        std::string_view path) const {
        ops::load_cache cache;
        return ops::read_masd_component(
            document_of(*index_.at(std::string(path))), cache);
    }

    /**
     * @brief The physical-space overrides of the model at @p path, a later
     * pair winning as it does in a dict.
     */
    [[nodiscard]] std::map<std::string, bool> overrides(
        std::string_view path) const {
        const auto& d = *index_.at(std::string(path));
        ops::outline o;
        ops::build_outline(d.source, d.view, o);
        ops::load_cache cache;
        std::map<std::string, bool> out;
        for (auto& [key, enabled] : ops::physical_space_overrides(o,
                finder(), cache))
            out[key] = enabled;
        return out;
    }

private:
    [[nodiscard]] ops::document_lister lister() const {
        return [this](std::string_view prefix) {
            std::vector<std::string_view> out;
            for (const auto& [path, d] : index_) {
                if (path.starts_with(prefix))
                    out.push_back(d->path);
            }
            return out;
        };
    }

    [[nodiscard]] ops::document_finder finder() const {
        return [this](std::string_view p) -> std::optional<ops::document> {
            const auto it = index_.find(std::string(p));
            if (it == index_.end())
                return std::nullopt;
            return document_of(*it->second);
        };
    }

    struct parsed {
        std::string path;
        std::string source;
        compass::org::types::tables tables;
        compass::org::types::tables_view view;
    };

    static ops::document document_of(const parsed& p) {
        return {p.path, p.source, &p.view};
    }

    std::deque<parsed> documents_;
    std::map<std::string, const parsed*> index_;
};

}

#endif
