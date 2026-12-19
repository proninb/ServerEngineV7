#include "server_engine/parser/header_parser.hpp"
#include <cstring>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("constructor contract");}
void test(const char* text,bool ok){
 auto path=std::filesystem::current_path()/"constructor-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);if(!ok){check(!d.empty());return;}m.resolve_bindings();const auto& g=m.semantic();check(g.constructors.size()==1);check(g.links.size()==4);
 auto obj=[&](const char* n)->const object&{return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 auto read=[&]<class T>(const object& o,size_t off){T v{};std::memcpy(&v,m.physical().view().data()+o.storage.offset+off,sizeof v);return v;};
 check(read.operator()<float>(obj("A"),0)==100);check(read.operator()<uint64_t>(obj("A"),8)==obj("PV").storage.offset+1);check(read.operator()<uint64_t>(obj("A"),16)==obj("OUT").storage.offset+1);check(read.operator()<uint64_t>(obj("B"),16)==0);
}
int main(){test("struct PID {float SP=100; float& Input; float* Output; PID(float& input,float* output):Input(input),Output(output){} }; extern float OUT; float PV=10; PID A{PV,&OUT}; PID B{PV,nullptr}; float OUT=0;",true);test("struct A {int& R; A(int& x){} };",false);test("struct A {int& R; A(int& x):R(x){} }; float x; A a{x};",false);}
