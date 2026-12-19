#pragma once
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <map>
#include <stdexcept>
#include <limits>
#include <span>
#include <set>
#include <compare>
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
struct base_member { id type{}; uint64_t offset{}; };
struct init_write { uint64_t offset{}; std::vector<std::byte> bytes; };
struct constructor_op { id member_who{}; uint32_t parameter{}; };
struct constructor_program { std::vector<id> parameters; std::vector<constructor_op> operations; };
struct type { id who{}; type_kind category{}; layout abi{}; bool complete{}; std::vector<member> members; source_ref source{}; id target{}; uint64_t count{}; std::vector<base_member> bases; std::vector<init_write> defaults; };
struct location { uint64_t offset{}, size{}; };
struct object { id who{}, type{}; bool defined{}; location storage{}; source_ref source{}; };
struct endpoint { id object{}; uint64_t offset{}; id type{}; };
struct default_binding { uint64_t offset{}; id slot{}; endpoint target{}; bool relative{}; source_ref source{}; };
struct construction_write { uint64_t offset{}; id type{}; endpoint target{}; bool relative{}; init_write value; bool copy{}; };
struct link { endpoint from, to; source_ref source{}; };
struct binding_warning { source_ref previous, winner; };
struct alias { id who{}, target{}; source_ref source{}; };
struct constant { id who{}, type{}; int64_t value{}; source_ref source{}; };
struct project_node { id who{}, parent{}; };
struct physical_file { id path{}; };
struct source_entry { id node{}, file{}, scope{}; };
struct graph {
 std::vector<project_node> project_nodes{1};
 std::vector<physical_file> files{1};
 std::vector<source_entry> sources{1};
 std::map<id,id> file_index, node_index;
 bool source_order_sealed{};
 std::vector<std::string> strings{1}; std::map<std::string,id> string_index;
 std::vector<identity> identities{1}; std::map<identity,id> identity_index;
 std::vector<type> types{1}; std::vector<object> objects{1};
 std::vector<link> links; std::vector<binding_warning> binding_warnings; std::vector<alias> aliases; std::vector<constant> constants;
 std::map<id,id> type_where, object_where;
 std::map<id,constructor_program> constructors;
 std::map<id,std::vector<default_binding>> default_bindings;
 std::map<id,std::vector<construction_write>> construction_writes;
 id intern(std::string name) { if(auto i=string_index.find(name);i!=string_index.end()) return i->second; auto n=next(strings.size()); strings.push_back(name); string_index.emplace(std::move(name),n); return n; }
 id identify(id scope,id name,kind k) { if(scope>=identities.size() || !name || name>=strings.size()) throw std::invalid_argument("identity"); identity key{scope,name,k}; if(auto i=identity_index.find(key);i!=identity_index.end()) return i->second; auto n=next(identities.size()); identities.push_back(key); identity_index.emplace(key,n); return n; }
 static id next(size_t n) { if(n>std::numeric_limits<id>::max()) throw std::overflow_error("id"); return static_cast<id>(n); }
};
class shm_image {
 std::vector<std::byte> bytes;
public:
 location allocate(layout a) { if(!a.size || !a.alignment || (a.alignment&(a.alignment-1))) throw std::invalid_argument("layout"); uint64_t n=bytes.size(), mask=a.alignment-1; if(n>UINT64_MAX-mask) throw std::overflow_error("alignment"); auto start=(n+mask)&~mask; if(a.size>bytes.max_size() || start>bytes.max_size()-a.size) throw std::overflow_error("storage"); bytes.resize(static_cast<size_t>(start+a.size)); return {start,a.size}; }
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
 void require(id who,kind k) const { if(!who || who>=G.identities.size() || G.identities[who].category!=k) throw std::invalid_argument("WHO category"); }
public:
 const graph& semantic() const { return G; } const shm_image& physical() const { return SHM; }
 id who(id scope,std::string name,kind k) { return G.identify(scope,G.intern(std::move(name)),k); }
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
 id declare_type(id who,type_kind k,source_ref s={}) { validate_source(s); require(who,kind::type); if(auto i=G.type_where.find(who);i!=G.type_where.end()) { if(G.types[i->second].category!=k) throw std::invalid_argument("type conflict"); return i->second; } auto n=graph::next(G.types.size()); G.types.push_back({who,k,{},false,{},s,0,0,{},{}}); G.type_where.emplace(who,n); return n; }
 void complete_type(id where,layout a,std::vector<member> members={}) { auto& t=G.types.at(where); if(!where || t.complete || !a.size || !a.alignment || (a.alignment&(a.alignment-1)) || a.size%a.alignment) throw std::invalid_argument("type completion"); for(auto& m:members) { validate_source(m.source); require(m.who,kind::member); auto& mt=G.types.at(m.type); if(!mt.complete || m.offset>a.size || mt.abi.size>a.size-m.offset || m.offset%mt.abi.alignment || a.alignment<mt.abi.alignment) throw std::invalid_argument("member layout"); } t.abi=a; t.members=std::move(members); t.complete=true; }
 // Fixed target ABI: MSVC x64, ordinary non-polymorphic records.
 static uint64_t align_up(uint64_t n,uint32_t a) { if(n>UINT64_MAX-(a-1)) throw std::overflow_error("layout"); return (n+a-1)&~uint64_t(a-1); }
 const type& checked_type(id w) const { if(!w || w>=G.types.size()) throw std::invalid_argument("type handle"); return G.types[w]; }
 layout ready(id w) const { const auto& t=checked_type(w); if(!t.complete) throw std::invalid_argument("incomplete ABI"); return t.abi; }
 void complete_indirect(id w,id target) { auto k=checked_type(w).category; checked_type(target); if(k!=type_kind::pointer && k!=type_kind::reference) throw std::invalid_argument("indirect kind"); complete_type(w,{8,8}); G.types[w].target=target; }
 void complete_array(id w,id element,uint64_t count) { if(checked_type(w).category!=type_kind::array || !count) throw std::invalid_argument("array"); auto a=ready(element); if(count>UINT64_MAX/a.size) throw std::overflow_error("array"); complete_type(w,{a.size*count,a.alignment}); G.types[w].target=element; G.types[w].count=count; }
 void complete_enum(id w,id underlying) { if(checked_type(w).category!=type_kind::enumeration || checked_type(underlying).category!=type_kind::primitive) throw std::invalid_argument("enum"); complete_type(w,ready(underlying)); G.types[w].target=underlying; }
 void complete_record(id w,std::vector<member> members,std::vector<id> bases={}) {
  const auto& t=checked_type(w); auto k=t.category; if(t.complete || (k!=type_kind::structure && k!=type_kind::class_type && k!=type_kind::union_type) || (k==type_kind::union_type && !bases.empty())) throw std::invalid_argument("record kind");
  uint64_t size=0; uint32_t alignment=1; std::set<id> names; std::vector<base_member> placed;
  // Only one nonempty, nonvirtual base is supported in this scoped ABI.
  if(bases.size()>1) throw std::invalid_argument("multiple bases unsupported");
  for(auto b:bases) { auto a=ready(b); const auto& bt=checked_type(b); if((bt.category!=type_kind::structure && bt.category!=type_kind::class_type) || bt.members.empty() || !bt.bases.empty() || members.empty()) throw std::invalid_argument("base layout unsupported"); placed.push_back({b,0}); size=a.size; alignment=a.alignment; }
  for(auto& m:members) { validate_source(m.source); require(m.who,kind::member); if(G.identities[m.who].scope!=t.who || !names.insert(m.who).second) throw std::invalid_argument("member identity"); auto a=ready(m.type); alignment=std::max(alignment,a.alignment); if(k==type_kind::union_type) { m.offset=0; size=std::max(size,a.size); } else { m.offset=align_up(size,a.alignment); if(a.size>UINT64_MAX-m.offset) throw std::overflow_error("record"); size=m.offset+a.size; } }
  complete_type(w,{align_up(std::max<uint64_t>(size,1),alignment),alignment},std::move(members)); G.types[w].bases=std::move(placed);
 }
 void set_constructor(id w,constructor_program program) {
  const auto& t=checked_type(w); if(!t.complete || G.constructors.contains(w) || defaults_locked.contains(w)) throw std::invalid_argument("constructor definition");
  std::set<id> used;
  for(auto op:program.operations){auto m=std::find_if(t.members.begin(),t.members.end(),[&](const member& v){return v.who==op.member_who;});if(m==t.members.end() || op.parameter>=program.parameters.size() || m->type!=program.parameters[op.parameter] || !used.insert(m->who).second)throw std::invalid_argument("constructor initializer");}
  for(auto m:t.members)if(checked_type(m.type).category==type_kind::reference&&!used.contains(m.who))throw std::invalid_argument("missing reference initializer");
  G.constructors.emplace(w,std::move(program));
 }
 void declare_alias(id who,id target,source_ref s={}) { validate_source(s); require(who,kind::alias); checked_type(target); for(const auto& a:G.aliases) if(a.who==who) { if(a.target!=target) throw std::invalid_argument("alias conflict"); return; } G.aliases.push_back({who,target,s}); }
 id declare_object(id who,id type,source_ref s={}) { validate_source(s); require(who,kind::object); if(!type || type>=G.types.size()) throw std::invalid_argument("object type"); if(auto i=G.object_where.find(who);i!=G.object_where.end()) { if(G.objects[i->second].type!=type) throw std::invalid_argument("object conflict"); return i->second; } auto n=graph::next(G.objects.size()); G.objects.push_back({who,type,false,{},s}); G.object_where.emplace(who,n); return n; }
 // Construction operations are ordered byte writes; later writes override earlier ones.
 void set_defaults(id w,std::vector<init_write> writes) {
  auto a=ready(w); auto& t=G.types[w];
  if(defaults_locked.contains(w)) throw std::invalid_argument("defaults already used");
  validate_writes(a,writes); t.defaults=std::move(writes);
 }
 void define_object(id where,std::span<const init_write> writes={},std::span<const default_binding> overrides={}) {
  auto& o=G.objects.at(where); if(!where || o.defined) throw std::invalid_argument("object definition");
  auto a=ready(o.type); validate_writes(a,writes);
  // Collect only type dependencies, not a second semantic model.
  std::set<id> used; collect_types(o.type,used);
  defaults_locked.insert(used.begin(),used.end());
  o.storage=SHM.allocate(a);
  apply_defaults(o.type,o.storage,0);
  for(const auto& w:writes) SHM.write(o.storage,w.offset,w.bytes);
  o.defined=true;
  for(auto b:overrides) bind({where,b.offset,b.slot},b.target,b.source);
  construct_defaults(where,o.type,0,overrides);
 }
 void set_default_construction(id w,std::vector<default_binding> bindings,std::vector<construction_write> writes={}) {
  ready(w); if(defaults_locked.contains(w)) throw std::invalid_argument("defaults already used");
  if(G.default_bindings.contains(w)||G.construction_writes.contains(w))throw std::invalid_argument("duplicate default construction");
  for(const auto& b:bindings){validate_source(b.source);if(!b.source.source)throw std::invalid_argument("binding source");if(!contains_endpoint(w,b.offset,b.slot))throw std::invalid_argument("default slot");validate_binding_target(b.slot,b.target,b.relative?w:0);}
  for(const auto& op:writes){if(checked_type(op.type).category!=type_kind::primitive||!contains_endpoint(w,op.offset,op.type))throw std::invalid_argument("construction write must be scalar member");if(op.copy){if(op.target.type!=op.type)throw std::invalid_argument("construction copy type");validate_target_endpoint(op.target,op.relative?w:0);}else if(op.value.bytes.size()!=ready(op.type).size)throw std::invalid_argument("construction write size");}
  G.default_bindings.emplace(w,std::move(bindings));G.construction_writes.emplace(w,std::move(writes));
 }
 bool default_reference_ready(id w,uint64_t off=0,std::span<const default_binding> overrides={}) const {
  return reference_ready(w,off,overrides,nullptr);
 }
private:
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
 void construct_defaults(id obj,id w,uint64_t off,std::span<const default_binding> overrides){
  const auto& t=checked_type(w);if(t.category==type_kind::array)for(uint64_t i=0;i<t.count;++i)construct_defaults(obj,t.target,off+i*ready(t.target).size,overrides);
  for(auto b:t.bases)construct_defaults(obj,b.type,off+b.offset,overrides);
  if(t.category!=type_kind::union_type)for(auto m:t.members)construct_defaults(obj,m.type,off+m.offset,overrides);
  if(auto i=G.default_bindings.find(w);i!=G.default_bindings.end())for(auto b:i->second){if(std::any_of(overrides.begin(),overrides.end(),[&](auto v){return v.offset==off+b.offset;}))continue;if(b.relative){b.target.object=obj;b.target.offset+=off;}bind({obj,off+b.offset,b.slot},b.target,b.source);}
  if(auto i=G.construction_writes.find(w);i!=G.construction_writes.end())for(const auto& op:i->second){endpoint dst{obj,off+op.offset,op.type};if(checked_type(op.type).category!=type_kind::primitive)throw std::invalid_argument("construction write must be scalar");
   if(!dst.object||!G.objects.at(dst.object).defined)throw std::invalid_argument("undefined construction write target");if(op.copy){auto src=op.target;if(op.relative){src.object=obj;src.offset+=off;}if(!src.object||!G.objects.at(src.object).defined||src.type!=dst.type)throw std::invalid_argument("invalid construction copy");SHM.copy(G.objects[dst.object].storage,dst.offset,G.objects[src.object].storage,src.offset,ready(src.type).size);}else initialize(dst.object,dst.offset,op.value.bytes);
  }
 }
 std::set<id> defaults_locked;
 static void validate_writes(layout a,std::span<const init_write> writes) {
  for(const auto& w:writes) if(w.offset>a.size || w.bytes.size()>a.size-w.offset) throw std::invalid_argument("initializer bounds");
 }
 void collect_types(id w,std::set<id>& used) const {
  if(!used.insert(w).second) return;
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
 bool contains_endpoint(id w,uint64_t offset,id wanted) const {
  const auto& t=checked_type(w);
  if(offset==0 && w==wanted) return true;
  if(t.category==type_kind::array) { auto stride=ready(t.target).size; return offset<t.abi.size && contains_endpoint(t.target,offset%stride,wanted); }
  for(const auto& b:t.bases) if(offset>=b.offset && offset-b.offset<ready(b.type).size && contains_endpoint(b.type,offset-b.offset,wanted)) return true;
  for(const auto& m:t.members) if(offset>=m.offset && offset-m.offset<ready(m.type).size && contains_endpoint(m.type,offset-m.offset,wanted)) return true;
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
  if(relative_type||to.object){validate_target_endpoint(to,relative_type);if(t.target!=to.type)throw std::invalid_argument("binding type");}
  else if(t.category==type_kind::reference||to.offset||to.type)throw std::invalid_argument("null binding");
 }
public:
 void bind(endpoint from,endpoint to,source_ref source) {
  validate_source(source);if(!source.source)throw std::invalid_argument("binding source");
  validate_target_endpoint(from);validate_binding_target(from.type,to);
  for(auto& l:G.links) if(l.from.object==from.object && l.from.offset==from.offset) {
   auto a=std::pair{l.source.source,l.source.offset}, b=std::pair{source.source,source.offset};
   if(a==b) throw std::invalid_argument("duplicate binding order");
   G.binding_warnings.push_back(a<b?binding_warning{l.source,source}:binding_warning{source,l.source});
   if(a<b) l={from,to,source}; return;
  }
  G.links.push_back({from,to,source});
 }
 // Encode relocatable offsets + 1, zero is null. Not a native pointer image.
 void resolve_bindings() {
  for(const auto& l:G.links) if(!G.objects[l.from.object].defined || (l.to.object && !G.objects[l.to.object].defined)) throw std::invalid_argument("unresolved binding");
  for(const auto& l:G.links) {
   uint64_t value=l.to.object?G.objects[l.to.object].storage.offset+l.to.offset+1:0;
   std::byte bytes[8]; for(unsigned i=0;i<8;++i) bytes[i]=static_cast<std::byte>((value>>(8*i))&255);
   SHM.write(G.objects[l.from.object].storage,l.from.offset,bytes);
  }
 }
 void initialize(id where,uint64_t offset,std::span<const std::byte> value) { auto& o=G.objects.at(where); if(!o.defined) throw std::invalid_argument("undefined object"); SHM.write(o.storage,offset,value); }
};
}
