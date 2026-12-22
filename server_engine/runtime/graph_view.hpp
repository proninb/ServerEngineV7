#pragma once

#include "type_ref.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <cassert>

namespace se7::runtime {

using index = std::uint32_t;

struct range {
    index begin{};
    index count{};
};

struct object_record {
    type_ref type;
    static constexpr index live_bit=1;
    index state{};

    [[nodiscard]] bool live() const noexcept { return (state & live_bit)!=0; }
};

struct member_record {
    index name{};
    type_ref type;
    index offset{};
};

struct type_layout {
    std::uint64_t size{};
    index alignment{};
};

enum class named_type_kind : std::uint8_t { structure, class_type, union_type, enumeration };

struct named_type_record {
    type_layout abi{};
    index nonvirtual_size{};
    type_ref underlying;
    named_type_kind kind{};
    bool polymorphic{};
    bool empty{};
};

struct base_record {
    type_ref type;
    index offset{};
};

static_assert(sizeof(base_record)==8);

struct static_connection {
    std::uint64_t destination{};
    std::uint64_t source{};
};

static_assert(sizeof(type_ref) == 4);
static_assert(sizeof(object_record) == 8);
static_assert(sizeof(member_record) == 12);
static_assert(sizeof(static_connection) == 16);

// The owner publishes these tables and their SHM segment as one generation.
// The caller supplies a generation-scoped, validated type or object handle.
struct graph_view {
    std::span<const index> identity_locations;
    std::span<const object_record> objects;
    std::span<const range> record_members;
    std::span<const member_record> members;
    std::span<const std::uint64_t> object_offsets;
    std::span<const static_connection> static_connections;
    std::span<const range> object_children;
    std::span<const index> children;
    std::span<const std::byte> shm;
    std::span<const named_type_record> named_types{};
    std::span<const derived_type_record> derived_types{};
    std::span<const range> record_bases{};
    std::span<const base_record> bases{};

    [[nodiscard]] const named_type_record& named(type_ref type) const noexcept {
        return named_at(identity_locations[type.payload()]);
    }

    [[nodiscard]] const named_type_record& named_at(index type_where) const noexcept {
        return named_types[type_where];
    }

    [[nodiscard]] const derived_type_record& derived(type_ref type) const noexcept {
        return derived_types[type.payload()];
    }

    [[nodiscard]] std::span<const base_record> bases_of(index record_slot) const noexcept {
        const auto entries=record_bases[record_slot];
        return bases.subspan(entries.begin,entries.count);
    }

    [[nodiscard]] index where(index who_slot) const noexcept {
        return who_slot < identity_locations.size() ? identity_locations[who_slot] : 0;
    }

    [[nodiscard]] type_ref object_type(index object_where) const noexcept {
        return objects[object_where].type;
    }

    [[nodiscard]] const member_record& member(index record_slot, index local) const noexcept {
        return members[std::size_t(record_members[record_slot].begin) + local];
    }

    [[nodiscard]] std::uint64_t object_offset(index object_where) const noexcept {
        return object_offsets[object_where];
    }

    [[nodiscard]] const static_connection& connection(index connection_where) const noexcept {
        return static_connections[connection_where];
    }

    [[nodiscard]] std::span<const index> children_of(index object_where) const noexcept {
        if (object_children.empty()) return {};
        const auto child_range = object_children[object_where];
        return children.subspan(child_range.begin, child_range.count);
    }

    [[nodiscard]] std::span<const std::byte> read(std::uint64_t offset, std::uint64_t size) const noexcept {
        assert(offset <= shm.size() && size <= shm.size() - offset);
        return shm.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(size));
    }
};

} // namespace se7::runtime
