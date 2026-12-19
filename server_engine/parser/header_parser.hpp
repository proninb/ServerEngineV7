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
 id lookup(id scope,const std::string& n) const {
  const auto& g=model.semantic();auto str=g.string_index.find(n);if(str==g.string_index.end())return 0;
  for(;;){auto i=g.identity_index.find({scope,str->second,kind::type});if(i!=g.identity_index.end()){auto w=g.type_where.find(i->second);if(w!=g.type_where.end())return w->second;}if(!scope)break;scope=g.identities.at(scope).scope;}return 0;
 }
 id primitive(const std::string& n,layout a){auto w=model.declare_type(model.who(0,n,kind::type),type_kind::primitive);if(!model.checked_type(w).complete)model.complete_type(w,a);return w;}
 id field_type(id scope){
  auto n=std::string(current.text);
  if(n=="unsigned"||n=="signed"){advance();auto sign=n; if(current.text=="char"||current.text=="short"||current.text=="long"||current.text=="int"){n=std::string(current.text);advance();}else n="int";if(n=="long"&&take("long"))n="long long";if(n=="short"||n=="long"||n=="long long")take("int");auto size=n=="char"?1u:n=="short"?2u:n=="long long"?8u:4u;return primitive(sign=="signed"&&n!="char"?n:sign+" "+n,{size,size});}
  if(n=="bool"||n=="char"||n=="short"||n=="int"||n=="long"||n=="float"||n=="double"){advance();if(n=="long"&&take("long"))n="long long";if(n=="short"||n=="long"||n=="long long")take("int");auto size=n=="bool"||n=="char"?1u:n=="short"?2u:n=="double"||n=="long long"?8u:4u;return primitive(n,{size,size});}
  n=name();auto w=lookup(scope,n);if(!w)fail("unknown member type",failure::semantic);return w;
 }
 void record(id scope){auto s=provenance();auto k=current.text=="struct"?type_kind::structure:current.text=="class"?type_kind::class_type:type_kind::union_type;advance();auto n=name();auto who=model.who(scope,n,kind::type);auto w=model.declare_type(who,k,s);if(take(";"))return;expect("{");if(model.checked_type(w).complete)fail("duplicate record definition",failure::semantic);std::vector<member> members;while(!take("}")){
   if(current.text=="public"||current.text=="private"||current.text=="protected")fail("access specifier not represented by scoped model",failure::unsupported);
   if(current.text=="struct"||current.text=="class"||current.text=="union"){record(who);continue;}
   auto t=field_type(who);do{auto p=provenance();auto m=name();members.push_back({model.who(who,m,kind::member),t,0,p});}while(take(","));expect(";");
  }expect(";");model.complete_record(w,std::move(members));}
 void report(failure k,const char* message){cw::server::diagnostic_location loc{};const auto& at=current.file?current:last;if(at.file){const auto& snap=store.get(at.file);auto f=diagnostics.add_snapshot(snap.path,snap.bytes);loc=diagnostics.locate(f,at.offset,at.length);loc.source=at.source;}cw::server::emit_compiler_failure(diagnostics,operation,k,loc,message);}
public:
 header_parser(project_model& m,source::compilation_context& c,const source::source_store& s,cw::server::diagnostic_collection& d,cw::server::operation_id op={}):model(m),input(c),store(s),diagnostics(d),operation(op){}
 bool parse(){try{advance();while(current.kind!=source::token_kind::end){if(take(";"))continue;if(current.text!="struct"&&current.text!="class"&&current.text!="union")fail("unsupported top-level declaration",failure::unsupported);record(input.scope_id());}return true;}catch(const parse_error& e){report(e.category,e.what());}catch(const std::invalid_argument& e){report(failure::semantic,e.what());}catch(const std::overflow_error& e){report(failure::semantic,e.what());}catch(const std::runtime_error& e){if(diagnostics.empty())report(failure::semantic,e.what());}return false;}
};
}
