#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <cstring>
using namespace se7;
void check(bool v){if(!v)throw std::runtime_error("default-only constructor contract");}
void test(const char* text,bool ok,bool inspect=false){
 auto path=std::filesystem::current_path()/"constructor-fixture.h";{std::ofstream f(path);f<<text;}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse()==ok);if(!ok){check(!d.empty());return;}m.resolve_bindings();if(!inspect)return;const auto& g=m.semantic();auto ns=g.identity_index.at({scope,g.string_index.at("N"),kind::scope});auto w=g.type_where.at(g.identity_index.at({ns,g.string_index.at("A"),kind::type}));auto& o=g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at("a"),kind::object})));check(o.type==w);int v{};std::memcpy(&v,m.physical().view().data()+o.storage.offset,4);check(v==20);check(g.links.size()==1);
}
int main(){test("namespace N { struct A {int X=10; int& R=unconnected; A(int); A():X(20),R(X){} A(const A& other):X(other.X),R(X){} }; } namespace N {struct B:A {}; } N::A a;",true,true);test("struct A {int& R; A(int& x):R(x){} };",true);test("struct A {int& R; A(int& x):R(x){} }; A a;",false);test("namespace N {struct A {}; } namespace N {struct A {}; }",false);test("namespace N {struct A {}; } N::Missing a;",false);test("struct A {int X; A()=default; A(int);}; A a;",true);test("struct A {int X; A(){} A(){} };",false);}
