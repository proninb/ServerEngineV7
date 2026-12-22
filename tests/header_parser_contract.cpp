#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <iostream>
using namespace se7;
void check(bool b){if(!b)throw std::runtime_error("header parser contract");}
void test(const char* text,bool ok,uint32_t code=0,uint32_t offset=0,uint32_t length=0){
 auto path=std::filesystem::current_path()/"header-parser-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model model;auto scope=model.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser p(model,c,store,d);check(p.parse()==ok);check(d.empty()==ok);check(model.physical().view().empty());
 if(code){
  check(!ok && d.records().size()==1);
  const auto& error=d.records().front();
  check(error.id.value()==code && error.location.source==1);
  check(error.location.offset==offset && error.location.length==length);
  check(error.location.line==1 && error.location.column==offset+1);
 }
 if(ok){const auto& g=model.semantic();auto find=[&](const char* n){return g.type_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::type}));};auto& a=g.types[find("A")];auto& b=g.types[find("B")];auto& u=g.types[find("U")];check(a.complete&&a.abi.size==8&&a.members.size()==2&&a.members[1].offset==4);check(b.abi.size==16&&b.members[1].offset==8);check(u.abi.size==8&&u.members[1].offset==0);}
}
int main(){
 test(R"(#define ENABLE
struct
#if ENABLE
 A { char x;
#else
 Broken {
#endif
 float /* boundary */ y; };
 class B { A a; unsigned long long b; };
 union U { int i; double d; };
)",true);
 test("struct A { int && x; };",false);
 test("struct A { int x; /*",false,2019,20);
 test("struct T { int @; };",false,2019,16);
 test("struct A {int x;}; struct B {int x;}; struct T:A,B {int& r=x;}; T t;",false,2025,64,1);
 test("struct A { int x; };\n#if 1\n",false);
 test("struct A; struct A { char x; float y; }; class B { A a; unsigned long long b; }; union U { int i; double d; };",true);test("struct A { Missing x; };",false);test("struct A { int x,x; };",false);test("struct A { int x; }; struct A { int y; };",false);test("struct A { A x; };",false);test("struct A { int x;",false);std::cout<<"HEADER_PARSER_CONTRACT_PASS\n";}
