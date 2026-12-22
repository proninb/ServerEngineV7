#pragma once

#include "graph_view.hpp"

#include <cstdint>
#include <optional>

namespace se7::runtime {

enum class dynamic_step_kind : std::uint8_t { reference, array_index };

// constant_offset is the folded static suffix after this dynamic step.
// array_index reads an integer from index_offset in the current SHM image.
struct dynamic_step {
    dynamic_step_kind kind;
    std::uint64_t constant_offset{};
    std::uint64_t index_offset{};
    std::uint64_t stride{};
    std::uint64_t count{};
    std::int32_t origin{};
    std::uint8_t index_width{};
    bool signed_index{};
};

struct prepared_endpoint {
    std::uint64_t offset{};
    std::uint64_t size{};
    std::span<const dynamic_step> dynamic{};
};

namespace detail {

inline bool fits(std::span<const std::byte> shm,std::uint64_t offset,std::uint64_t size) noexcept {
    return offset<=shm.size() && size<=shm.size()-offset;
}

inline std::optional<std::uint64_t> read_uint(
    std::span<const std::byte> shm,std::uint64_t offset,unsigned width) noexcept {
    if (!(width==1 || width==2 || width==4 || width==8) || !fits(shm,offset,width))
        return std::nullopt;
    std::uint64_t bits=0;
    for (unsigned byte=0;byte<width;++byte)
        bits|=std::uint64_t(std::to_integer<unsigned>(shm[offset+byte]))<<(byte*8);
    return bits;
}

inline std::optional<std::uint64_t> array_position(
    const dynamic_step& step,std::uint64_t bits) noexcept {
    if (step.signed_index) {
        const auto sign=std::uint64_t{1}<<(step.index_width*8-1);
        const auto magnitude=static_cast<std::int64_t>(bits & (sign-1));
        const auto value=bits & sign ? magnitude-static_cast<std::int64_t>(sign-1)-1 : magnitude;
        std::uint64_t local;
        if (!array_offset(value,step.origin,step.count,local)) return std::nullopt;
        return local;
    }
    if (step.origin>=0) {
        if (bits<static_cast<std::uint64_t>(step.origin)) return std::nullopt;
        bits-=static_cast<std::uint64_t>(step.origin);
    } else {
        const auto shift=static_cast<std::uint64_t>(-std::int64_t(step.origin));
        if (bits>UINT64_MAX-shift) return std::nullopt;
        bits+=shift;
    }
    return bits<step.count ? std::optional<std::uint64_t>{bits} : std::nullopt;
}

} // namespace detail

inline std::optional<std::uint64_t> resolve_endpoint(
    const graph_view& graph,const prepared_endpoint& endpoint) noexcept {
    auto offset=endpoint.offset;
    for (const auto& step:endpoint.dynamic) {
        switch (step.kind) {
        case dynamic_step_kind::reference: {
            const auto value=detail::read_uint(graph.shm,offset,8);
            if (!value || !*value) return std::nullopt;
            offset=*value-1;
            break;
        }
        case dynamic_step_kind::array_index: {
            const auto value=detail::read_uint(graph.shm,step.index_offset,step.index_width);
            if (!value || !step.stride) return std::nullopt;
            const auto local=detail::array_position(step,*value);
            if (!local || *local>(UINT64_MAX-offset)/step.stride) return std::nullopt;
            offset+=*local*step.stride;
            break;
        }
        default:
            return std::nullopt;
        }
        if (step.constant_offset>UINT64_MAX-offset) return std::nullopt;
        offset+=step.constant_offset;
    }
    return detail::fits(graph.shm,offset,endpoint.size) ?
        std::optional<std::uint64_t>{offset} : std::nullopt;
}

using runtime_value=std::optional<std::span<const std::byte>>;

inline runtime_value getvar(const graph_view& graph,const prepared_endpoint& endpoint) noexcept {
    const auto offset=resolve_endpoint(graph,endpoint);
    if (!offset) return std::nullopt;
    return graph.shm.subspan(static_cast<std::size_t>(*offset),static_cast<std::size_t>(endpoint.size));
}

// Results are positional. An invalid endpoint does not discard other results.
inline bool getvars(const graph_view& graph,std::span<const prepared_endpoint> endpoints,
                    std::span<runtime_value> results) noexcept {
    if (endpoints.size()!=results.size()) return false;
    for (std::size_t i=0;i<endpoints.size();++i) results[i]=getvar(graph,endpoints[i]);
    return true;
}

} // namespace se7::runtime
