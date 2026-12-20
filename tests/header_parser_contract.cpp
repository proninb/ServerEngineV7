#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <iostream>
using namespace se7;
void check(bool b){if(!b)throw std::runtime_error("header parser contract");}
void test(const char* text,bool ok){
 auto path=std::filesystem::current_path()/"header-parser-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model model;auto scope=model.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser p(model,c,store,d);check(p.parse()==ok);check(d.empty()==ok);check(model.physical().view().empty());
 if(ok){const auto& g=model.semantic();auto find=[&](const char* n){return g.type_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::type}));};auto& a=g.types[find("A")];auto& b=g.types[find("B")];auto& u=g.types[find("U")];check(a.complete&&a.abi.size==8&&a.members.size()==2&&a.members[1].offset==4);check(b.abi.size==16&&b.members[1].offset==8);check(u.abi.size==8&&u.members[1].offset==0);}
}
void macro_context_contract(){
 const std::string definitions="#define COLOR(x)\n#define HIDDEN\n#define GRAPHICS(x)\n#define FOR(x)\n#define FUNCTIONS\n";
 const std::string valid="struct A { char x; COLOR(0x008000) float y; HIDDEN FOR(Type) GRAPHICS(\"ignored\") FUNCTIONS }; class B { A a; unsigned long long b; }; union U { int i; double d; };";
 test((definitions+valid).c_str(),true);
 for(const char* annotation:{"COLOR(1)","HIDDEN","GRAPHICS(1)","FOR(Type)","FUNCTIONS"}){
  test((std::string("struct A { int x; ")+annotation+" };").c_str(),false);
 }
 for(const char* macro:{"COLOR","HIDDEN","GRAPHICS","FOR","FUNCTIONS"}){
  test((definitions+"#undef "+macro+"\n"+valid).c_str(),false);
 }
 test("#define COLOR(x) float y;\nstruct A { char x; COLOR(1) }; class B { A a; unsigned long long b; }; union U { int i; double d; };",true);
 test("#define HIDDEN\nstruct A { int x; HIDDEN };\n#undef HIDDEN\nstruct B { int x; HIDDEN };",false);
 test("#define COLOR(x)\nstruct A { int x; COLOR(1,2) };",false);
}
int main(){macro_context_contract();test("#define T float\nstruct A; struct A { char x; T y; }; class B { A a; unsigned long long b; }; union U { int i; double d; };",true);test("struct A { Missing x; };",false);test("struct A { int x,x; };",false);test("struct A { int x; }; struct A { int y; };",false);test("struct A { A x; };",false);test("struct A { int x;",false);std::cout<<"HEADER_PARSER_CONTRACT_PASS\n";}
