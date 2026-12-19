#pragma once
// Scoped direct declaration parser; a failed compilation must discard its model.
#include "../model/model.hpp"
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
 void record(id scope){auto s=provenance();auto k=current.text=="struct"?type_kind::structure:current.text=="class"?type_kind::class_type:type_kind::union_type;advance();auto n=name();const auto& g=model.semantic();auto str=g.string_index.find(n);if(str!=g.string_index.end()&&g.identity_index.contains({scope,str->second,kind::alias}))fail("type conflicts with alias",failure::semantic);auto who=model.who(scope,n,kind::type);auto w=model.declare_type(who,k,s);if(take(";"))return;std::vector<id> bases;if(take(":")){do{if(current.text=="public"||current.text=="private"||current.text=="protected")advance();bases.push_back(field_type(scope));}while(take(","));}expect("{");if(model.checked_type(w).complete)fail("duplicate record definition",failure::semantic);std::vector<member> members;while(!take("}")){
   if(current.text=="public"||current.text=="private"||current.text=="protected"){advance();expect(":");continue;}
   if(current.text=="using"||current.text=="typedef"){alias_decl(who);continue;}
   if(current.text=="struct"||current.text=="class"||current.text=="union"){record(who);continue;}
   auto t=field_type(who);do{auto mt=prefix(t);auto p=provenance();auto m=name();mt=suffix(mt);if(k==type_kind::union_type&&model.checked_type(mt).category==type_kind::reference)fail("union reference member",failure::semantic);members.push_back({model.who(who,m,kind::member),mt,0,p});}while(take(","));expect(";");
  }expect(";");model.complete_record(w,std::move(members),std::move(bases));}
 void report(failure k,const char* message){cw::server::diagnostic_location loc{};const auto& at=current.file?current:last;if(at.file){const auto& snap=store.get(at.file);auto f=diagnostics.add_snapshot(snap.path,snap.bytes);loc=diagnostics.locate(f,at.offset,at.length);loc.source=at.source;}cw::server::emit_compiler_failure(diagnostics,operation,k,loc,message);}
public:
 header_parser(project_model& m,source::compilation_context& c,const source::source_store& s,cw::server::diagnostic_collection& d,cw::server::operation_id op={}):model(m),input(c),store(s),diagnostics(d),operation(op){}
 bool parse(){try{advance();while(current.kind!=source::token_kind::end){if(take(";"))continue;if(current.text=="using"||current.text=="typedef"){alias_decl(input.scope_id());continue;}if(current.text!="struct"&&current.text!="class"&&current.text!="union")fail("unsupported top-level declaration",failure::unsupported);record(input.scope_id());}return true;}catch(const parse_error& e){report(e.category,e.what());}catch(const std::invalid_argument& e){report(failure::semantic,e.what());}catch(const std::overflow_error& e){report(failure::semantic,e.what());}catch(const std::runtime_error& e){if(diagnostics.empty())report(failure::semantic,e.what());}return false;}
};
}
