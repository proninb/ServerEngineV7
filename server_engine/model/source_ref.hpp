#pragma once

#include <cstdint>

namespace se7 {

struct source_ref {
    std::uint32_t source{};
    std::uint32_t offset{};
};

static_assert(sizeof(source_ref)==8);

}
