/* V5 frontend-to-operation diagnostic boundary. No parser or V4 graph dependency. */
#pragma once
#include "diagnostic_builder.hpp"
#include "diagnostic_collection.hpp"
#include <stdexcept>
namespace cw::server {
enum class compiler_failure_kind : std::uint8_t {
    none, lexical, preprocessing, syntax, semantic, unsupported
};
[[nodiscard]] inline const diagnostic_descriptor& compiler_descriptor(compiler_failure_kind kind) {
    switch (kind) {
    case compiler_failure_kind::lexical: return diagnostics::project_lexical_error;
    case compiler_failure_kind::preprocessing: return diagnostics::project_preprocessing_error;
    case compiler_failure_kind::syntax:
    case compiler_failure_kind::semantic:
    case compiler_failure_kind::unsupported: return diagnostics::project_semantic_error;
    default: throw std::invalid_argument("Invalid compiler failure kind");
    }
}
// The operation owner supplies the immutable source snapshot and location.
// It decides whether warnings are emitted or suppressed on a failed PUBLISH.
inline void emit_compiler_failure(diagnostic_collection& sink, operation_id operation,
    compiler_failure_kind kind, diagnostic_location location, std::string_view detail) {
    sink.emit(diagnostic(compiler_descriptor(kind), operation)
        .location(std::move(location)).detail(detail).build());
}
}
