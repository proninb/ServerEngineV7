#pragma once
// Immutable bytes, keyed by caller-canonicalized physical File ID.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <utility>
#include "../../model/flat_index.hpp"
#include <memory>
#include <stdexcept>
#include <string>
#include <limits>
namespace se7::source {
struct snapshot {
 uint32_t file;
 std::filesystem::path path;
 std::shared_ptr<const std::string> bytes;
};
class source_store {
 flat_index<uint32_t,snapshot> files;
 flat_index<std::filesystem::path,uint32_t> paths;
 bool sealed{};
public:
 const snapshot& load(uint32_t file,const std::filesystem::path& path) {
  if(!file || path.empty()) throw std::invalid_argument("invalid file identity");
  if(auto i=files.find(file);i!=files.end()) { if(i->second.path!=path) throw std::invalid_argument("file identity conflict"); return i->second; }
  if(sealed || paths.contains(path)) throw std::invalid_argument("source store registration");
  std::ifstream in(path,std::ios::binary|std::ios::ate); if(!in) throw std::runtime_error("source open failed");
  const auto end=in.tellg();
  if(end==std::streampos(-1)) throw std::runtime_error("source size failed");
  const auto size=static_cast<std::streamoff>(end);
  if(size<0 || static_cast<uint64_t>(size)>std::numeric_limits<uint32_t>::max() ||
     size>std::numeric_limits<std::streamsize>::max()) throw std::length_error("source exceeds offset range");
  std::string bytes(static_cast<size_t>(size),'\0');
  in.seekg(0);
  if(!in || (size && !in.read(bytes.data(),static_cast<std::streamsize>(size)))) throw std::runtime_error("source read failed");
  // Reject a file that grew after the initial size was captured.
  if(in.peek()!=std::char_traits<char>::eof() || in.bad()) throw std::runtime_error("source changed during read");
  auto data=std::make_shared<const std::string>(std::move(bytes));
  auto i=files.emplace(file,snapshot{file,path,std::move(data)}).first;
  try { paths.emplace(path,file); } catch(...) { files.erase(i); throw; }
  return i->second;
 }
 void seal() noexcept { sealed=true; }
 const snapshot& get(uint32_t file) const { return files.at(file); }
 size_t size() const noexcept { return files.size(); }
};
}
