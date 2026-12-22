#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <cstring>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("default construction contract");}
void test(const char* input,bool ok){
 auto path=std::filesystem::current_path()/"default-construction-fixture.h";{std::ofstream f(path);f<<input;;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);if(!ok){check(d.has_errors());return;}m.resolve_bindings();const auto& g=m.semantic();
 auto obj=[&](const char* n)->const object&{return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 auto read=[&]<class T>(const object& o,size_t off){T v{};std::memcpy(&v,m.physical().view().data()+o.storage.offset+off,sizeof v);return v;};
 check(read.operator()<float>(obj("A"),0)==100);check(read.operator()<float>(obj("Sensor1"),0)==25);check(read.operator()<uint64_t>(obj("A"),8)==obj("Sensor1").storage.offset+1);for(size_t off:{0u,24u}){check(read.operator()<float>(obj("U"),off)==7);check(read.operator()<uint64_t>(obj("U"),off+8)==obj("U").storage.offset+off+1);check(read.operator()<uint64_t>(obj("U"),off+16)==obj("U").storage.offset+off+1);}check(read.operator()<uint64_t>(obj("W"),0)==obj("Sensor2").storage.offset+1);check(read.operator()<float>(obj("Sensor2"),0)==42);check(g.binding_warnings.empty());
 check(d.records().size()==1);const auto& warning=d.records()[0];check(warning.id.value()==2034);check(warning.severity==cw::server::diagnostic_severity::warning);check(warning.location.offset==std::string_view(input).find("SP=99"));check(warning.related.size()==1);check(warning.related[0].location.offset==std::string_view(input).find("SP=100;}"));
 auto ft=obj("A").type;check(g.construction_writes.at(ft).size()==1);
 auto ww=g.object_where.at(obj("W").who);auto link=std::find_if(g.links.begin(),g.links.end(),[&](const auto& l){return l.from.object==ww;});check(link!=g.links.end());check(link->source.offset==std::string_view(input).find("R=Sensor2"));
}

void overrides(){
 const std::string text="int A=1; int B=2; int C=3; struct T {int X=10; int& R=A; T(){X=20; X=30; X=40; R=A; R=B; R=C;} }; T a; T b[3];";
 auto path=std::filesystem::current_path()/"override-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse());m.resolve_bindings();check(d.records().size()==4);check(!d.has_errors());
 const char* from[]={"X=20","X=30","R=A; R=B","R=B"};const char* to[]={"X=30","X=40","R=B","R=C"};
 for(size_t i=0;i<4;++i){const auto& r=d.records()[i];check(r.id.value()==2034);check(r.location.offset==text.find(from[i]));check(r.related.size()==1);check(r.related[0].location.offset==text.find(to[i]));check(r.location.source==r.related[0].location.source);}
 const auto& g=m.semantic();auto obj=[&](const char* n)->const object&{return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 for(auto n:{"a","b"}){const auto& o=obj(n);for(size_t off=0;off<o.storage.size;off+=16){int x;uint64_t r;std::memcpy(&x,m.physical().view().data()+o.storage.offset+off,4);std::memcpy(&r,m.physical().view().data()+o.storage.offset+off+8,8);check(x==40);check(r==obj("C").storage.offset+1);}}
}
void disconnected_contract(){
 const char* text="int X=1; int& R=unconnected; struct T {int& A=unconnected; int& B=X;}; T t[2]; struct C {int& A=X; C(){A=unconnected;} }; C c;";
 auto path=std::filesystem::current_path()/"disconnected-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse());m.resolve_bindings();const auto& g=m.semantic();
 auto obj=[&](const char* n)->const object&{return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 auto read=[&](const object& o,size_t off){uint64_t v;std::memcpy(&v,m.physical().view().data()+o.storage.offset+off,8);return v;};
 check(g.links.size()==2);check(g.objects.size()==5);check(read(obj("R"),0)==0);check(read(obj("c"),0)==0);check(obj("t").storage.size==32);for(size_t off:{0u,16u}){check(read(obj("t"),off)==0);check(read(obj("t"),off+8)==obj("X").storage.offset+1);}
}
void inherited_contract(){
 const char* text="enum E { NONE=0, ACTIVE=7 }; struct A {uint8_t type; A():type(NONE){} }; struct B:A {}; struct C:B {bool VAL; C():VAL(false){type=ACTIVE;} }; C c;";
 auto path=std::filesystem::current_path()/"inherited-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse());check(!d.has_errors());const auto& g=m.semantic();auto& o=g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at("c"),kind::object})));check(m.physical().view()[o.storage.offset]==std::byte{7});check(m.checked_type(o.type).members.size()==1);
}
void forward_binding_identity_contract() {
 auto path=std::filesystem::current_path()/"forward-binding-identity.h";
 {std::ofstream file(path);file<<"int X=99; struct A {int& R=X; int X=7;}; A a;";}
 source::source_store store;
 store.load(1,path);
 std::filesystem::remove(path);
 store.seal();
 project_model model;
 const auto scope=model.who(0,"project",kind::project);
 cw::server::diagnostic_collection diagnostics;
 source::compilation_context context(store,1,1,scope,[](const auto&,auto,bool){return 0u;},diagnostics,{});
 header_parser parser(model,context,store,diagnostics);
 check(parser.parse() && diagnostics.empty());
 model.resolve_bindings();
 const auto& graph=model.semantic();
 const auto object=graph.object_where.at(graph.find(scope,graph.find_name("a"),kind::object));
 const auto owner=model.checked_type(graph.objects[object].type).who;
 const auto target=graph.find(owner,graph.find_name("X"),kind::member);
 check(target && graph.identities[target].scope==owner);
 const auto reference=graph.find(owner,graph.find_name("R"),kind::member);
 check(model.member_binding_target(reference)==target);
 check(graph.member_where.get(target)==2 && model.member_by_who(target)->offset==8);
 check(graph.links.size()==1 && graph.links[0].to.object==object && graph.links[0].to.offset==8);
 uint64_t encoded{};
 std::memcpy(&encoded,model.physical().view().data()+graph.objects[object].storage.offset,sizeof(encoded));
 check(encoded==graph.objects[object].storage.offset+9);
}
int main(){forward_binding_identity_contract();inherited_contract();test("struct A {int X;}; struct B {int X;}; struct C:A,B {C(){X=1;} };",false);overrides();disconnected_contract();test("int X=unconnected;",false);test("int& R=nullptr;",false);test("int* P=unconnected;",false);
 test("float Sensor1=25; float Sensor2=42; struct FB {float SP=100; float& Input=Sensor1; FB():Input(Sensor1),SP(100){Input=Sensor1; SP=99; SP=100;} }; FB A; struct Local {float PV=7; float& Input=PV; float* Out=&PV;}; struct Unit {Local C[2];}; Unit U; struct Write {float& R; Write(){R=Sensor2;} }; Write W;",true);
 test("int X=10; struct A {int& R=X; A(){R=20;} }; A a;",false);
 test("int X=10; struct A {int& R=X; A(){R=nullptr;} }; A a;",false);
 test("int X=10; struct A {int& R=X; A(){R=Unknown;} }; A a;",false);
 test("float X=10; struct A {int& R; A(){R=X;} }; A a;",false);
}
