#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <map>
#include <stdexcept>
#include <limits>
#include <span>
#include <algorithm>
namespace se7 {
using id = uint32_t;
constexpr id none = 0;
struct source_ref { id source{}; uint32_t offset{}; };
enum class kind { project, scope, type, object, member, alias, constant, template_definition };
struct identity { id scope; id name; kind category; auto operator<=>(const identity&) const = default; };
enum class type_kind { primitive, enumeration, structure, class_type, union_type, array, pointer, reference };
struct layout { uint64_t size{}; uint32_t alignment{}; };
struct member { id who{}, type{}; uint64_t offset{}; source_ref source{}; };
struct type { id who{}; type_kind category{}; layout abi{}; bool complete{}; std::vector<member> members; source_ref source{}; };
struct location { uint64_t offset{}, size{}; };
struct object { id who{}, type{}; bool defined{}; location storage{}; source_ref source{}; };
struct link { id from{}, to{}; uint64_t offset{}; source_ref source{}; };
struct alias { id who{}, target{}; source_ref source{}; };
struct constant { id who{}, type{}; int64_t value{}; source_ref source{}; };
struct graph {
 std::vector<std::string> strings{1}; std::map<std::string,id> string_index;
 std::vector<identity> identities{1}; std::map<identity,id> identity_index;
 std::vector<type> types{1}; std::vector<object> objects{1};
 std::vector<link> links; std::vector<alias> aliases; std::vector<constant> constants;
 std::map<id,id> type_where, object_where;
 id intern(std::string name) { if(auto i=string_index.find(name);i!=string_index.end()) return i->second; auto n=next(strings.size()); strings.push_back(name); string_index.emplace(std::move(name),n); return n; }
 id identify(id scope,id name,kind k) { if(scope>=identities.size() || !name || name>=strings.size()) throw std::invalid_argument("identity"); identity key{scope,name,k}; if(auto i=identity_index.find(key);i!=identity_index.end()) return i->second; auto n=next(identities.size()); identities.push_back(key); identity_index.emplace(key,n); return n; }
 static id next(size_t n) { if(n>std::numeric_limits<id>::max()) throw std::overflow_error("id"); return static_cast<id>(n); }
};
class shm_image {
 std::vector<std::byte> bytes;
public:
 location allocate(layout a) { if(!a.size || !a.alignment || (a.alignment&(a.alignment-1))) throw std::invalid_argument("layout"); uint64_t n=bytes.size(), mask=a.alignment-1; if(n>UINT64_MAX-mask) throw std::overflow_error("alignment"); auto start=(n+mask)&~mask; if(a.size>bytes.max_size() || start>bytes.max_size()-a.size) throw std::overflow_error("storage"); bytes.resize(static_cast<size_t>(start+a.size)); return {start,a.size}; }
 void write(location l,uint64_t offset,std::span<const std::byte> value) { if(l.offset>bytes.size() || l.size>bytes.size()-l.offset || offset>l.size || value.size()>l.size-offset) throw std::out_of_range("write"); std::copy(value.begin(),value.end(),bytes.begin()+static_cast<size_t>(l.offset+offset)); }
 std::span<const std::byte> view() const { return bytes; }
};
class project_model {
 graph G; shm_image SHM;
 void require(id who,kind k) const { if(!who || who>=G.identities.size() || G.identities[who].category!=k) throw std::invalid_argument("WHO category"); }
public:
 const graph& semantic() const { return G; } const shm_image& physical() const { return SHM; }
 id who(id scope,std::string name,kind k) { return G.identify(scope,G.intern(std::move(name)),k); }
 id declare_type(id who,type_kind k,source_ref s={}) { require(who,kind::type); if(auto i=G.type_where.find(who);i!=G.type_where.end()) { if(G.types[i->second].category!=k) throw std::invalid_argument("type conflict"); return i->second; } auto n=graph::next(G.types.size()); G.types.push_back({who,k,{},false,{},s}); G.type_where.emplace(who,n); return n; }
 void complete_type(id where,layout a,std::vector<member> members={}) { auto& t=G.types.at(where); if(!where || t.complete || !a.size || !a.alignment || (a.alignment&(a.alignment-1)) || a.size%a.alignment) throw std::invalid_argument("type completion"); for(auto& m:members) { require(m.who,kind::member); auto& mt=G.types.at(m.type); if(!mt.complete || m.offset>a.size || mt.abi.size>a.size-m.offset || m.offset%mt.abi.alignment || a.alignment<mt.abi.alignment) throw std::invalid_argument("member layout"); } t.abi=a; t.members=std::move(members); t.complete=true; }
 id declare_object(id who,id type,source_ref s={}) { require(who,kind::object); if(!type || type>=G.types.size()) throw std::invalid_argument("object type"); if(auto i=G.object_where.find(who);i!=G.object_where.end()) { if(G.objects[i->second].type!=type) throw std::invalid_argument("object conflict"); return i->second; } auto n=graph::next(G.objects.size()); G.objects.push_back({who,type,false,{},s}); G.object_where.emplace(who,n); return n; }
 void define_object(id where) { auto& o=G.objects.at(where); if(!where || o.defined || !G.types[o.type].complete) throw std::invalid_argument("object definition"); o.storage=SHM.allocate(G.types[o.type].abi); o.defined=true; }
 void initialize(id where,uint64_t offset,std::span<const std::byte> value) { auto& o=G.objects.at(where); if(!o.defined) throw std::invalid_argument("undefined object"); SHM.write(o.storage,offset,value); }
};
}
