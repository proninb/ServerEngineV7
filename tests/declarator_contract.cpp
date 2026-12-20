#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <iostream>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("declarator contract");}
struct Base {float SP;};
struct PID:Base {float PV;float& Input;PID* Next;float History[16];};
void test(const char* text,bool ok){
 auto path=std::filesystem::current_path()/"declarator-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);check(d.empty()==ok);check(m.physical().view().empty());if(!ok)return;
 const auto& g=m.semantic();auto find=[&](const char* n){return g.type_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::type}));};
 auto& pid=g.types[find("PID")];check(pid.abi.size==88&&pid.abi.alignment==8&&pid.bases.size()==1);check(pid.members[0].offset==4&&pid.members[1].offset==8&&pid.members[2].offset==16&&pid.members[3].offset==24);
#ifdef _MSC_VER
 float value=0;PID native{{0},0,value,nullptr,{}};auto addr=reinterpret_cast<const char*>(&native);check(sizeof(PID)==pid.abi.size&&alignof(PID)==pid.abi.alignment);check(reinterpret_cast<const char*>(&native.PV)-addr==4&&reinterpret_cast<const char*>(&native.Next)-addr==16&&reinterpret_cast<const char*>(&native.History)-addr==24);
#endif
 auto& a=g.types[find("A")];check(a.members.size()==5);check(a.members[1].type==a.members[2].type);auto& outer=g.types[a.members[3].type];check(outer.count==10&&g.types[outer.target].count==20&&outer.abi.size==800);check(a.members[4].type==find("PID"));
}
int main(){test("struct Base {float SP;}; struct PID:public Base {float PV;float& Input;PID* Next;float History[16];}; using T=PID; typedef int* IP; struct A {public: int x,*p; IP q; int a[10][20]; T v;};",true);test("struct A { A a; };",false);test("struct A { int a[0]; };",false);test("struct A { int& a[2]; };",false);test("union A { int& a; };",false);test("struct A; struct B { A a; };",false);std::cout<<"DECLARATOR_CONTRACT_PASS\n";}
