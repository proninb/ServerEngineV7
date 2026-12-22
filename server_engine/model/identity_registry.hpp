#pragma once

#include "flat_index.hpp"

#include <compare>
#include <limits>

namespace se7 {

using id = uint32_t;
constexpr id none = 0;

enum class kind { project, scope, type, object, member, alias, constant, template_definition };
struct identity { id scope; id name; kind category; auto operator<=>(const identity&) const = default; };
struct identity_hash { size_t operator()(const identity& k) const {return mix_key(mix_key(k.scope)^mix_key(k.name+size_t(0x9e3779b9))^mix_key(static_cast<size_t>(k.category)));} };

struct identity_registry {
 std::vector<std::string> strings{1}; flat_index<std::string,id> string_index;
 std::vector<identity> identities{1}; flat_index<identity,id,identity_hash> identity_index;
 id intern(std::string name) { SE7_PHASE(identity); SE7_COUNT(intern_calls,1); if(auto i=string_index.find(name);i!=string_index.end()) return i->second; auto n=next(strings.size()); SE7_COUNT(intern_misses,1);SE7_COUNT(string_growth,strings.size()==strings.capacity());strings.push_back(name); string_index.emplace(std::move(name),n); return n; }
 id identify(id scope,id name,kind k) { SE7_PHASE(identity); SE7_COUNT(identity_calls,1); if(scope>=identities.size() || !name || name>=strings.size()) throw std::invalid_argument("identity"); identity key{scope,name,k}; if(auto i=identity_index.find(key);i!=identity_index.end()) return i->second; auto n=next(identities.size()); SE7_COUNT(identity_misses,1);SE7_COUNT(identity_growth,identities.size()==identities.capacity());identities.push_back(key); identity_index.emplace(key,n); return n; }
 static id next(size_t n) { if(n>std::numeric_limits<id>::max()) throw std::overflow_error("id"); return static_cast<id>(n); }
 id find(id scope,id name,kind category) const { SE7_PHASE(identity);
  const auto entry=identity_index.find({scope,name,category});
  return entry==identity_index.end() ? none : entry->second;
 }

 id find_name(std::string_view name) const { SE7_PHASE(identity);
  const auto entry=string_index.find(name);
  return entry==string_index.end() ? none : entry->second;
 }
};

} // namespace se7
