#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <cstring>
#include <iostream>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("object contract");}
void test(const char* text,bool ok){
 auto path=std::filesystem::current_path()/"object-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);check(d.empty()==ok);if(!ok)return;
 const auto& g=m.semantic();auto obj=[&](const char* n)->const object&{return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 auto read=[&]<class T>(const object& o,size_t off){T v{};std::memcpy(&v,m.physical().view().data()+o.storage.offset+off,sizeof v);return v;};
 check(!obj("E").defined);check(obj("A").defined);check(read.operator()<float>(obj("A"),0)==100);check(read.operator()<uint8_t>(obj("A"),8)==1);check(read.operator()<float>(obj("B"),0)==200);check(read.operator()<float>(obj("B"),4)==10);check(read.operator()<uint8_t>(obj("B"),8)==0);check(read.operator()<float>(obj("C"),12)==100);check(read.operator()<int>(obj("D"),0)==-42);check(read.operator()<int>(obj("D"),4)==3);check(read.operator()<uint64_t>(obj("P"),0)==0);
}
int main(){test("struct PID {float SP=100.0f; float PV=0; bool EN=true;}; extern PID E; PID A; PID B{200,10,false}; PID C[2]; int D[2]={-42,3}; int* P=nullptr;",true);test("int A; int A;",false);test("unsigned int A=-1;",false);test("int A[1]={1,2};",false);test("int& A;",false);test("struct A; A x;",false);std::cout<<"OBJECT_CONTRACT_PASS\n";}
