#pragma once
#include <optional>
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include "flat_index.hpp"
#include "source_ref.hpp"
#include "identity_registry.hpp"
#include <stdexcept>
#include <limits>
#include <span>
#include <set>
#include <map>
#include <mutex>
#include <condition_variable>
#include <array>
#include <unordered_map>
#include <tuple>
#include "construction_value.hpp"
#include <compare>
#include <algorithm>
namespace se7 {
enum class type_kind { primitive, enumeration, structure, class_type, union_type, array, pointer, reference, void_type };
struct layout { uint64_t size{}; uint32_t alignment{}; };
struct member { id who{}, type{}; uint64_t offset{}; source_ref source{}; };
struct base_member { id type{}; uint64_t offset{}; };
struct init_write { uint64_t offset{}; std::vector<std::byte> bytes; };

struct type { id who{}; type_kind category{}; layout abi{}; bool complete{}; std::vector<member> members; source_ref source{}; id target{}; uint64_t count{}; std::vector<base_member> bases; std::vector<init_write> defaults; id underlying{}; uint8_t qualifiers{}; };
struct location { uint64_t offset{}, size{}; };
struct object { id who{}, type{}; bool defined{}; location storage{}; source_ref source{}; };
struct endpoint { id object{}; uint64_t offset{}; id type{}; id indirect{}; };
struct indirect_step { uint64_t offset{}; id type{}; };
struct default_binding { uint64_t offset{}; id slot{}; endpoint target{}; bool relative{}; source_ref source{}; endpoint destination{}; id destination_who{},target_who{}; };
struct construction_write { uint64_t offset{}; id type{}; endpoint target{}; bool relative{}; init_write value; bool copy{}; };
struct link { endpoint from, to; source_ref source{}; };
struct binding_warning { source_ref previous, winner; };
struct alias { id who{}, target{}; source_ref source{}; };
struct constant { id who{}, type{}; int64_t value{}; source_ref source{}; };
struct project_node { id who{}, parent{}; };
struct physical_file { id path{}; };
struct source_entry { id node{}, file{}, scope{}; };
using binding_destination = std::pair<id, uint64_t>;
using binding_order = std::pair<id, uint32_t>;
struct initialization_apply_result {
 static constexpr id invalid_slot=UINT32_MAX;
 id slot{invalid_slot};
 bool existed{};
 bool applied{};
};
struct object_initialization {
 endpoint target;
 cw::server::construction_value value;
};
struct destination_hash {
 size_t operator()(binding_destination key) const noexcept {
  return mix_key(key.first ^ mix_key(key.second));
 }
};
struct binding_state {
 std::vector<link> links;
 std::vector<binding_warning> binding_warnings;
 std::unordered_map<binding_destination,size_t,destination_hash> link_target_index;
 std::map<size_t,std::map<binding_order,link>> competing_bindings;
 std::vector<link> materialized;
 std::map<binding_destination,size_t> inactive;
 id link_at_target(id object,uint64_t offset) const {
  auto it=link_target_index.find({object,offset});
  return it==link_target_index.end() ? 0 : static_cast<id>(it->second+1);
 }
 bool erase_candidate(binding_destination key,binding_order order) {
  auto position=link_target_index.find(key);
  if (position==link_target_index.end()) return false;
  const auto slot=position->second;
  auto history=competing_bindings.find(slot);
  if (history!=competing_bindings.end()) {
   auto& candidates=history->second;
   if (!candidates.erase(order)) return false;
   links[slot]=candidates.rbegin()->second;
   if (candidates.size()==1) competing_bindings.erase(history);
   return true;
  }
  const auto source=links[slot].source;
  if (binding_order{source.source,source.offset}!=order) return false;
  inactive.emplace(key,slot);
  links[slot]={};
  link_target_index.erase(position);
  return true;
 }
};
struct graph : binding_state, identity_registry {
 std::vector<object_initialization> initializations;
 using initialization_map=std::map<std::tuple<id,uint64_t,id>,id>;
 std::array<initialization_map,64> initialization_index;

 std::vector<project_node> project_nodes{1};
 std::vector<physical_file> files{1};
 std::vector<source_entry> sources{1};
 flat_index<id,id> file_index, node_index;
 bool source_order_sealed{};
 std::vector<type> types{1}; std::vector<object> objects{1};
 std::vector<std::vector<indirect_step>> indirect_paths{1};
 std::vector<alias> aliases; std::vector<constant> constants;
 std::vector<link> pending_bindings;
 // WHO is dense; zero denotes an identity without a type/object record.
 struct where_index {
  std::vector<id> values{0};
  id get(id who) const {return who<values.size()?values[who]:0;}
  id at(id who) const {auto w=get(who);if(!w)throw std::out_of_range("WHERE");return w;}
  void emplace(id who,id where){if(who>=values.size())values.resize(size_t(who)+1);values[who]=where;}
 } type_where, object_where, member_where;
 flat_index<id,id> member_binding_rules;
 flat_index<id,member> indexed_members;
 flat_index<id,std::vector<default_binding>> default_bindings;
 flat_index<id,std::vector<construction_write>> construction_writes;
};
class shm_image {
 std::vector<std::byte> bytes;
public:
 location allocate(layout a) { if(!a.size || !a.alignment || (a.alignment&(a.alignment-1))) throw std::invalid_argument("layout"); uint64_t n=bytes.size(), mask=a.alignment-1; if(n>UINT64_MAX-mask) throw std::overflow_error("alignment"); auto start=(n+mask)&~mask; if(a.size>bytes.max_size() || start>bytes.max_size()-a.size) throw std::overflow_error("storage"); if(start+a.size>bytes.capacity()){SE7_COUNT(shm_growth,1);SE7_COUNT(shm_old_bytes,bytes.size());}bytes.resize(static_cast<size_t>(start+a.size)); return {start,a.size}; }
 void write(location l,uint64_t offset,std::span<const std::byte> value) { if(l.offset>bytes.size() || l.size>bytes.size()-l.offset || offset>l.size || value.size()>l.size-offset) throw std::out_of_range("write"); std::copy(value.begin(),value.end(),bytes.begin()+static_cast<size_t>(l.offset+offset)); }
 void copy(location dst,uint64_t off,location src,uint64_t from,uint64_t size) {
  auto valid=[&](location l,uint64_t o){return l.offset<=bytes.size() && l.size<=bytes.size()-l.offset && o<=l.size && size<=l.size-o;};
  if(!valid(dst,off)||!valid(src,from))throw std::out_of_range("copy");
  std::memmove(bytes.data()+dst.offset+off,bytes.data()+src.offset+from,static_cast<size_t>(size));
 }
 std::span<const std::byte> view() const { return bytes; }
};
class project_model {
 graph G; shm_image SHM;
 std::array<std::mutex,64> initialization_owners;
 std::mutex slot_allocator;
 std::condition_variable slot_available;
 bool slot_reserved{};
 inline static thread_local bool deciding_initialization=false;
 void require(id who,kind k) const { if(!who || who>=G.identities.size() || G.identities[who].category!=k) throw std::invalid_argument("WHO category"); }
public:
 const member* member_by_who(id who) const {
  const auto local=G.member_where.get(who);
  if(!local)return nullptr;
  const auto owner=G.type_where.at(G.identities.at(who).scope);
  return &G.types.at(owner).members.at(local-1);
 }
 void declare_member_binding(id destination,id target) {
  require(destination,kind::member);
  require(target,kind::member);
  G.member_binding_rules.insert_or_assign(destination,target);
 }
 void clear_member_binding(id destination) {
  if(auto rule=G.member_binding_rules.find(destination);rule!=G.member_binding_rules.end())rule->second=0;
 }
 id member_binding_target(id destination) const {
  const auto rule=G.member_binding_rules.find(destination);
  return rule==G.member_binding_rules.end()?0:rule->second;
 }
 void set_index_member(id w,member m) { if(checked_type(m.type).category!=type_kind::array)throw std::invalid_argument("index member must be an array"); G.indexed_members.emplace(w,m); }
 std::optional<member> index_member(id w) const { if(auto i=G.indexed_members.find(w);i!=G.indexed_members.end())return i->second; std::optional<member> result; for(auto b:checked_type(w).bases)if(auto m=index_member(b.type)){if(result)throw std::invalid_argument("ambiguous inherited index member");m->offset+=b.offset;result=*m;}return result; }
 const graph& semantic() const { return G; } const shm_image& physical() const { return SHM; }
 id who(id scope,std::string name,kind k) { return G.identify(scope,G.intern(std::move(name)),k); }

