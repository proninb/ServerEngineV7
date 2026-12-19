#pragma once
// Scoped direct declaration parser; a failed compilation must discard its model.
#include "../model/model.hpp"
#include <charconv>
#include <cmath>
#include <bit>
#include <array>
#include <limits>
#include <optional>
#include "../source/source_context.hpp"
#include "../diagnostics/compiler_diagnostics.hpp"
namespace se7 {
class header_parser {
 project_model& model;
 source::compilation_context& input;
 const source::source_store& store;
 cw::server::diagnostic_collection& diagnostics;
 cw::server::operation_id operation;
 source::source_element current, last;
 using failure=cw::server::compiler_failure_kind;
 struct parse_error:std::runtime_error { failure category; parse_error(failure k,const char* s):std::runtime_error(s),category(k){} };
 [[noreturn]] static void fail(const char* s,failure k=failure::syntax){throw parse_error(k,s);}
 void advance(){if(current.file)last=current;current=input.next();}
 bool take(std::string_view s){if(current.text!=s)return false;advance();return true;}
 void expect(std::string_view s){if(!take(s))fail("unexpected declaration element");}
 static bool reserved(std::string_view s){return s=="struct"||s=="class"||s=="union"||s=="int"||s=="float"||s=="double"||s=="char"||s=="bool"||s=="short"||s=="long"||s=="signed"||s=="unsigned"||s=="void"||s=="const"||s=="volatile"||s=="static"||s=="public"||s=="private"||s=="protected"||s=="template"||s=="using"||s=="typedef"||s=="enum"||s=="virtual"||s=="auto"||s=="return"||s=="namespace";}
 std::string name(){if(current.kind!=source::token_kind::identifier||reserved(current.text))fail("expected identifier");std::string n(current.text);advance();return n;}
 source_ref provenance() const {return {current.source,current.offset};}
 id lookup(id scope,const std::string& n,bool parents=true) const {
  const auto& g=model.semantic();auto str=g.string_index.find(n);if(str==g.string_index.end())return 0;
  for(;;){auto i=g.identity_index.find({scope,str->second,kind::type});if(i!=g.identity_index.end()){auto w=g.type_where.find(i->second);if(w!=g.type_where.end())return w->second;}
   auto a=g.identity_index.find({scope,str->second,kind::alias});if(a!=g.identity_index.end())for(const auto& v:g.aliases)if(v.who==a->second)return v.target;
   if(!scope||!parents)break;
   scope=g.identities.at(scope).scope;}return 0;
 }
 id derived(id target,type_kind k,uint64_t count=0){
  auto key=std::string("@derived:")+std::to_string(static_cast<unsigned>(k))+":"+std::to_string(target)+":"+std::to_string(count);
  auto w=model.declare_type(model.who(0,key,kind::type),k);
  if(!model.checked_type(w).complete){if(k==type_kind::array)model.complete_array(w,target,count);else model.complete_indirect(w,target);}return w;
 }
 id prefix(id t){while(take("*")){if(model.checked_type(t).category==type_kind::reference)fail("pointer to reference",failure::semantic);t=derived(t,type_kind::pointer);}if(take("&")){if(model.checked_type(t).category==type_kind::reference)fail("reference to reference",failure::semantic);t=derived(t,type_kind::reference);}return t;}
 id suffix(id t){std::vector<uint64_t> bounds;while(take("[")){uint64_t n=0;if(current.kind!=source::token_kind::number)fail("expected decimal array bound");for(char c:current.text){if(c<'0'||c>'9'||n>(UINT64_MAX-static_cast<unsigned>(c-'0'))/10)fail("invalid array bound");n=n*10+static_cast<unsigned>(c-'0');}if(!n)fail("zero array bound",failure::semantic);advance();expect("]");bounds.push_back(n);}if(!bounds.empty()&&model.checked_type(t).category==type_kind::reference)fail("array of references",failure::semantic);for(auto i=bounds.rbegin();i!=bounds.rend();++i)t=derived(t,type_kind::array,*i);return t;}
 void alias_decl(id scope){auto p=provenance();bool using_form=take("using");if(!using_form)expect("typedef");std::string n;id t;if(using_form){n=name();expect("=");t=suffix(prefix(field_type(scope)));}else{t=prefix(field_type(scope));n=name();t=suffix(t);}expect(";");const auto& g=model.semantic();auto str=g.string_index.find(n);if(str!=g.string_index.end()&&g.identity_index.contains({scope,str->second,kind::type}))fail("alias conflicts with type",failure::semantic);model.declare_alias(model.who(scope,n,kind::alias),t,p);}
 id primitive(const std::string& n,layout a){auto w=model.declare_type(model.who(0,n,kind::type),type_kind::primitive);if(!model.checked_type(w).complete)model.complete_type(w,a);return w;}
 id field_type(id scope){
  auto n=std::string(current.text);
  if(n=="unsigned"||n=="signed"){advance();auto sign=n; if(current.text=="char"||current.text=="short"||current.text=="long"||current.text=="int"){n=std::string(current.text);advance();}else n="int";if(n=="long"&&take("long"))n="long long";if(n=="short"||n=="long"||n=="long long")take("int");auto size=n=="char"?1u:n=="short"?2u:n=="long long"?8u:4u;return primitive(sign=="signed"&&n!="char"?n:sign+" "+n,{size,size});}
  if(n=="bool"||n=="char"||n=="short"||n=="int"||n=="long"||n=="float"||n=="double"){advance();if(n=="long"&&take("long"))n="long long";if(n=="short"||n=="long"||n=="long long")take("int");auto size=n=="bool"||n=="char"?1u:n=="short"?2u:n=="double"||n=="long long"?8u:4u;return primitive(n,{size,size});}
  n=name();auto w=lookup(scope,n);if(!w)fail("unknown member type",failure::semantic);while(take("::")){w=lookup(model.checked_type(w).who,name(),false);if(!w)fail("unknown qualified type",failure::semantic);}return w;
 }
 template<class T> static init_write bytes(uint64_t off,T value){auto a=std::bit_cast<std::array<std::byte,sizeof(T)>>(value);return {off,{a.begin(),a.end()}};}
 init_write scalar(id w,uint64_t off){
  const auto& t=model.checked_type(w);if(t.category!=type_kind::primitive)fail("unsupported scalar initializer",failure::unsupported);
  const auto& g=model.semantic();auto n=g.strings.at(g.identities.at(t.who).name);
  bool neg=take("-");if(!neg)take("+");
  if(n=="bool"){if(neg)fail("invalid bool initializer");if(take("true"))return bytes(off,uint8_t{1});if(take("false"))return bytes(off,uint8_t{0});}
  if(current.kind!=source::token_kind::number)fail("expected numeric literal");
  std::string v(current.text);advance();
  if(n=="float"||n=="double"){
   if(!v.empty()&&(v.back()=='f'||v.back()=='F'))v.pop_back();
   if(neg)v.insert(v.begin(),'-');
   double x{};auto r=std::from_chars(v.data(),v.data()+v.size(),x);if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!std::isfinite(x))fail("invalid floating initializer",failure::semantic);
   if(n=="float"){if(std::abs(x)>std::numeric_limits<float>::max())fail("float overflow",failure::semantic);return bytes(off,static_cast<float>(x));}return bytes(off,x);
  }
  uint64_t x{};auto r=std::from_chars(v.data(),v.data()+v.size(),x);if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size())fail("unsupported integer literal",failure::unsupported);
  if(n=="bool"){if(neg||x>1)fail("bool initializer out of range",failure::semantic);return bytes(off,static_cast<uint8_t>(x));}
  auto bits=t.abi.size*8;bool u=n.starts_with("unsigned");uint64_t max=u?(bits==64?UINT64_MAX:(uint64_t{1}<<bits)-1):((uint64_t{1}<<(bits-1))-1);
  if((neg&&u)||x>max+static_cast<uint64_t>(neg&&!u))fail("integer initializer out of range",failure::semantic);
  if(neg)x=uint64_t{0}-x;
  switch(t.abi.size){case 1:return bytes(off,static_cast<uint8_t>(x));case 2:return bytes(off,static_cast<uint16_t>(x));case 4:return bytes(off,static_cast<uint32_t>(x));case 8:return bytes(off,x);default:fail("unsupported scalar size");}
 }
 void initializer(id w,uint64_t off,std::vector<init_write>& writes){
  const auto& t=model.checked_type(w);if(!t.complete)fail("incomplete initializer type",failure::semantic);
  if(t.category==type_kind::primitive){bool brace=take("{");if(brace&&take("}")){writes.push_back({off,std::vector<std::byte>(static_cast<size_t>(t.abi.size))});return;}writes.push_back(scalar(w,off));if(brace)expect("}");return;}
  if(t.category==type_kind::pointer){bool brace=take("{");if(!take("nullptr"))fail("only nullptr pointer initializer supported",failure::unsupported);if(brace)expect("}");writes.push_back(bytes(off,uint64_t{0}));return;}
  if(t.category==type_kind::reference||t.category==type_kind::union_type||t.category==type_kind::class_type)fail("unsupported aggregate initializer",failure::unsupported);
  expect("{");if(take("}"))return;
  uint64_t i=0;auto count=t.category==type_kind::array?t.count:static_cast<uint64_t>(t.bases.size()+t.members.size());
  do{if(i>=count)fail("too many initializers",failure::semantic);if(t.category==type_kind::array)initializer(t.target,off+i*model.checked_type(t.target).abi.size,writes);else if(i<t.bases.size())initializer(t.bases[static_cast<size_t>(i)].type,off+t.bases[static_cast<size_t>(i)].offset,writes);else{const auto& m=t.members[static_cast<size_t>(i-t.bases.size())];initializer(m.type,off+m.offset,writes);}++i;if(take("}"))return;expect(",");if(take("}"))return;}while(true);
 }
 bool requires_reference(id w) const {const auto& t=model.checked_type(w);if(t.category==type_kind::reference)return true;if(t.category==type_kind::array)return requires_reference(t.target);for(auto b:t.bases)if(requires_reference(b.type))return true;for(auto m:t.members)if(requires_reference(m.type))return true;return false;}
 endpoint binding_argument(id scope,id slot){
  const auto& t=model.checked_type(slot);if(t.category==type_kind::pointer){if(take("nullptr"))return {};expect("&");}else if(t.category!=type_kind::reference)fail("unsupported binding argument",failure::unsupported);
  auto n=name();const auto& g=model.semantic();auto str=g.string_index.find(n);if(str==g.string_index.end())fail("unknown binding object",failure::semantic);
  for(;;){auto i=g.identity_index.find({scope,str->second,kind::object});if(i!=g.identity_index.end()){auto w=g.object_where.at(i->second);auto target=g.objects.at(w).type;if(target!=t.target)fail("binding type mismatch",failure::semantic);return {w,0,target};}if(!scope)break;scope=g.identities.at(scope).scope;}fail("unknown binding object",failure::semantic);
 }
 struct pending_binding {size_t member; std::string target; source_ref source;};
 struct pending_write {size_t member; std::string target; init_write value; bool copy;};
 std::string binding_name(id slot){if(model.checked_type(slot).category==type_kind::pointer){if(take("nullptr"))return {};expect("&");}return name();}
 endpoint named_target(id scope,const std::string& n,id wanted,const std::vector<member>& members,bool& relative){relative=false;if(n.empty())return {};const auto& g=model.semantic();for(auto m:members)if(g.strings.at(g.identities.at(m.who).name)==n){if(m.type!=wanted)fail("binding target type",failure::semantic);relative=true;return {0,m.offset,m.type};}auto str=g.string_index.find(n);if(str!=g.string_index.end())for(;;){auto i=g.identity_index.find({scope,str->second,kind::object});if(i!=g.identity_index.end()){auto w=g.object_where.at(i->second);if(g.objects[w].type!=wanted)fail("binding target type",failure::semantic);return {w,0,wanted};}if(!scope)break;scope=g.identities.at(scope).scope;}fail("unknown construction target",failure::semantic);}
 void default_constructor(const std::vector<member>& members,std::vector<std::pair<size_t,init_write>>& defaults,std::vector<pending_binding>& bindings,std::vector<pending_write>& body){
  auto member_index=[&](const std::string& n){const auto& g=model.semantic();for(size_t i=0;i<members.size();++i)if(g.strings.at(g.identities.at(members[i].who).name)==n)return i;fail("unknown constructor member",failure::semantic);};
  std::set<size_t> seen;if(take(":")){do{auto p=provenance();auto i=member_index(name());if(!seen.insert(i).second)fail("duplicate initializer",failure::semantic);auto t=members[i].type;auto k=model.checked_type(t).category;expect("(");if(k==type_kind::reference||k==type_kind::pointer){std::erase_if(bindings,[&](auto b){return b.member==i;});bindings.push_back({i,binding_name(t),p});}else{std::erase_if(defaults,[&](auto& v){return v.first==i;});defaults.emplace_back(i,scalar(t,0));}expect(")");}while(take(","));}
  // Track explicit body assignments once per type, before any folding.
  std::map<size_t,cw::server::diagnostic_location> previous;
  expect("{");while(!take("}")){auto at=current;auto p=provenance();auto i=member_index(name());expect("=");auto t=members[i].type;auto k=model.checked_type(t).category;
   auto warn_override=[&]{
    cw::server::diagnostic_location loc{};loc.source=at.source;loc.offset=at.offset;loc.length=at.length;
    if(at.file){const auto& snap=store.get(at.file);auto f=diagnostics.add_snapshot(snap.path,snap.bytes);loc=diagnostics.locate(f,at.offset,at.length);loc.source=at.source;}
    auto old=previous.find(i);
    if(old!=previous.end())diagnostics.emit(cw::server::diagnostic(cw::server::diagnostics::project_duplicate_initialization,operation).location(old->second).related(loc,"Overriding assignment").build());
    previous.insert_or_assign(i,std::move(loc));
   };
   if(k==type_kind::pointer||k==type_kind::reference){auto target=binding_name(t);std::erase_if(bindings,[&](auto b){return b.member==i;});bindings.push_back({i,std::move(target),p});expect(";");warn_override();continue;}if(k!=type_kind::primitive)fail("non-scalar constructor assignment",failure::unsupported);if(current.kind==source::token_kind::identifier&&current.text!="true"&&current.text!="false")body.push_back({i,name(),{},true});else body.push_back({i,{},scalar(t,0),false});expect(";");warn_override();}
 }
 constructor_program constructor_decl(id scope,const std::vector<member>& members){
  constructor_program program;std::vector<std::string> names;if(!take(")")){do{auto t=prefix(field_type(scope));auto n=name();if(std::find(names.begin(),names.end(),n)!=names.end())fail("duplicate constructor parameter",failure::semantic);names.push_back(n);program.parameters.push_back(t);}while(take(","));expect(")");}
  if(take(":")){do{auto n=name();auto m=std::find_if(members.begin(),members.end(),[&](const member& v){const auto& g=model.semantic();return g.strings.at(g.identities.at(v.who).name)==n;});if(m==members.end())fail("unknown constructor member",failure::semantic);expect("(");auto arg=name();expect(")");auto i=std::find(names.begin(),names.end(),arg);if(i==names.end())fail("unknown constructor parameter",failure::semantic);program.operations.push_back({m->who,static_cast<uint32_t>(i-names.begin())});}while(take(","));}expect("{");expect("}");return program;
 }
 void construct(id scope,id w,id mt,source_ref p){
  const auto& program=model.semantic().constructors.at(mt);std::vector<init_write> args;std::vector<endpoint> targets(program.parameters.size());std::vector<bool> indirect(program.parameters.size());
  expect("{");for(size_t i=0;i<program.parameters.size();++i){if(i)expect(",");auto t=program.parameters[i];auto k=model.checked_type(t).category;indirect[i]=k==type_kind::pointer||k==type_kind::reference;if(indirect[i]){targets[i]=binding_argument(scope,t);args.push_back({});}else args.push_back(scalar(t,0));}expect("}");
  std::vector<init_write> writes;const auto& type=model.checked_type(mt);for(auto op:program.operations){auto m=std::find_if(type.members.begin(),type.members.end(),[&](const member& v){return v.who==op.member_who;});if(!indirect[op.parameter]){auto v=args[op.parameter];v.offset=m->offset;writes.push_back(std::move(v));}}
  std::vector<default_binding> overrides;for(auto op:program.operations){auto m=std::find_if(type.members.begin(),type.members.end(),[&](const member& v){return v.who==op.member_who;});if(indirect[op.parameter])overrides.push_back({m->offset,m->type,targets[op.parameter],false,p});}model.define_object(w,writes,overrides);
 }
 bool has_construction(id w) const {const auto& t=model.checked_type(w);const auto& g=model.semantic();if(g.default_bindings.contains(w)||g.construction_writes.contains(w)||g.constructors.contains(w))return true;if(t.category==type_kind::array)return has_construction(t.target);for(auto b:t.bases)if(has_construction(b.type))return true;for(auto m:t.members)if(has_construction(m.type))return true;return false;}
 void objects(id scope){bool ext=take("extern");auto t=field_type(scope);do{auto mt=prefix(t);auto p=provenance();auto n=name();mt=suffix(mt);auto w=model.declare_object(model.who(scope,n,kind::object),mt,p);bool init=take("=")||current.text=="{";if(model.semantic().constructors.contains(mt)&&(!ext||init)){construct(scope,w,mt,p);continue;}auto k=model.checked_type(mt).category;if(init&&(k==type_kind::reference||k==type_kind::pointer)){bool brace=take("{");auto target=binding_argument(scope,mt);if(brace)expect("}");model.define_object(w);model.bind({w,0,mt},target,p);continue;}std::vector<init_write> writes;if(init){if(has_construction(mt))fail("explicit aggregate construction override unsupported",failure::unsupported);initializer(mt,0,writes);}if(!ext||init){if(!model.default_reference_ready(mt))fail("reference object initialization not supported",failure::unsupported);if(model.checked_type(mt).category==type_kind::array&&model.semantic().constructors.contains(model.checked_type(mt).target))fail("constructor arrays unsupported",failure::unsupported);model.define_object(w,writes);}}while(take(","));expect(";");}
 void record(id scope){auto s=provenance();auto k=current.text=="struct"?type_kind::structure:current.text=="class"?type_kind::class_type:type_kind::union_type;advance();auto n=name();const auto& g=model.semantic();auto str=g.string_index.find(n);if(str!=g.string_index.end()&&g.identity_index.contains({scope,str->second,kind::alias}))fail("type conflicts with alias",failure::semantic);auto who=model.who(scope,n,kind::type);auto w=model.declare_type(who,k,s);if(take(";"))return;std::vector<id> bases;if(take(":")){do{if(current.text=="public"||current.text=="private"||current.text=="protected")advance();bases.push_back(field_type(scope));}while(take(","));}expect("{");if(model.checked_type(w).complete)fail("duplicate record definition",failure::semantic);std::vector<member> members;std::optional<constructor_program> program;bool default_ctor=false;std::vector<pending_binding> bindings;std::vector<pending_write> body;std::vector<std::pair<size_t,init_write>> defaults;while(!take("}")){
   if(current.text=="public"||current.text=="private"||current.text=="protected"){advance();expect(":");continue;}
   if(current.text=="using"||current.text=="typedef"){alias_decl(who);continue;}
   if(current.text=="struct"||current.text=="class"||current.text=="union"){record(who);continue;}
   id self_type=0;if(current.text==n){advance();if(current.text=="("){if(program||default_ctor)fail("constructor overload unsupported",failure::unsupported);advance();if(take(")")){default_ctor=true;default_constructor(members,defaults,bindings,body);}else program=constructor_decl(who,members);continue;}self_type=w;}
   if(default_ctor)fail("members after default constructor unsupported",failure::unsupported);auto t=self_type?self_type:field_type(who);do{auto mt=prefix(t);auto p=provenance();auto m=name();mt=suffix(mt);if(k==type_kind::union_type&&model.checked_type(mt).category==type_kind::reference)fail("union reference member",failure::semantic);if(take("=")||current.text=="{"){if(k!=type_kind::union_type&&(model.checked_type(mt).category==type_kind::reference||model.checked_type(mt).category==type_kind::pointer)){bool brace=take("{");bindings.push_back({members.size(),binding_name(mt),p});if(brace)expect("}");}else{if(k==type_kind::union_type|| model.checked_type(mt).category!=type_kind::primitive)fail("non-scalar member defaults unsupported",failure::unsupported);std::vector<init_write> writes;initializer(mt,0,writes);for(auto& v:writes)defaults.emplace_back(members.size(),std::move(v));}}members.push_back({model.who(who,m,kind::member),mt,0,p});}while(take(","));expect(";");
  }expect(";");model.complete_record(w,std::move(members),std::move(bases));std::vector<init_write> writes;for(auto& [i,v]:defaults){v.offset+=model.checked_type(w).members[i].offset;writes.push_back(std::move(v));}if(!writes.empty())model.set_defaults(w,std::move(writes));if(program)model.set_constructor(w,std::move(*program));const auto& placed=model.checked_type(w).members;std::vector<default_binding> resolved;std::vector<construction_write> assignments;for(auto b:bindings){auto m=placed.at(b.member);bool relative=false;auto target=named_target(who,b.target,model.checked_type(m.type).target,placed,relative);resolved.push_back({m.offset,m.type,target,relative,b.source});}for(auto b:body){auto m=placed.at(b.member);auto t=m.type;bool relative=false;endpoint target{};if(b.copy)target=named_target(who,b.target,t,placed,relative);assignments.push_back({m.offset,m.type,target,relative,std::move(b.value),b.copy});}// A literal-only body has no reads: only the final value of each scalar matters.
  if(std::none_of(assignments.begin(),assignments.end(),[](const auto& op){return op.copy;})){
   for(size_t i=assignments.size();i>0;--i){auto j=i-1;if(std::any_of(assignments.begin()+i,assignments.end(),[&](const auto& op){return op.offset==assignments[j].offset;}))assignments.erase(assignments.begin()+j);}
  }
  if(!resolved.empty()||!assignments.empty())model.set_default_construction(w,std::move(resolved),std::move(assignments));}
 void report(failure k,const char* message){cw::server::diagnostic_location loc{};const auto& at=current.file?current:last;if(at.file){const auto& snap=store.get(at.file);auto f=diagnostics.add_snapshot(snap.path,snap.bytes);loc=diagnostics.locate(f,at.offset,at.length);loc.source=at.source;}cw::server::emit_compiler_failure(diagnostics,operation,k,loc,message);}
public:
 header_parser(project_model& m,source::compilation_context& c,const source::source_store& s,cw::server::diagnostic_collection& d,cw::server::operation_id op={}):model(m),input(c),store(s),diagnostics(d),operation(op){}
 bool parse(){try{advance();while(current.kind!=source::token_kind::end){if(take(";"))continue;if(current.text=="using"||current.text=="typedef"){alias_decl(input.scope_id());continue;}if(current.text!="struct"&&current.text!="class"&&current.text!="union"){objects(input.scope_id());continue;}record(input.scope_id());}return true;}catch(const parse_error& e){report(e.category,e.what());}catch(const std::invalid_argument& e){report(failure::semantic,e.what());}catch(const std::overflow_error& e){report(failure::semantic,e.what());}catch(const std::runtime_error& e){if(!diagnostics.has_errors())report(failure::semantic,e.what());}return false;}
};
}
