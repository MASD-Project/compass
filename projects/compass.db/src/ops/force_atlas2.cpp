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
#include "compass.db/ops/force_atlas2.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <thread>

// The reference computes each expression in double precision and rounds only
// on storing to its single precision matrix; a fused multiply-add would round
// differently. The build turns contraction off for this file on gcc and
// clang; MSVC takes it from here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma fp_contract(off)
#endif

namespace compass::db::ops {

namespace {

constexpr double scaling_ratio = 10;
constexpr double gravity = 0.05;
constexpr double theta_squared = 0.5 * 0.5;
constexpr std::size_t barnes_hut_above = 2000;
constexpr int subdivision_attempts = 3;
constexpr unsigned max_threads = 8;

constexpr double movement_at_rest = 5e-5;
constexpr std::int32_t check_every = 10;
constexpr int checks_at_rest = 3;
constexpr std::int32_t iteration_cap = 3000;

constexpr double offset_of_diagonal = 0.01;

constexpr std::int32_t none = -1;

}

struct force_atlas2::region final {
    std::int32_t node = none;
    double centre_x = 0;
    double centre_y = 0;
    double size = 0;
    std::int32_t next_sibling = none;
    std::int32_t first_child = none;
    double mass = 0;
    double mass_centre_x = 0;
    double mass_centre_y = 0;
};

struct force_atlas2::body final {
    double x = 0;
    double y = 0;
    double mass = 0;
    double extent = 0;
    std::uint32_t skip = 0;
    std::int32_t node = none;
};

force_atlas2::force_atlas2(std::span<const types::point> start,
    std::span<const types::link> links)
    : links_(links.begin(), links.end()),
      x_(start.size()), y_(start.size()),
      dx_(start.size()), dy_(start.size()),
      old_dx_(start.size()), old_dy_(start.size()),
      mass_(start.size(), 1.0f), convergence_(start.size(), 1.0f),
      slow_down_(1 + std::log(static_cast<double>(start.size()))),
      barnes_hut_(start.size() > barnes_hut_above) {
    for (std::size_t n = 0; n < start.size(); ++n) {
        x_[n] = start[n].x;
        y_[n] = start[n].y;
    }
    for (const auto& l : links_) {
        mass_[l.source] += 1;
        mass_[l.target] += 1;
    }
}

std::vector<types::point> force_atlas2::positions() const {
    std::vector<types::point> r(x_.size());
    for (std::size_t n = 0; n < r.size(); ++n)
        r[n] = {.x = x_[n], .y = y_[n]};
    return r;
}

void force_atlas2::iterate() {
    const std::size_t count = x_.size();
    if (count == 0)
        return;
    old_dx_.swap(dx_);
    old_dy_.swap(dy_);
    std::ranges::fill(dx_, 0.0f);
    std::ranges::fill(dy_, 0.0f);

    if (barnes_hut_)
        repulse_through_regions(build_regions());
    else
        repulse_pairwise();
    pull_to_centre();
    attract();
    move();
}

std::vector<force_atlas2::region> force_atlas2::build_regions() const {
    const std::size_t count = x_.size();
    double min_x = std::numeric_limits<double>::infinity();
    double max_x = -min_x;
    double min_y = min_x;
    double max_y = -min_x;
    for (std::size_t n = 0; n < count; ++n) {
        min_x = std::min<double>(min_x, x_[n]);
        max_x = std::max<double>(max_x, x_[n]);
        min_y = std::min<double>(min_y, y_[n]);
        max_y = std::max<double>(max_y, y_[n]);
    }
    const double width = max_x - min_x;
    const double height = max_y - min_y;
    if (width > height) {
        min_y -= (width - height) / 2;
        max_y = min_y + width;
    } else {
        min_x -= (height - width) / 2;
        max_x = min_x + height;
    }

    std::vector<region> regions;
    regions.reserve(4 * count);
    regions.push_back({
        .centre_x = (min_x + max_x) / 2,
        .centre_y = (min_y + max_y) / 2,
        .size = std::max(max_x - min_x, max_y - min_y)});

    const auto quadrant = [&](std::int32_t r, double x, double y) {
        const auto& at = regions[static_cast<std::size_t>(r)];
        if (x < at.centre_x)
            return y < at.centre_y ? at.first_child : at.first_child + 1;
        return y < at.centre_y ? at.first_child + 2 : at.first_child + 3;
    };

    for (std::size_t n = 0; n < count; ++n) {
        const double x = x_[n];
        const double y = y_[n];
        const double mass = mass_[n];
        std::int32_t r = 0;
        int attempts = subdivision_attempts;
        while (true) {
            if (regions[static_cast<std::size_t>(r)].first_child >= 0) {
                const std::int32_t q = quadrant(r, x, y);
                auto& at = regions[static_cast<std::size_t>(r)];
                at.mass_centre_x =
                    (at.mass_centre_x * at.mass + x * mass) / (at.mass + mass);
                at.mass_centre_y =
                    (at.mass_centre_y * at.mass + y * mass) / (at.mass + mass);
                at.mass += mass;
                r = q;
                continue;
            }
            if (regions[static_cast<std::size_t>(r)].node < 0) {
                regions[static_cast<std::size_t>(r)].node =
                    static_cast<std::int32_t>(n);
                break;
            }

            const auto first = static_cast<std::int32_t>(regions.size());
            const region parent = regions[static_cast<std::size_t>(r)];
            const double half = parent.size / 2;
            const auto child = [&](double sx, double sy, std::int32_t next) {
                regions.push_back({
                    .centre_x = parent.centre_x + sx * half,
                    .centre_y = parent.centre_y + sy * half,
                    .size = half,
                    .next_sibling = next});
            };
            child(-1, -1, first + 1);
            child(-1, +1, first + 2);
            child(+1, -1, first + 3);
            child(+1, +1, parent.next_sibling);

            const auto held = static_cast<std::size_t>(parent.node);
            auto& at = regions[static_cast<std::size_t>(r)];
            at.first_child = first;
            const std::int32_t q = quadrant(r, x_[held], y_[held]);
            at.mass = mass_[held];
            at.mass_centre_x = x_[held];
            at.mass_centre_y = y_[held];
            regions[static_cast<std::size_t>(q)].node = parent.node;
            at.node = none;

            const std::int32_t q2 = quadrant(r, x, y);
            if (q == q2) {
                // Out of attempts, the reference leaves the node out of the
                // tree: nothing repels from it this iteration.
                if (attempts-- != 0) {
                    r = q;
                    continue;
                }
                break;
            }
            regions[static_cast<std::size_t>(q2)].node =
                static_cast<std::int32_t>(n);
            break;
        }
    }
    return regions;
}

void force_atlas2::repulse_through_regions(
    const std::vector<region>& regions) {
    std::vector<body> bodies;
    bodies.reserve(regions.size());
    std::vector<std::uint32_t> order;
    order.reserve(x_.size());
    struct unclosed final {
        std::int32_t next_sibling;
        std::size_t body;
    };
    std::vector<unclosed> open;
    for (std::int32_t r = 0; r >= 0;) {
        const auto& at = regions[static_cast<std::size_t>(r)];
        for (; !open.empty() && open.back().next_sibling == r;
            open.pop_back())
            bodies[open.back().body].skip =
                static_cast<std::uint32_t>(bodies.size());
        if (at.first_child >= 0) {
            open.push_back({at.next_sibling, bodies.size()});
            bodies.push_back({
                .x = at.mass_centre_x,
                .y = at.mass_centre_y,
                .mass = at.mass,
                .extent = 4 * at.size * at.size});
            r = at.first_child;
            continue;
        }
        if (at.node >= 0) {
            const auto n = static_cast<std::size_t>(at.node);
            order.push_back(static_cast<std::uint32_t>(n));
            bodies.push_back({
                .x = x_[n], .y = y_[n], .mass = mass_[n], .node = at.node});
        }
        r = at.next_sibling;
    }
    for (const auto& o : open)
        bodies[o.body].skip = static_cast<std::uint32_t>(bodies.size());

    if (order.size() != x_.size()) {
        std::vector<bool> held(x_.size());
        for (const auto n : order)
            held[n] = true;
        for (std::size_t n = 0; n < x_.size(); ++n)
            if (!held[n])
                order.push_back(static_cast<std::uint32_t>(n));
    }

    const auto repulse = [&](std::size_t first, std::size_t last) {
        const std::size_t end = bodies.size();
        for (std::size_t at = first; at < last; ++at) {
            const std::size_t n = order[at];
            const double x = x_[n];
            const double y = y_[n];
            const double mass = mass_[n];
            float dx = 0;
            float dy = 0;
            for (std::size_t b = 0; b < end;) {
                const body& other = bodies[b];
                const double x_dist = x - other.x;
                const double y_dist = y - other.y;
                const double distance = x_dist * x_dist + y_dist * y_dist;
                if (other.node >= 0) {
                    ++b;
                    if (static_cast<std::size_t>(other.node) == n)
                        continue;
                } else if (other.extent / distance < theta_squared) {
                    b = other.skip;
                } else {
                    ++b;
                    continue;
                }
                if (distance > 0) {
                    const double factor =
                        (scaling_ratio * mass * other.mass) / distance;
                    dx = static_cast<float>(dx + x_dist * factor);
                    dy = static_cast<float>(dy + y_dist * factor);
                }
            }
            dx_[n] = dx;
            dy_[n] = dy;
        }
    };
    const std::size_t count = order.size();
    const std::size_t threads = std::clamp(
        std::thread::hardware_concurrency(), 1u, max_threads);
    const std::size_t slice = (count + threads - 1) / threads;
    std::vector<std::jthread> workers;
    for (std::size_t first = slice; first < count; first += slice)
        workers.emplace_back(repulse, first, std::min(count, first + slice));
    repulse(0, std::min(count, slice));
}

void force_atlas2::repulse_pairwise() {
    const std::size_t count = x_.size();
    for (std::size_t a = 0; a < count; ++a) {
        for (std::size_t b = 0; b < a; ++b) {
            const double x_dist = static_cast<double>(x_[a]) - x_[b];
            const double y_dist = static_cast<double>(y_[a]) - y_[b];
            const double distance =
                std::sqrt(x_dist * x_dist + y_dist * y_dist);
            if (distance > 0) {
                const double factor = (scaling_ratio * mass_[a] * mass_[b]) /
                    distance / distance;
                dx_[a] = static_cast<float>(dx_[a] + x_dist * factor);
                dy_[a] = static_cast<float>(dy_[a] + y_dist * factor);
                dx_[b] = static_cast<float>(dx_[b] - x_dist * factor);
                dy_[b] = static_cast<float>(dy_[b] - y_dist * factor);
            }
        }
    }
}

void force_atlas2::pull_to_centre() {
    const double g = gravity / scaling_ratio;
    for (std::size_t n = 0; n < x_.size(); ++n) {
        const double x = x_[n];
        const double y = y_[n];
        const double distance = std::sqrt(x * x + y * y);
        const double factor =
            distance > 0 ? scaling_ratio * mass_[n] * g : 0.0;
        dx_[n] = static_cast<float>(dx_[n] - x * factor);
        dy_[n] = static_cast<float>(dy_[n] - y * factor);
    }
}

void force_atlas2::attract() {
    double total_mass = 0;
    for (const float m : mass_)
        total_mass += m;
    const double coefficient = total_mass / static_cast<double>(mass_.size());
    for (const auto& l : links_) {
        const std::size_t a = l.source;
        const std::size_t b = l.target;
        const double x_dist = static_cast<double>(x_[a]) - x_[b];
        const double y_dist = static_cast<double>(y_[a]) - y_[b];
        const double factor = -coefficient / mass_[a];
        dx_[a] = static_cast<float>(dx_[a] + x_dist * factor);
        dy_[a] = static_cast<float>(dy_[a] + y_dist * factor);
        dx_[b] = static_cast<float>(dx_[b] - x_dist * factor);
        dy_[b] = static_cast<float>(dy_[b] - y_dist * factor);
    }
}

void force_atlas2::move() {
    for (std::size_t n = 0; n < x_.size(); ++n) {
        const double dx = dx_[n];
        const double dy = dy_[n];
        const double old_dx = old_dx_[n];
        const double old_dy = old_dy_[n];
        const double swinging = mass_[n] * std::sqrt(
            (old_dx - dx) * (old_dx - dx) + (old_dy - dy) * (old_dy - dy));
        const double traction = std::sqrt(
            (old_dx + dx) * (old_dx + dx) + (old_dy + dy) * (old_dy + dy)) / 2;
        const double speed = (convergence_[n] * std::log(1 + traction)) /
            (1 + std::sqrt(swinging));
        convergence_[n] = static_cast<float>(std::min(1.0,
            std::sqrt((speed * (dx * dx + dy * dy)) /
                (1 + std::sqrt(swinging)))));
        x_[n] = static_cast<float>(x_[n] + dx * (speed / slow_down_));
        y_[n] = static_cast<float>(y_[n] + dy * (speed / slow_down_));
    }
}

std::string layout_settings() {
    return std::format("forceatlas2 scaling {} gravity {} theta2 {} "
        "barnes-hut above {} attempts {} rest {} every {} times {} cap {} "
        "offset {}", scaling_ratio, gravity, theta_squared, barnes_hut_above,
        subdivision_attempts, movement_at_rest, check_every, checks_at_rest,
        iteration_cap, offset_of_diagonal);
}

std::vector<types::point> seed_positions(std::size_t count) {
    std::uint32_t seed = 1;
    const auto next = [&seed] {
        seed += 0x6d2b79f5u;
        std::uint32_t t = (seed ^ (seed >> 15)) * (1u | seed);
        t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
        return static_cast<float>((t ^ (t >> 14)) / 4294967296.0);
    };
    std::vector<types::point> r(count);
    for (auto& p : r) {
        p.x = next();
        p.y = next();
    }
    return r;
}

std::vector<types::point> start_positions(
    std::span<const std::optional<types::point>> stored,
    std::span<const std::string_view> ids,
    std::span<const types::link> links) {
    const std::size_t count = stored.size();
    double x0 = std::numeric_limits<double>::infinity();
    double x1 = -x0;
    double y0 = x0;
    double y1 = -x0;
    for (const auto& p : stored) {
        if (!p)
            continue;
        x0 = std::min<double>(x0, p->x);
        x1 = std::max<double>(x1, p->x);
        y0 = std::min<double>(y0, p->y);
        y1 = std::max<double>(y1, p->y);
    }
    if (x0 > x1)
        return seed_positions(count);

    struct neighbours final {
        double x = 0;
        double y = 0;
        std::size_t count = 0;
    };
    std::vector<neighbours> beside(count);
    const auto add = [&](std::size_t to, std::size_t from) {
        if (stored[to] || !stored[from])
            return;
        beside[to].x += stored[from]->x;
        beside[to].y += stored[from]->y;
        ++beside[to].count;
    };
    for (const auto& l : links) {
        add(l.source, l.target);
        add(l.target, l.source);
    }

    // Nodes at one point never part: nothing repels at no distance. So the
    // box new nodes are spread over has room for them, even around a single
    // stored position.
    const double least = scaling_ratio * std::sqrt(static_cast<double>(count));
    const auto widen = [least](double& low, double& high) {
        if (high - low >= least)
            return;
        const double middle = (low + high) / 2;
        low = middle - least / 2;
        high = middle + least / 2;
    };
    widen(x0, x1);
    widen(y0, y1);

    const double nudge = offset_of_diagonal * std::hypot(x1 - x0, y1 - y0);
    std::vector<types::point> r(count);
    for (std::size_t n = 0; n < count; ++n) {
        if (stored[n]) {
            r[n] = *stored[n];
            continue;
        }
        std::uint64_t hash = 14695981039346656037ull;
        for (const char c : ids[n])
            hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        // FNV-1a alone leaves two :ID:s that differ in their last character
        // a few millionths of the box apart; these rounds spread them.
        hash = (hash ^ (hash >> 33)) * 0xff51afd7ed558ccdull;
        hash = (hash ^ (hash >> 33)) * 0xc4ceb9fe1a85ec53ull;
        hash ^= hash >> 33;
        const double u = static_cast<double>(hash >> 32) / 4294967296.0;
        const double v =
            static_cast<double>(hash & 0xffffffffull) / 4294967296.0;
        const auto& b = beside[n];
        if (b.count != 0) {
            const auto of = static_cast<double>(b.count);
            r[n] = {.x = static_cast<float>(b.x / of + (u - 0.5) * nudge),
                .y = static_cast<float>(b.y / of + (v - 0.5) * nudge)};
        } else {
            r[n] = {.x = static_cast<float>(x0 + u * (x1 - x0)),
                .y = static_cast<float>(y0 + v * (y1 - y0))};
        }
    }
    return r;
}

types::settled_layout settle(std::span<const types::point> start,
    std::span<const types::link> links) {
    types::settled_layout r;
    force_atlas2 layout(start, links);
    std::vector<types::point> last(start.begin(), start.end());
    const std::size_t count = last.size();
    int calm = 0;
    while (count != 0 && r.iterations < iteration_cap &&
        calm < checks_at_rest) {
        for (std::int32_t k = 0; k < check_every; ++k)
            layout.iterate();
        r.iterations += check_every;
        auto now = layout.positions();
        double moved = 0;
        double x0 = std::numeric_limits<double>::infinity();
        double x1 = -x0;
        double y0 = x0;
        double y1 = -x0;
        for (std::size_t n = 0; n < count; ++n) {
            const double x = now[n].x;
            const double y = now[n].y;
            moved += std::hypot(x - last[n].x, y - last[n].y);
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
            y0 = std::min(y0, y);
            y1 = std::max(y1, y);
        }
        const double diagonal = std::hypot(x1 - x0, y1 - y0);
        const double rate = moved / static_cast<double>(count) /
            (diagonal != 0 ? diagonal : 1) / check_every;
        calm = rate < movement_at_rest ? calm + 1 : 0;
        last = std::move(now);
    }
    r.settled = calm >= checks_at_rest;
    r.positions = std::move(last);
    return r;
}

}