 id find_type(id scope,std::string_view name,bool parents=true) const { SE7_PHASE(identity);
  const auto key=G.find_name(name);
  if (!key) return none;
  for (;;) {
   const auto who=G.find(scope,key,kind::type);
   if (const auto where=G.type_where.get(who)) return where;
   const auto alias_who=G.find(scope,key,kind::alias);
   if (alias_who)
    for (const auto& alias:G.aliases)
     if (alias.who==alias_who) return alias.target;
   if (!scope || !parents) return none;
   scope=G.identities.at(scope).scope;
  }
 }

 std::optional<constant> find_constant(id scope,std::string_view name) const { SE7_PHASE(identity);
  const auto key=G.find_name(name);
  if (!key) return {};
  for (;;) {
   const auto who=G.find(scope,key,kind::constant);
   if (who)
    for (const auto& value:G.constants)
     if (value.who==who) return value;
   if (!scope) return {};
   scope=G.identities.at(scope).scope;
  }
 }
 // Project tree and source occurrences are registered in explicit project order.
 id add_project_node(id parent,std::string name) {
  if(G.source_order_sealed || parent>=G.project_nodes.size() || (!parent && G.project_nodes.size()!=1)) throw std::invalid_argument("project node");
  auto w=who(parent?G.project_nodes[parent].who:0,std::move(name),parent?kind::scope:kind::project);
  if(G.node_index.contains(w)) throw std::invalid_argument("duplicate project node");
  auto n=graph::next(G.project_nodes.size()); G.project_nodes.push_back({w,parent}); G.node_index.emplace(w,n); return n;
 }
 // Caller supplies canonical physical path; no filesystem access in G.
 id register_file(std::string path) {
  if(G.source_order_sealed || path.empty()) throw std::invalid_argument("physical file");
  auto key=G.intern(std::move(path)); if(auto i=G.file_index.find(key);i!=G.file_index.end()) return i->second;
  auto n=graph::next(G.files.size()); G.files.push_back({key}); G.file_index.emplace(key,n); return n;
 }
 id add_source(id node,id file,id scope) {
  if(G.source_order_sealed || !node || node>=G.project_nodes.size() || !file || file>=G.files.size() || !scope || scope>=G.identities.size()) throw std::invalid_argument("source occurrence");
  auto k=G.identities[scope].category; if(k!=kind::scope && k!=kind::project) throw std::invalid_argument("source scope");
  auto n=graph::next(G.sources.size()); G.sources.push_back({node,file,scope}); return n;
 }
 void seal_source_order() { if(G.project_nodes.size()==1) throw std::invalid_argument("missing project root"); G.source_order_sealed=true; }
 void validate_source(source_ref s) const {
  if(!s.source) { if(s.offset) throw std::invalid_argument("source offset"); return; }
  if(G.source_order_sealed && s.source>=G.sources.size()) throw std::invalid_argument("source ID");
 }
 id declare_type(id who,type_kind k,source_ref s={}) { validate_source(s); require(who,kind::type); if(auto existing=G.type_where.get(who)) { if(G.types[existing].category!=k) throw std::invalid_argument("type conflict"); return existing; } auto n=graph::next(G.types.size()); SE7_COUNT(type_growth,G.types.size()==G.types.capacity());G.types.push_back({who,k,{},false,{},s,0,0,{},{}}); G.type_where.emplace(who,n); return n; }
 void complete_type(id where,layout a,std::vector<member> members={}) { SE7_PHASE(abi); auto& t=G.types.at(where); if(!where || t.complete || !a.size || !a.alignment || (a.alignment&(a.alignment-1)) || a.size%a.alignment) throw std::invalid_argument("type completion"); for(auto& m:members) { validate_source(m.source); require(m.who,kind::member); auto& mt=G.types.at(m.type); if(!mt.complete || m.offset>a.size || mt.abi.size>a.size-m.offset || m.offset%mt.abi.alignment || a.alignment<mt.abi.alignment) throw std::invalid_argument("member layout"); } for(size_t i=0;i<members.size();++i) {const auto who=members[i].who;if(G.identities[who].scope!=t.who)throw std::invalid_argument("member identity");G.member_where.emplace(who,0);} for(size_t i=0;i<members.size();++i)G.member_where.values[members[i].who]=graph::next(i+1); t.abi=a; t.members=std::move(members); t.complete=true; }
 // Fixed target ABI: MSVC x64, ordinary non-polymorphic records.
 static uint64_t align_up(uint64_t n,uint32_t a) { if(n>UINT64_MAX-(a-1)) throw std::overflow_error("layout"); return (n+a-1)&~uint64_t(a-1); }
 // Search only the requested name; own declarations hide inherited names.
 struct member_match {std::optional<member> value; bool ambiguous{};};
 member_match find_member(id w,id name) const {
  const auto& t=checked_type(w);member_match result;
  for(const auto& m:t.members)if(G.identities[m.who].name==name){if(result.value)result.ambiguous=true;else result.value=m;}
  if(result.value)return result;
  for(auto b:t.bases){auto hit=find_member(b.type,name);if(hit.ambiguous)return hit;if(hit.value){if(result.value){result.ambiguous=true;return result;}hit.value->offset+=b.offset;result.value=hit.value;}}
  return result;
 }
 const type& checked_type(id w) const { if(!w || w>=G.types.size()) throw std::invalid_argument("type handle"); return G.types[w]; }
 id add_indirect_path(std::vector<indirect_step> steps) {auto i=graph::next(G.indirect_paths.size());G.indirect_paths.push_back(std::move(steps));return i;}
 id endpoint_type(endpoint e) const {return e.indirect?G.indirect_paths.at(e.indirect).back().type:e.type;}
 // Resolve a unique nonvirtual base subobject using the existing ABI layout.
 std::optional<uint64_t> base_offset(id actual,id wanted) const {
  unsigned count=0;uint64_t result=0;
  auto visit=[&](auto&& self,id t,uint64_t off)->void {if(count>1)return;if(t==wanted){++count;result=off;return;}for(auto b:checked_type(t).bases)self(self,b.type,off+b.offset);};
  visit(visit,actual,0);if(count==1)return result;return std::nullopt;
 }
 std::optional<endpoint> convert_binding_target(id slot,endpoint e) {
  auto actual=endpoint_type(e);if(binding_type_compatible(slot,actual))return e;
  const auto& a=checked_type(actual);auto wanted=checked_type(slot).target;
  auto off=base_offset(a.category==type_kind::reference?a.target:actual,wanted);if(!off)return std::nullopt;
  if(a.category==type_kind::reference){std::vector<indirect_step> steps;if(e.indirect)steps=G.indirect_paths.at(e.indirect);steps.push_back({*off,wanted});e.indirect=add_indirect_path(std::move(steps));}
  else if(e.indirect){auto steps=G.indirect_paths.at(e.indirect);steps.back().offset+=*off;steps.back().type=wanted;e.indirect=add_indirect_path(std::move(steps));}
  else {e.offset+=*off;e.type=wanted;}return e;
 }
 bool binding_type_compatible(id slot,id actual) const {
  const auto& t=checked_type(slot);const auto& a=checked_type(actual);
  if(t.category!=type_kind::pointer&&t.category!=type_kind::reference)return false;
  const auto target=a.category==type_kind::reference?a.target:actual;
  return t.target==target||(t.category==type_kind::pointer&&checked_type(t.target).category==type_kind::void_type&&checked_type(target).category!=type_kind::void_type);
 }
 layout ready(id w) const { const auto& t=checked_type(w); if(!t.complete) throw std::invalid_argument("incomplete ABI"); return t.abi; }
 id intrinsic(std::string name,layout abi) {
  const auto type=declare_type(who(0,std::move(name),kind::type),type_kind::primitive);
  if (!checked_type(type).complete) complete_type(type,abi);
  return type;
 }
 id derive(id target,type_kind category,uint64_t count=0) {
  const auto key=std::string("@derived:")+std::to_string(static_cast<unsigned>(category))+
                 ":"+std::to_string(target)+":"+std::to_string(count);
  const auto type=declare_type(who(0,key,kind::type),category);
  if (!checked_type(type).complete) {
   if (category==type_kind::array) complete_array(type,target,count);
   else complete_indirect(type,target);
  }
  return type;
 }
 id qualify(id target,uint8_t qualifiers) {
  if (!qualifiers) return target;
  const auto key="@qualified:"+std::to_string(target)+":"+std::to_string(qualifiers);
  return named_representation(who(0,key,kind::type),target,qualifiers);
 }
 void complete_indirect(id w,id target) { auto k=checked_type(w).category; if(k==type_kind::reference && checked_type(target).category==type_kind::void_type)throw std::invalid_argument("reference to void"); checked_type(target); if(k!=type_kind::pointer && k!=type_kind::reference) throw std::invalid_argument("indirect kind"); complete_type(w,{8,8}); G.types[w].target=target; }
 void complete_array(id w,id element,uint64_t count) { if(checked_type(w).category!=type_kind::array || !count) throw std::invalid_argument("array"); auto a=ready(element); if(count>UINT64_MAX/a.size) throw std::overflow_error("array"); complete_type(w,{a.size*count,a.alignment}); G.types[w].target=element; G.types[w].count=count; }
 void complete_enum(id w,id underlying) { if(checked_type(w).category!=type_kind::enumeration || checked_type(underlying).category!=type_kind::primitive) throw std::invalid_argument("enum"); complete_type(w,ready(underlying)); G.types[w].target=underlying; }
 // Scoped writer owns only layout state; member storage belongs to G.
 class record_writer {
  project_model& owner; id w; uint64_t size=0; uint32_t alignment=1; std::set<id> names; bool finished=false;
 public:
  record_writer(project_model& o,id where,const std::vector<id>& bases):owner(o),w(where) {
   owner.begin_record(w,bases,size,alignment);
  }
  record_writer(const record_writer&)=delete;
  ~record_writer(){if(!finished){auto& t=owner.G.types[w];for(const auto& member:t.members) owner.G.member_where.values[member.who]=0;t.members.clear();t.bases.clear();}}
  size_t count() const {return owner.G.types[w].members.size();}
  void append(member m){owner.append_record_member(w,m,size,alignment,names);}
  void finish(){auto& t=owner.G.types[w];t.abi={align_up(std::max<uint64_t>(size,1),alignment),alignment};t.complete=true;finished=true;}
 };
 private:
 void begin_record(id w,const std::vector<id>& bases,uint64_t& size,uint32_t& alignment) { SE7_PHASE(abi);
  const auto& t=checked_type(w); auto k=t.category; if(t.complete || (k!=type_kind::structure && k!=type_kind::class_type && k!=type_kind::union_type) || (k==type_kind::union_type && !bases.empty())) throw std::invalid_argument("record kind");
  std::vector<base_member> placed;
  // Scoped MSVC x64 ABI: nonvirtual nonempty bases, or one direct empty base.
  // Reject ambiguous empty-base placement rather than guessing MSVC offsets.
  auto empty_record=[&](auto&& self,id b)->bool {const auto& bt=checked_type(b);return bt.members.empty() && std::all_of(bt.bases.begin(),bt.bases.end(),[&](auto x){return self(self,x.type);});};
  auto has_empty_base=[&](auto&& self,id b)->bool {const auto& bt=checked_type(b);return std::any_of(bt.bases.begin(),bt.bases.end(),[&](auto x){return empty_record(empty_record,x.type)||self(self,x.type);});};
  std::set<id> base_ids;
  for(auto b:bases) {auto a=ready(b);const auto& bt=checked_type(b);
   if((bt.category!=type_kind::structure && bt.category!=type_kind::class_type)||!base_ids.insert(b).second)throw std::invalid_argument("base layout unsupported");
   bool empty=empty_record(empty_record,b);
   if((bases.size()!=1 && (empty || has_empty_base(has_empty_base,b))))throw std::invalid_argument("complex empty base layout unsupported");
   // Default MSVC x64 empty base placement permits overlapping member addresses.
   auto offset=align_up(size,a.alignment);placed.push_back({b,offset});alignment=std::max(alignment,a.alignment);
   if(!empty){if(a.size>UINT64_MAX-offset)throw std::overflow_error("base layout");size=offset+a.size;}
  }
  G.types[w].bases=std::move(placed);
 }
 void append_record_member(id w,member m,uint64_t& size,uint32_t& alignment,std::set<id>& names){SE7_PHASE(abi);
  const auto& t=checked_type(w);auto k=t.category;
validate_source(m.source); require(m.who,kind::member); if(G.identities[m.who].scope!=t.who || !names.insert(m.who).second) throw std::invalid_argument("member identity"); auto a=ready(m.type); alignment=std::max(alignment,a.alignment); if(k==type_kind::union_type) { m.offset=0; size=std::max(size,a.size); } else { m.offset=align_up(size,a.alignment); if(a.size>UINT64_MAX-m.offset) throw std::overflow_error("record"); size=m.offset+a.size; }
  SE7_COUNT(member_append,1);SE7_COUNT(member_growth,G.types[w].members.size()==G.types[w].members.capacity());G.member_where.emplace(m.who,0);G.types[w].members.push_back(m);G.member_where.values[m.who]=graph::next(G.types[w].members.size());
 }
 public:
 void complete_record(id w,std::vector<member> members,std::vector<id> bases={}) {
  record_writer writer(*this,w,bases);for(auto m:members)writer.append(m);writer.finish();
 }
 id representation(id w) const { while(checked_type(w).underlying) w=checked_type(w).underlying; return w; }
 id named_representation(id who,id target,uint8_t q=0,source_ref s={}) {
  const auto base=checked_type(target);
  if(base.category!=type_kind::primitive && base.category!=type_kind::pointer && base.category!=type_kind::void_type && !(q && base.complete && (base.category==type_kind::structure || base.category==type_kind::class_type || base.category==type_kind::union_type || base.category==type_kind::enumeration))) throw std::invalid_argument("unsupported nominal or qualified representation");
  auto w=declare_type(who,base.category,s); auto& t=G.types[w];
  if(t.underlying){if(t.underlying!=target||t.qualifiers!=q)throw std::invalid_argument("type representation conflict");return w;}
  if(t.complete||w==target)throw std::invalid_argument("type representation conflict");
  t.underlying=target;t.qualifiers=q;t.abi=base.abi;t.complete=base.complete;t.target=base.target;if(q){SE7_COUNT(qualified_member_copies,base.members.size());t.members=base.members;t.bases=base.bases;t.defaults=base.defaults;}return w;
 }
 void declare_constant(id who,id type,int64_t value,source_ref s={}) { validate_source(s); require(who,kind::constant); checked_type(type); for(const auto& c:G.constants)if(c.who==who)throw std::invalid_argument("duplicate constant"); G.constants.push_back({who,type,value,s}); }
 void declare_alias(id who,id target,source_ref s={}) { validate_source(s); require(who,kind::alias); checked_type(target); for(const auto& a:G.aliases) if(a.who==who) { if(a.target!=target) throw std::invalid_argument("alias conflict"); return; } G.aliases.push_back({who,target,s}); }
 id declare_object(id who,id type,source_ref s={}) { validate_source(s); require(who,kind::object); if(!type || type>=G.types.size() || G.types[type].category==type_kind::void_type) throw std::invalid_argument("object type"); if(auto existing=G.object_where.get(who)) { if(G.objects[existing].type!=type) throw std::invalid_argument("object conflict"); return existing; } auto n=graph::next(G.objects.size()); G.objects.push_back({who,type,false,{},s}); G.object_where.emplace(who,n); return n; }
 // Construction operations are ordered byte writes; later writes override earlier ones.
 void set_defaults(id w,std::vector<init_write> writes) {
  auto a=ready(w); auto& t=G.types[w];
  if(defaults_locked.contains(w)) throw std::invalid_argument("defaults already used");
  validate_writes(a,writes); t.defaults=std::move(writes);
 }
 void define_object(id where,std::span<const init_write> writes={},std::span<const default_binding> overrides={}) { SE7_PHASE(construction);
  SE7_COUNT(object_definitions,1);auto& o=G.objects.at(where); if(!where || o.defined) throw std::invalid_argument("object definition");
  auto a=ready(o.type); validate_writes(a,writes);
  // Collect only type dependencies, not a second semantic model.
  std::set<id> used; collect_types(o.type,used);
  defaults_locked.insert(used.begin(),used.end());
  o.storage=SHM.allocate(a);
  apply_defaults(o.type,o.storage,0);
  
  o.defined=true;
  for(auto b:overrides) if(!disconnected(b))bind({where,b.offset,b.slot},b.target,b.source);
  construct_defaults(where,o.type,0,overrides);
  for(const auto& w:writes) SHM.write(o.storage,w.offset,w.bytes);
 }
 bool is_character_array(id w) const {const auto& t=checked_type(w);if(t.category!=type_kind::array||!t.abi.size)return false;const auto& e=checked_type(representation(t.target));return e.category==type_kind::primitive&&e.abi.size==1&&G.strings.at(G.identities.at(e.who).name)=="char";}
 bool matches_direct_member(id owner,id who,endpoint physical) const {
  if (!who || who>=G.identities.size() || physical.object || physical.indirect ||
      G.identities[who].category!=kind::member ||
      G.identities[who].scope!=G.types.at(owner).who) return false;
  const auto* member=member_by_who(who);
  return member && member->offset==physical.offset && member->type==physical.type;
 }

