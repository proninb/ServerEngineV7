#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <iostream>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("revision contract");}
void test(const char* text,bool ok){
 auto path=std::filesystem::current_path()/"revision-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);check(d.has_errors()!=ok);if(!ok)return;
 const auto& g=m.semantic();auto find=[&](const char* n){return g.type_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::type}));};
 auto& t=g.types[find("A")];check(t.members.size()==4);auto& r=g.types[t.members[0].type];check(r.category==type_kind::reference&&r.abi.size==8);check(g.types[r.target].count==2&&g.types[r.target].abi.size==8);check(t.members[1].type==r.target);check(g.types[t.members[2].type].abi.size==8);check(g.types[t.members[3].type].category==type_kind::pointer);check(g.default_bindings.at(find("A")).size()==2);
 m.resolve_bindings();
}
int main(){test("struct A { int (&r)[2]; int a[2]; __int64 v; int* p; A():r(a),v(7),p(0){} }; A x;",true);test("struct A { int* p=1; };",false);test("struct A { int& r=0; };",false);test("struct A { int a; GRAPHICS(x) };",false);test("#define GRAPHICS(...)\nstruct A {};",false);test("#define WRAP(x,...) x\nstruct A {};",false);test("#define T int\nstruct A {};",false);std::cout<<"REVISION_CONTRACT_PASS\n";}
