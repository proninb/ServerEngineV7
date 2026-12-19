#include "server_engine/model/model.hpp"
#include <array>
#include <chrono>
#include <iostream>
using namespace se7;
void check(bool b) { if(!b) throw std::runtime_error("contract"); }
template<class F> void rejects(F f) { try { f(); } catch(const std::invalid_argument&) { return; } throw std::runtime_error("expected rejection"); }
void abi_contract() { project_model p; auto r=p.who(0,"root",kind::project); auto make=[&](const char* n,type_kind k){return p.declare_type(p.who(r,n,kind::type),k);}; auto f=make("float",type_kind::primitive); p.complete_type(f,{4,4}); auto d=make("double",type_kind::primitive); p.complete_type(d,{8,8}); auto c=make("bool",type_kind::primitive); p.complete_type(c,{1,1}); auto a=make("A",type_kind::structure); auto m=[&](id t,const char* n,id mt){return member{p.who(p.semantic().types[t].who,n,kind::member),mt};}; p.complete_record(a,{m(a,"EN",c),m(a,"PV",d),m(a,"SP",f)}); auto& at=p.semantic().types[a]; check(at.abi.size==24 && at.members[1].offset==8 && at.members[2].offset==16); auto b=make("B",type_kind::structure); auto ptr=make("B*",type_kind::pointer); p.complete_indirect(ptr,b); rejects([&]{p.complete_record(b,{m(b,"self",b)});}); p.complete_record(b,{m(b,"next",ptr)}); auto u=make("U",type_kind::union_type); p.complete_record(u,{m(u,"x",f),m(u,"y",d)}); check(p.semantic().types[u].abi.size==8 && p.semantic().types[u].members[1].offset==0); auto ar=make("A3",type_kind::array); p.complete_array(ar,a,3); check(p.semantic().types[ar].abi.size==72); auto o=p.declare_object(p.who(r,"obj",kind::object),ar); p.define_object(o); check(p.physical().view().size()==72); auto e=make("Empty",type_kind::structure); p.complete_record(e,{}); check(p.semantic().types[e].abi.size==1); auto al=p.who(r,"Alias",kind::alias); p.declare_alias(al,a); rejects([&]{p.declare_alias(al,b);}); auto ref=make("B&",type_kind::reference); p.complete_indirect(ref,b); check(p.semantic().types[ref].abi.size==8); auto i=make("int",type_kind::primitive); p.complete_type(i,{4,4}); auto en=make("Enum",type_kind::enumeration); p.complete_enum(en,i); check(p.semantic().types[en].target==i); }
void construction_contract() {
 project_model p; auto r=p.who(0,"root",kind::project);
 auto make=[&](const char* n,type_kind k){return p.declare_type(p.who(r,n,kind::type),k);};
 auto i=make("int",type_kind::primitive); p.complete_type(i,{4,4});
 auto a=make("A",type_kind::structure); auto aw=p.semantic().types[a].who;
 p.complete_record(a,{{p.who(aw,"x",kind::member),i},{p.who(aw,"y",kind::member),i}});
 p.set_defaults(a,{{0,{std::byte{7}}},{4,{std::byte{9}}}});
 auto ar=make("A2",type_kind::array); p.complete_array(ar,a,2);
 auto o=p.declare_object(p.who(r,"o",kind::object),ar);
 std::vector<init_write> bad{{16,{std::byte{1}}}};
 rejects([&]{p.define_object(o,bad);}); check(p.physical().view().empty());
 std::vector<init_write> overrides{{8,{std::byte{2}}},{8,{std::byte{3}}}};
 p.define_object(o,overrides); auto v=p.physical().view();
 check(v[0]==std::byte{7} && v[4]==std::byte{9} && v[8]==std::byte{3} && v[12]==std::byte{9});
 rejects([&]{p.set_defaults(a,{});});
 auto o2=p.declare_object(p.who(r,"o2",kind::object),ar); p.define_object(o2);
 check(p.physical().view()[24]==std::byte{7});
}
void binding_contract() {
 project_model p; auto r=p.who(0,"root",kind::project);
 auto i=p.declare_type(p.who(r,"int",kind::type),type_kind::primitive); p.complete_type(i,{4,4});
 auto ptr=p.declare_type(p.who(r,"int*",kind::type),type_kind::pointer); p.complete_indirect(ptr,i);
 auto obj=[&](const char* n,id t){return p.declare_object(p.who(r,n,kind::object),t);};
 auto a=obj("a",ptr), b=obj("b",i), c=obj("c",i); p.define_object(a); p.define_object(b);
 p.bind({a,0,ptr},{c,0,i},{3,1}); p.bind({a,0,ptr},{b,0,i},{2,1});
 rejects([&]{p.resolve_bindings();}); check(p.physical().view()[0]==std::byte{0});
 p.define_object(c); p.resolve_bindings(); check(p.physical().view()[0]==std::byte{13});
 check(p.semantic().links.size()==1 && p.semantic().binding_warnings.size()==1);
 check(p.semantic().binding_warnings[0].previous.source==2 && p.semantic().binding_warnings[0].winner.source==3);
 rejects([&]{p.bind({a,1,ptr},{b,0,i},{4,1});});
 p.bind({a,0,ptr},{},{4,1}); p.resolve_bindings(); check(p.physical().view()[0]==std::byte{0});
}
void project_source_contract() {
 project_model p; auto root=p.add_project_node(0,"project"); auto a=p.add_project_node(root,"A"), b=p.add_project_node(root,"B");
 auto file=p.register_file("C:/project/common.h"); check(p.register_file("C:/project/common.h")==file);
 auto aw=p.semantic().project_nodes[a].who, bw=p.semantic().project_nodes[b].who;
 auto s1=p.add_source(a,file,aw), s2=p.add_source(b,file,bw); check(s1==1 && s2==2);
 check(p.semantic().sources[s1].file==p.semantic().sources[s2].file && aw!=bw);
 p.seal_source_order(); rejects([&]{p.add_source(a,file,aw);}); rejects([&]{p.register_file("other");});
 auto t=p.declare_type(p.who(aw,"T",kind::type),type_kind::primitive,{s1,0}); p.complete_type(t,{4,4});
 rejects([&]{p.declare_object(p.who(aw,"bad",kind::object),t,{99,0});});
 auto ptr=p.declare_type(p.who(aw,"P",kind::type),type_kind::pointer,{s1,1}); p.complete_indirect(ptr,t);
 auto x=p.declare_object(p.who(aw,"x",kind::object),ptr,{s1,2}); auto y=p.declare_object(p.who(aw,"y",kind::object),t,{s1,3}); auto z=p.declare_object(p.who(bw,"z",kind::object),t,{s2,3});
 p.define_object(x); p.define_object(y); p.define_object(z);
 p.bind({x,0,ptr},{z,0,t},{s2,4}); p.bind({x,0,ptr},{y,0,t},{s1,9}); p.resolve_bindings();
 check(p.semantic().links[0].to.object==z); check(p.semantic().binding_warnings[0].previous.source==s1);
 rejects([&]{p.bind({x,0,ptr},{y,0,t},{99,0});});
}
void construction_scale_contract() {
 project_model p; auto root=p.who(0,"root",kind::project);
 auto i=p.declare_type(p.who(root,"int",kind::type),type_kind::primitive);p.complete_type(i,{4,4});
 auto a=p.declare_type(p.who(root,"A",kind::type),type_kind::structure);auto aw=p.semantic().types[a].who;
 p.complete_record(a,{{p.who(aw,"x",kind::member),i},{p.who(aw,"y",kind::member),i}});
 p.set_defaults(a,{{0,{std::byte{7}}}});
 p.set_default_construction(a,{},{{4,i,{0,0,i},true,{},true}});
 auto start=std::chrono::steady_clock::now();
 for(unsigned j=0;j<100000;++j){auto o=p.declare_object(p.who(root,"obj"+std::to_string(j),kind::object),a);p.define_object(o);}
 auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
 auto v=p.physical().view();check(v.size()==800000);for(size_t j=0;j<v.size();j+=4)check(v[j]==std::byte{7});
 std::cout<<"CONSTRUCTION_100000_MS "<<ms<<" (identity + allocation + initialization; no links)\n";
}
int main() { construction_scale_contract(); project_source_contract(); binding_contract(); abi_contract(); construction_contract(); project_model p; auto root=p.who(0,"project",kind::project); auto f=p.declare_type(p.who(root,"float",kind::type),type_kind::primitive); p.complete_type(f,{4,4}); auto bw=p.who(root,"BLOCK",kind::type); auto b=p.declare_type(bw,type_kind::structure); auto x=p.who(root,"B1",kind::object); auto o=p.declare_object(x,b); rejects([&]{p.define_object(o);}); check(p.physical().view().empty()); p.complete_type(b,{8,4},{{p.who(bw,"SP",kind::member),f,0},{p.who(bw,"PV",kind::member),f,4}}); p.define_object(o); auto o2=p.declare_object(p.who(root,"B2",kind::object),b); p.define_object(o2); check(p.declare_object(x,b)==o); check(p.semantic().objects[o2].storage.offset==8); check(p.physical().view().size()==16); std::array<std::byte,4> v{std::byte{1}}; p.initialize(o,0,v); check(p.physical().view()[0]==std::byte{1}); check(p.physical().view()[8]==std::byte{0}); rejects([&]{p.define_object(o);}); rejects([&]{p.declare_object(x,f);}); std::cout<<"V7_G_SHM_CONTRACT_PASS\n"; }