 void validate_construction(id w,const std::vector<default_binding>& bindings,const std::vector<construction_write>& writes,
                            bool resolved_paths=false){
  SE7_COUNT(construction_validations,1);
  SE7_COUNT(binding_validations,bindings.size());
  SE7_COUNT(write_validations,writes.size());
  const auto fits=[&](id owner,uint64_t offset,id value) {
   const auto extent=ready(owner).size;
   return offset<=extent && ready(value).size<=extent-offset;
  };
  const auto check_source=[&](endpoint from,id relative_type) {
   if (!resolved_paths || from.indirect) {
    validate_target_endpoint(from,relative_type);
    return;
   }
   if (relative_type) {
    if (from.object || !fits(relative_type,from.offset,from.type))
     throw std::invalid_argument("relative endpoint");
   } else if (!from.object || from.object>=G.objects.size() ||
              !fits(G.objects[from.object].type,from.offset,from.type)) {
    throw std::invalid_argument("binding endpoint");
   }
  };
  for (const auto& b:bindings) {
   validate_source(b.source);
   if (!b.source.source) throw std::invalid_argument("binding source");
   if (b.destination.indirect) {
    validate_target_endpoint(b.destination,w);
    if (endpoint_type(b.destination)!=b.slot) throw std::invalid_argument("default indirect slot");
   } else if (!(resolved_paths ? fits(w,b.offset,b.slot) :
                matches_direct_member(w,b.destination_who,{0,b.offset,b.slot}) ||
                contains_endpoint(w,b.offset,b.slot))) {
    throw std::invalid_argument("default slot");
   }
   const auto category=checked_type(b.slot).category;
   if (category!=type_kind::reference && category!=type_kind::pointer)
    throw std::invalid_argument("binding slot");
   if (!disconnected(b)) {
    if (resolved_paths && !b.target.indirect && (b.relative || b.target.object)) {
     check_source(b.target,b.relative?w:0);
     if (!binding_type_compatible(b.slot,b.target.type)) throw std::invalid_argument("binding type");
    } else if (b.relative && matches_direct_member(w,b.target_who,b.target)) {
     if (!binding_type_compatible(b.slot,b.target.type))
      throw std::invalid_argument("binding type");
    } else {
     validate_binding_target(b.slot,b.target,b.relative?w:0);
    }
   }
  }
  for(const auto& op:writes){if((checked_type(op.type).category!=type_kind::primitive&&checked_type(op.type).category!=type_kind::enumeration&&(op.copy||!is_character_array(op.type)))||!(resolved_paths ? fits(w,op.offset,op.type) : contains_endpoint(w,op.offset,op.type)))throw std::invalid_argument("construction write must be scalar member");if(op.copy){if(op.target.type!=op.type)throw std::invalid_argument("construction copy type");check_source(op.target,op.relative?w:0);}else if(op.value.bytes.size()!=ready(op.type).size)throw std::invalid_argument("construction write size");}
 }
 class construction_writer {
  friend class header_parser;
  project_model& m; id w; bool started=false, committed=false, resolved_paths=false;
  // The parser has walked typed member/base/array paths for these operations.
  void use_resolved_paths() noexcept { resolved_paths=true; }
  void start(){if(started)return;m.G.default_bindings.emplace(w,std::vector<default_binding>{});started=true;m.G.construction_writes.emplace(w,std::vector<construction_write>{});}
 public:
  construction_writer(project_model& model,id owner):m(model),w(owner){m.ready(w);if(m.defaults_locked.contains(w)||m.G.default_bindings.contains(w)||m.G.construction_writes.contains(w))throw std::invalid_argument("duplicate or locked construction");}
  construction_writer(const construction_writer&)=delete;
  ~construction_writer(){if(started&&!committed){auto& b=m.G.default_bindings;auto i=b.find(w);if(i!=b.end())b.erase(i);auto& v=m.G.construction_writes;auto j=v.find(w);if(j!=v.end())v.erase(j);}}
  void binding(default_binding b,bool replace=false){start();auto& v=m.G.default_bindings.find(w)->second;if(replace&&!b.destination.indirect)std::erase_if(v,[&](const auto& old){return !old.destination.indirect&&old.offset==b.offset&&old.slot==b.slot;});v.push_back(std::move(b));}
  void write(construction_write op){start();m.G.construction_writes.find(w)->second.push_back(std::move(op));}
  void finish(bool fold=false){if(!started){committed=true;return;}auto& bindings=m.G.default_bindings.find(w)->second;auto& writes=m.G.construction_writes.find(w)->second;
   if(fold&&std::none_of(writes.begin(),writes.end(),[&](const auto& op){return op.copy||m.is_character_array(op.type);})){std::set<std::pair<uint64_t,id>> seen;size_t out=writes.size();for(size_t i=writes.size();i>0;--i){auto j=i-1;if(seen.emplace(writes[j].offset,writes[j].type).second){--out;if(out!=j)writes[out]=std::move(writes[j]);}}writes.erase(writes.begin(),writes.begin()+out);}
   m.validate_construction(w,bindings,writes,resolved_paths);committed=true;}
 };
 void set_default_construction(id w,std::vector<default_binding> bindings,std::vector<construction_write> writes={}) {
  ready(w); if(defaults_locked.contains(w)) throw std::invalid_argument("defaults already used");
  if(G.default_bindings.contains(w)||G.construction_writes.contains(w))throw std::invalid_argument("duplicate default construction");
  validate_construction(w,bindings,writes);
  G.default_bindings.emplace(w,std::move(bindings));G.construction_writes.emplace(w,std::move(writes));
 }
 bool default_reference_ready(id w,uint64_t off=0,std::span<const default_binding> overrides={}) const {
  return reference_ready(w,off,overrides,nullptr);
 }
private:
 bool disconnected(const default_binding& b) const {return !b.relative&&!b.target.object&&!b.target.offset&&!b.target.type&&checked_type(b.slot).category==type_kind::reference;}
 struct binding_scope { const std::vector<default_binding>* bindings; uint64_t base; const binding_scope* parent; };
 bool reference_ready(id w,uint64_t off,std::span<const default_binding> overrides,const binding_scope* parent) const {
  const auto& t=checked_type(w);
  if(t.category==type_kind::reference){
   if(std::any_of(overrides.begin(),overrides.end(),[&](const auto& b){return b.offset==off && b.slot==w;}))return true;
   for(auto p=parent;p;p=p->parent)if(off>=p->base && std::any_of(p->bindings->begin(),p->bindings->end(),[&](const auto& b){return b.offset==off-p->base && b.slot==w;}))return true;
   return false;
  }
  auto i=G.default_bindings.find(w); binding_scope local{i==G.default_bindings.end()?nullptr:&i->second,off,parent};
  auto chain=local.bindings?&local:parent;
  if(t.category==type_kind::array)for(uint64_t j=0;j<t.count;++j)if(!reference_ready(t.target,off+j*ready(t.target).size,overrides,chain))return false;
  for(auto b:t.bases)if(!reference_ready(b.type,off+b.offset,overrides,chain))return false;
  for(auto m:t.members)if(!reference_ready(m.type,off+m.offset,overrides,chain))return false;
  return true;
 }
 void construct_defaults(id obj,id w,uint64_t off,std::span<const default_binding> overrides,const binding_scope* parent=nullptr){
  const auto& t=checked_type(w);auto own=G.default_bindings.find(w);
  binding_scope local{own==G.default_bindings.end()?nullptr:&own->second,off,parent};
  auto child=local.bindings?&local:parent;
  if(t.category==type_kind::array)for(uint64_t i=0;i<t.count;++i)construct_defaults(obj,t.target,off+i*ready(t.target).size,overrides,child);
  for(auto b:t.bases)construct_defaults(obj,b.type,off+b.offset,overrides,child);
  if(t.category!=type_kind::union_type)for(auto m:t.members)construct_defaults(obj,m.type,off+m.offset,overrides,child);
  if(local.bindings)for(auto b:*local.bindings){
   if(!b.destination.indirect){const auto absolute=off+b.offset;
    bool shadowed=std::any_of(overrides.begin(),overrides.end(),[&](const auto& v){return !v.destination.indirect&&v.offset==absolute;});
    for(auto p=parent;!shadowed&&p;p=p->parent)if(absolute>=p->base)shadowed=std::any_of(p->bindings->begin(),p->bindings->end(),[&](const auto& v){return !v.destination.indirect&&v.offset==absolute-p->base;});
    if(shadowed)continue;
   }
   if(disconnected(b))continue;if(b.relative){b.target.object=obj;b.target.offset+=off;}if(b.destination.indirect){auto dst=b.destination;dst.object=obj;dst.offset+=off;bind(dst,b.target,b.source);}else bind({obj,off+b.offset,b.slot},b.target,b.source);
  }
  if(auto i=G.construction_writes.find(w);i!=G.construction_writes.end())for(const auto& op:i->second){endpoint dst{obj,off+op.offset,op.type};if((checked_type(op.type).category!=type_kind::primitive&&checked_type(op.type).category!=type_kind::enumeration&&(op.copy||!is_character_array(op.type))))throw std::invalid_argument("construction write must be scalar");
   if(!dst.object||!G.objects.at(dst.object).defined)throw std::invalid_argument("undefined construction write target");if(op.copy){auto src=op.target;if(op.relative){src.object=obj;src.offset+=off;}if(!src.object||!G.objects.at(src.object).defined||src.type!=dst.type)throw std::invalid_argument("invalid construction copy");SHM.copy(G.objects[dst.object].storage,dst.offset,G.objects[src.object].storage,src.offset,ready(src.type).size);}else initialize(dst.object,dst.offset,op.value.bytes);
  }
 }
 std::set<id> defaults_locked;
 static void validate_writes(layout a,std::span<const init_write> writes) {
  for(const auto& w:writes) if(w.offset>a.size || w.bytes.size()>a.size-w.offset) throw std::invalid_argument("initializer bounds");
 }
 void collect_types(id w,std::set<id>& used) const {
  SE7_COUNT(collect_calls,1);if(!used.insert(w).second) return;
  const auto& t=G.types[w];
  if(t.category==type_kind::array) collect_types(t.target,used);
  for(const auto& b:t.bases) collect_types(b.type,used);
  if(t.category!=type_kind::union_type) for(const auto& m:t.members) collect_types(m.type,used);
 }
 void apply_defaults(id w,location l,uint64_t offset) {
  const auto& t=G.types[w];
  if(t.category==type_kind::array) {
   auto stride=G.types[t.target].abi.size;
   for(uint64_t i=0;i<t.count;++i) apply_defaults(t.target,l,offset+i*stride);
  }
  for(const auto& b:t.bases) apply_defaults(b.type,l,offset+b.offset);
  if(t.category!=type_kind::union_type) for(const auto& m:t.members) apply_defaults(m.type,l,offset+m.offset);
  for(const auto& op:t.defaults) SHM.write(l,offset+op.offset,op.bytes);
 }
public:
 // Endpoints are checked against actual subobjects, not arbitrary byte offsets.
 bool contains_endpoint(id w,uint64_t offset,id wanted) const { SE7_COUNT(endpoint_checks,1);
  const auto& t=checked_type(w);
  if(offset==0 && w==wanted) return true;
  if(t.category==type_kind::array) { auto stride=ready(t.target).size; return offset<t.abi.size && contains_endpoint(t.target,offset%stride,wanted); }
  for(const auto& b:t.bases) if(offset>=b.offset && offset-b.offset<ready(b.type).size && contains_endpoint(b.type,offset-b.offset,wanted)) return true;
  // Non-union members have monotonically increasing, non-overlapping ABI ranges.
  // Bases can overlap empty subobjects and were checked separately above.
  if(t.category!=type_kind::union_type){
   size_t lo=0,hi=t.members.size();
   while(lo<hi){auto mid=lo+(hi-lo)/2;SE7_COUNT(endpoint_member_visits,1);if(t.members[mid].offset<=offset)lo=mid+1;else hi=mid;}
   if(lo){const auto& m=t.members[lo-1];SE7_COUNT(endpoint_member_visits,1);if(offset-m.offset<ready(m.type).size)return contains_endpoint(m.type,offset-m.offset,wanted);}
   return false;
  }
  for(const auto& m:t.members) {SE7_COUNT(endpoint_member_visits,1);if(offset>=m.offset && offset-m.offset<ready(m.type).size && contains_endpoint(m.type,offset-m.offset,wanted)) return true;}
  return false;
 }
private:
 void validate_target_endpoint(endpoint e,id relative_type=0) const {
  if(relative_type){if(e.object||!contains_endpoint(relative_type,e.offset,e.type))throw std::invalid_argument("relative endpoint");}
  else if(!e.object||e.object>=G.objects.size()||!contains_endpoint(G.objects[e.object].type,e.offset,e.type))throw std::invalid_argument("binding endpoint");
 }
 void validate_binding_target(id slot,endpoint to,id relative_type=0) const {
  const auto& t=checked_type(slot);
  if(!t.complete||(t.category!=type_kind::pointer&&t.category!=type_kind::reference))throw std::invalid_argument("binding slot");
  if(relative_type||to.object){validate_target_endpoint(to,relative_type);if(to.indirect){auto t=to.type;for(auto step:G.indirect_paths.at(to.indirect)){const auto& r=checked_type(t);if(r.category!=type_kind::reference||!contains_endpoint(r.target,step.offset,step.type))throw std::invalid_argument("indirect endpoint");t=step.type;}}if(!binding_type_compatible(slot,endpoint_type(to)))throw std::invalid_argument("binding type");}
  else if(t.category==type_kind::reference||to.offset||to.type)throw std::invalid_argument("null binding");
 }
public:
 void bind(endpoint from,endpoint to,source_ref source) {
  validate_source(source);if(!source.source)throw std::invalid_argument("binding source");
  validate_target_endpoint(from);validate_binding_target(endpoint_type(from),to);
  link candidate{from,to,source};
  if (from.indirect) {
   G.pending_bindings.push_back(candidate);
   return;
  }
  insert_binding(G,candidate);
 }
private:
 static void insert_binding(binding_state& state,const link& candidate) {
  const auto& from=candidate.from;
  const auto source=candidate.source;
  const binding_destination key{from.object,from.offset};
  const auto current=state.link_target_index.find(key);
  if (current==state.link_target_index.end()) {
   if (auto old=state.inactive.find(key);old!=state.inactive.end()) {
    state.link_target_index.emplace(key,old->second);
    state.links[old->second]=candidate;
    state.inactive.erase(old);
    return;
   }
   const auto slot=state.links.size();
   if (slot>=UINT32_MAX) throw std::overflow_error("link handle");
   state.links.push_back(candidate);
   try {
    state.link_target_index.emplace(key,slot);
   } catch (...) {
    state.links.pop_back();
    throw;
   }
   return;
  }
  const auto slot=current->second;
  auto& winner=state.links[slot];
  const binding_order order{source.source,source.offset};
  const binding_order winner_order{winner.source.source,winner.source.offset};
  if (order==winner_order) throw std::invalid_argument("duplicate binding order");
  auto history=state.competing_bindings.find(slot);
  if (history==state.competing_bindings.end()) {
   std::map<binding_order,link> candidates;
   candidates.emplace(winner_order,winner);
   candidates.emplace(order,candidate);
   state.competing_bindings.emplace(slot,std::move(candidates));
  } else if (!history->second.emplace(order,candidate).second) {
   throw std::invalid_argument("duplicate binding order");
  }
  if (winner_order<order) winner=candidate;
 }
public:
 // Remove a declaration by its original destination and source order.
 // resolve_bindings publishes the replacement and refreshes SHM.
 bool remove_binding(endpoint from,source_ref source) {
  if (from.indirect) {
   auto it=std::find_if(G.pending_bindings.begin(),G.pending_bindings.end(),[&](const link& item) {
    return item.from.object==from.object && item.from.offset==from.offset &&
           item.from.indirect==from.indirect && item.source.source==source.source &&
           item.source.offset==source.offset;
   });
   if (it==G.pending_bindings.end()) return false;
   G.pending_bindings.erase(it);
   return true;
  }
  for (const auto& item:G.materialized)
   if (item.from.object==from.object && item.from.offset==from.offset &&
       item.source.source==source.source && item.source.offset==source.offset) return false;
  return G.erase_candidate({from.object,from.offset},{source.source,source.offset});
 }
 // Encode relocatable offsets + 1, zero is null. Not a native pointer image.
 void resolve_bindings() {
  const auto validate_defined=[&](const link& l) {
   if(!G.objects[l.from.object].defined || (l.to.object && !G.objects[l.to.object].defined))
    throw std::invalid_argument("unresolved binding");
  };
  std::optional<binding_state> staged;
  if (!G.pending_bindings.empty() || !G.materialized.empty()) staged.emplace(G);
  auto& state=staged ? *staged : static_cast<binding_state&>(G);
  for (const auto& old:state.materialized)
   state.erase_candidate({old.from.object,old.from.offset},{old.source.source,old.source.offset});
  state.materialized.clear();
  for (const auto& l:state.links) if (l.from.object) validate_defined(l);
  for (const auto& l:G.pending_bindings) validate_defined(l);
  auto pending=G.pending_bindings;
  std::set<std::pair<id,uint64_t>> anchors;
  auto follow_anchor=[&](auto&& self,endpoint e,std::set<std::pair<id,uint64_t>>& seen)->endpoint {
   if(!e.object)return {};
   if(e.indirect){auto path=e.indirect;e.indirect=0;for(auto step:G.indirect_paths.at(path)){e=self(self,e,seen);if(!e.object)return {};e.offset+=step.offset;e.type=step.type;validate_target_endpoint(e);}}
   if(checked_type(e.type).category!=type_kind::reference)return e;
   auto key=std::pair{e.object,e.offset};anchors.insert(key);if(!seen.insert(key).second)throw std::invalid_argument("reference alias cycle");
   auto it=state.link_target_index.find(key);
   auto result=it==state.link_target_index.end()?endpoint{}:self(self,state.links[it->second].to,seen);seen.erase(key);return result;
  };
  for(auto& l:pending){auto e=l.from;auto path=e.indirect;e.indirect=0;std::set<std::pair<id,uint64_t>> seen;for(auto step:G.indirect_paths.at(path)){e=follow_anchor(follow_anchor,e,seen);if(!e.object)break;e.offset+=step.offset;e.type=step.type;validate_target_endpoint(e);}l.from=e;}
  for (const auto& candidate:pending) {
   if (!candidate.from.object) continue;
   if (anchors.contains({candidate.from.object,candidate.from.offset}))
    throw std::invalid_argument("indirect destination modifies traversal anchor");
   insert_binding(state,candidate);
   state.materialized.push_back(candidate);
  }

  std::vector<binding_warning> warnings;
  for (const auto& [slot,candidates]:state.competing_bindings) {
   const auto& winner=state.links[slot];
   for (auto candidate=candidates.begin(); candidate!=std::prev(candidates.end()); ++candidate)
    warnings.push_back({candidate->second.source,winner.source});
  }
  std::sort(warnings.begin(),warnings.end(),[](const auto& a,const auto& b) {
   return std::pair{binding_order{a.previous.source,a.previous.offset},binding_order{a.winner.source,a.winner.offset}}
        < std::pair{binding_order{b.previous.source,b.previous.offset},binding_order{b.winner.source,b.winner.offset}};
  });
  std::vector<std::pair<endpoint,uint64_t>> writes;
  for (const auto& [key,slot]:state.inactive) writes.push_back({{key.first,key.second},0});
  for(const auto& l:state.links) {
   if (!l.from.object) continue;
   std::set<std::pair<id,uint64_t>> seen;
   auto resolve=[&](auto&& self,endpoint e)->endpoint {
    if(!e.object)return {};
    auto follow=[&](endpoint r)->endpoint {auto key=std::pair{r.object,r.offset};if(!seen.insert(key).second)throw std::invalid_argument("reference alias cycle");auto it=state.link_target_index.find(key);auto result=it==state.link_target_index.end()?endpoint{}:self(self,state.links[it->second].to);seen.erase(key);return result;};
    if(e.indirect){auto path=e.indirect;e.indirect=0;for(auto step:G.indirect_paths.at(path)){e=follow(e);if(!e.object)return {};e.offset+=step.offset;e.type=step.type;validate_target_endpoint(e);}}
    if(checked_type(e.type).category==type_kind::reference)return follow(e);return e;
   };
   auto target=resolve(resolve,l.to);uint64_t value=target.object?G.objects[target.object].storage.offset+target.offset+1:0;
   writes.emplace_back(l.from,value);
  }
  for (const auto& [dst,value]:writes) {
   const auto storage=G.objects.at(dst.object).storage;
   if (dst.offset>storage.size || storage.size-dst.offset<8)
    throw std::invalid_argument("binding storage");
  }
  state.binding_warnings.swap(warnings);
  if (staged) static_cast<binding_state&>(G)=std::move(*staged);
  for (const auto& [dst,value]:writes) {
   std::byte bytes[8];
   for (unsigned i=0;i<8;++i) bytes[i]=static_cast<std::byte>((value>>(8*i))&255);
   SHM.write(G.objects[dst.object].storage,dst.offset,bytes);
  }
 }
 // A policy taking only existed can run before the dense slot is allocated.
 // Legacy policies observe the exact proposed slot, so fresh proposals are ordered.
 template<class Decision>
 initialization_apply_result apply_resolved_initialization(
     endpoint target, cw::server::construction_value value, Decision decide) {
  using cw::server::construction_kind;
  if (target.indirect || !valid_construction(value))
   throw std::invalid_argument("invalid initialization");
  validate_target_endpoint(target);
  const auto& object=G.objects.at(target.object);
  const auto& type=checked_type(target.type);
  const auto width=ready(target.type).size;
  const bool patch=value.kind==construction_kind::byte_patch;
  if (!object.defined || width>8 ||
      (type.category!=type_kind::primitive && type.category!=type_kind::enumeration &&
       !(patch && is_character_array(target.type))))
   throw std::invalid_argument("initialization target");
  switch (value.kind) {
   case construction_kind::zero:
   case construction_kind::signed_integer:
   case construction_kind::unsigned_integer:
   case construction_kind::real:
    break;
   case construction_kind::byte_patch:
    if (value.operand>>width) throw std::invalid_argument("patch extent");
    break;
   default:
    throw std::invalid_argument("initialization kind");
  }

  if (deciding_initialization) throw std::logic_error("recursive initialization policy");
  const auto shard=target.object%G.initialization_index.size();
  std::lock_guard owner(initialization_owners[shard]);
  auto& index=G.initialization_index[shard];
  const auto key=std::tuple{target.object,target.offset,target.type};
  auto found=index.find(key);
  const bool existed=found!=index.end();
  auto& records=G.initializations;
  graph::initialization_map prepared;
  if (!existed) prepared.emplace(key,0);
  struct policy_scope {
   policy_scope() { deciding_initialization=true; }
   ~policy_scope() { deciding_initialization=false; }
  };
  id slot=existed ? found->second : initialization_apply_result::invalid_slot;
  const auto rejected=initialization_apply_result{slot,existed,false};
  constexpr bool needs_slot=std::is_invocable_v<Decision&,id,bool>;
  if constexpr (!needs_slot) {
   policy_scope scope;
   if (!decide(existed)) return rejected;
  } else if (existed) {
   policy_scope scope;
   if (!decide(slot,true)) return rejected;
  }
  {
   std::unique_lock allocation(slot_allocator);
   if (!existed) {
    slot_available.wait(allocation,[&]{return !slot_reserved;});
    slot=graph::next(records.size());
    if (slot==initialization_apply_result::invalid_slot) throw std::overflow_error("initialization slot");
    if (records.size()==records.capacity()) records.reserve(std::max<size_t>(8,records.size()*2));
    if constexpr (needs_slot) {
     // Only an exact, fresh proposal needs a reservation. Existing slots
     // remain writable while the callback runs.
     slot_reserved=true;
     allocation.unlock();
     bool accepted;
     try {
      policy_scope scope;
      accepted=decide(slot,false);
     } catch (...) {
      allocation.lock();
      slot_reserved=false;
      slot_available.notify_all();
      throw;
     }
     allocation.lock();
     slot_reserved=false;
     slot_available.notify_all();
     if (!accepted) return rejected;
    }
    auto node=prepared.extract(prepared.begin());
    node.mapped()=slot;
    index.insert(std::move(node));
    records.push_back({target,value});
   } else {
    auto& stored=records[slot].value;
    if (patch && stored.kind!=construction_kind::byte_patch) {
     const auto mask=UINT64_MAX >> (8*(8-width));
     stored=cw::server::construction_value::constant(construction_kind::byte_patch,stored.bits() & mask);
     stored.operand=(1u<<width)-1;
    }
    stored=merge_byte_patch(stored,value);
   }
  }
  for (unsigned byte=0;byte<width;++byte) {
   if (patch && !(value.operand & (1u<<byte))) continue;
   const auto data=static_cast<std::byte>((value.bits()>>(8*byte)) & 255);
   SHM.write(object.storage,target.offset+byte,{&data,1});
  }
  return {slot,existed,true};
 }

 void initialize(id where,uint64_t offset,std::span<const std::byte> value) { auto& o=G.objects.at(where); if(!o.defined) throw std::invalid_argument("undefined object"); SHM.write(o.storage,offset,value); }
};
}
