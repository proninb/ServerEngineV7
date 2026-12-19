#pragma once
#include "diagnostic.hpp"
#include <memory>
#include <vector>
#include <string_view>
namespace cw::server {
struct diagnostic_source_file {
 diagnostic_file_id id; std::filesystem::path path; std::shared_ptr<const std::string> text; std::vector<uint32_t> line_offsets;
};
class diagnostic_source_cache {
 std::vector<diagnostic_source_file> files;
public:
 diagnostic_file_id add(std::filesystem::path path,std::string text);
 diagnostic_file_id add_snapshot(std::filesystem::path path,std::shared_ptr<const std::string> text);
 const diagnostic_source_file* find(diagnostic_file_id id) const noexcept;
 std::string_view line_text(diagnostic_file_id id,uint32_t line) const noexcept;
 diagnostic_location locate(diagnostic_file_id id,size_t offset,size_t length=0) const;
 size_t same_line_range_length(const diagnostic_location& loc) const noexcept;
};
}
