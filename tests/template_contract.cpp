#include "../server_engine/source_compiler/header_parser/header_parser.hpp"
#include <iostream>
using namespace se7;
void check(bool b){if(!b)throw std::runtime_error("template contract");}
int main(){
 auto path=std::filesystem::current_path()/"template-fixture.h";
 {std::ofstream f(path);f<<R"(template<typename T,int N> struct Data { T values[N]{}; };
 template<typename T,int L,int H> struct Arr : Data<T,H-L+1> {};
 template<typename T> struct A { T out; T& ref=out; T& in=unconnected; };
 template<> struct A<bool> { bool special; };
 Arr<int,1,4> arr; A<int> x; A<int> y; A<bool> z;
 )";}
 source::source_store store;store.load(1,path);std::filesystem::remove(path);store.seal();project_model m;auto scope=m.who(0,"project",kind::project);cw::server::diagnostic_collection d;
 source::compilation_context c(store,1,1,scope,[](const auto&,auto,bool){return 0u;},d,{});header_parser parser(m,c,store,d);check(parser.parse());check(!d.has_errors());
 const auto& g=m.semantic();auto obj=[&](const char* n){return g.objects.at(g.object_where.at(g.identity_index.at({scope,g.string_index.at(n),kind::object})));};
 auto a=obj("arr"),x=obj("x"),y=obj("y"),z=obj("z");check(g.types[a.type].abi.size==16);check(x.type==y.type&&x.type!=z.type);check(g.types[z.type].members.size()==1);check(g.default_bindings.at(x.type).size()==2);m.resolve_bindings();check(g.links.size()==2);std::cout<<"TEMPLATE_CONTRACT_PASS\n";
}
