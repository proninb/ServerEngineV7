#include "server_engine/parser/header_parser.hpp"
#include <cstring>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("default construction contract");}
void test(const char* input,bool ok){
 auto path=std::filesystem::current_path()/"default-construction-fixture.h";{std::ofstream f(path);f<<input;;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);if(!ok){check(!d.empty());return;}m.resolve_bindings();const auto& g=m.semantic();
 auto obj=[&](const char* n)->const object&{return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 auto read=[&]<class T>(const object& o,size_t off){T v{};std::memcpy(&v,m.physical().view().data()+o.storage.offset+off,sizeof v);return v;};
 check(read.operator()<float>(obj("A"),0)==100);check(read.operator()<float>(obj("Sensor1"),0)==25);check(read.operator()<uint64_t>(obj("A"),8)==obj("Sensor1").storage.offset+1);for(size_t off:{0u,24u}){check(read.operator()<float>(obj("U"),off)==7);check(read.operator()<uint64_t>(obj("U"),off+8)==obj("U").storage.offset+off+1);check(read.operator()<uint64_t>(obj("U"),off+16)==obj("U").storage.offset+off+1);}check(read.operator()<uint64_t>(obj("W"),0)==obj("Sensor2").storage.offset+1);check(read.operator()<float>(obj("Sensor2"),0)==42);check(g.binding_warnings.empty());
 auto ww=g.object_where.at(obj("W").who);auto link=std::find_if(g.links.begin(),g.links.end(),[&](const auto& l){return l.from.object==ww;});check(link!=g.links.end());check(link->source.offset==std::string_view(input).find("R=Sensor2"));
}

int main(){
 test("float Sensor1=25; float Sensor2=42; struct FB {float SP=100; float& Input=Sensor1; FB():Input(Sensor1),SP(100){Input=Sensor1; SP=100;} }; FB A; struct Local {float PV=7; float& Input=PV; float* Out=&PV;}; struct Unit {Local C[2];}; Unit U; struct Write {float& R; Write(){R=Sensor2;} }; Write W;",true);
 test("int X=10; struct A {int& R=X; A(){R=20;} }; A a;",false);
 test("int X=10; struct A {int& R=X; A(){R=nullptr;} }; A a;",false);
 test("int X=10; struct A {int& R=X; A(){R=Unknown;} }; A a;",false);
 test("float X=10; struct A {int& R; A(){R=X;} }; A a;",false);
}
