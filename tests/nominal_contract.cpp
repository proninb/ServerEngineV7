#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <cstring>
#include <iostream>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("object contract");}
void test(const char* text,bool ok){
 auto path=std::filesystem::current_path()/"nominal-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);check(d.empty()==ok);if(!ok){check(d.has_errors());check(d.records().front().id==cw::server::diagnostics::project_semantic_error.id);return;}
 if(ok && m.semantic().aliases.size()==2 && m.semantic().links.size()==1){auto a=m.semantic().aliases[0].target,b=m.semantic().aliases[1].target;check(a!=b);check(m.representation(a)==m.representation(b));m.resolve_bindings();}
}
int main(){test("using A=void*; using B=void*; A x; A& r=x;",true);test("using A=void*; using B=void*; B x; A& r=x;",false);test("struct S {const int* p; int const* q; void* v;};",true);test("void x;",false);test("void& x;",false);test("struct S {void x;};",false);test("using A=float; A x=2; A& r=x;",true);std::cout<<"NOMINAL_CONTRACT_PASS\n";}
