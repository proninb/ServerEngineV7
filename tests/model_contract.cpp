#include "server_engine/model/model.hpp"
#include <array>
#include <chrono>
#include <thread>
#include <barrier>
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
void initialization_decision_contract() {
 using namespace cw::server;
 project_model p;
 const auto root=p.who(0,"root",kind::project);
 const auto integer=p.declare_type(p.who(root,"int",kind::type),type_kind::primitive);
 p.complete_type(integer,{4,4});
 const auto object=p.declare_object(p.who(root,"x",kind::object),integer);
 p.define_object(object);
 const endpoint target{object,0,integer};
 const construction_value first{7,0,1,construction_kind::byte_patch};
 const construction_value second{0x900,0,2,construction_kind::byte_patch};
 auto reject=[](id slot,bool){check(slot==0);return false;};
 auto accept=[](id slot,bool){check(slot==0);return true;};
 auto result=p.apply_resolved_initialization(target,first,reject);
 check(result.slot==UINT32_MAX && !result.applied && p.semantic().initializations.empty());
 check(p.physical().view()[0]==std::byte{0});
 result=p.apply_resolved_initialization(target,first,accept);
 check(result.slot==0 && result.applied && !result.existed);
 result=p.apply_resolved_initialization(target,second,reject);
 check(result.slot==0 && !result.applied && result.existed && p.physical().view()[1]==std::byte{0});
 result=p.apply_resolved_initialization(target,second,accept);
 check(result.slot==0 && result.applied && result.existed);
 check(p.semantic().initializations[0].value.bits()==0x907);
 check(p.physical().view()[0]==std::byte{7} && p.physical().view()[1]==std::byte{9});
 const auto scalar=construction_value::constant(construction_kind::unsigned_integer,0x11223344);
 p.apply_resolved_initialization(target,scalar,accept);
 p.apply_resolved_initialization(target,first,accept);
 const auto replay=p.declare_object(p.who(root,"replay",kind::object),integer);
 p.define_object(replay);
 const auto saved=p.semantic().initializations.at(0).value;
 p.apply_resolved_initialization({replay,0,integer},saved,[](bool){return true;});
 const auto bytes=p.physical().view();
 const std::array expected{std::byte{0x07},std::byte{0x33},std::byte{0x22},std::byte{0x11}};
 const auto& objects=p.semantic().objects;
 check(saved.bits()==0x11223307);
 check(std::ranges::equal(bytes.subspan(objects[object].storage.offset,4),expected));
 check(std::ranges::equal(bytes.subspan(objects[replay].storage.offset,4),expected));
}
void dynamic_binding_contract() {
 project_model model;
 const auto root=model.who(0,"root",kind::project);
 auto type=[&](const char* name,type_kind kind) {
  return model.declare_type(model.who(root,name,se7::kind::type),kind);
 };
 const auto integer=type("int",type_kind::primitive);
 model.complete_type(integer,{4,4});
 const auto input=type("input",type_kind::pointer);
 model.complete_indirect(input,integer);
 const auto reference=type("reference",type_kind::reference);
 model.complete_indirect(reference,input);
 auto object=[&](const char* name,id t) {
  auto result=model.declare_object(model.who(root,name,kind::object),t);
  model.define_object(result);
  return result;
 };
 const auto a=object("A",reference), b=object("B",input), c=object("C",input), x=object("X",integer);
 const auto path=model.add_indirect_path({{0,input}});
 const endpoint indirect{a,0,reference,path};
 model.bind({a,0,reference},{b,0,input},{1,1});
 model.bind(indirect,{x,0,integer},{2,1});
 model.resolve_bindings();
 const auto& g=model.semantic();
 auto connected=[&](id o){return model.physical().view()[g.objects[o].storage.offset]!=std::byte{};};
 check(connected(b) && !connected(c));
 model.bind({a,0,reference},{c,0,input},{3,1});
 model.resolve_bindings();
 check(!connected(b) && connected(c));
 const auto handle=g.link_at_target(c,0);
 model.resolve_bindings();
 check(handle && g.link_at_target(c,0)==handle);
 model.bind(indirect,{x,0,integer},{2,1});
 const auto count=g.links.size();
 const auto destinations=g.link_target_index;
 const auto pending=g.pending_bindings.size();
 const auto warnings=g.binding_warnings.size();
 const std::vector<std::byte> before(model.physical().view().begin(),model.physical().view().end());
 for (int attempt=0;attempt<2;++attempt) {
  rejects([&]{model.resolve_bindings();});
  check(g.links.size()==count && g.link_target_index==destinations);
  check(g.pending_bindings.size()==pending && g.binding_warnings.size()==warnings);
  check(g.links.at(handle-1).to.object==x && g.materialized.size()==1);
  check(std::ranges::equal(model.physical().view(),before));
 }
}
void concurrent_initialization_contract() {
 project_model model;
 const auto root=model.who(0,"root",kind::project);
 const auto integer=model.declare_type(model.who(root,"int",kind::type),type_kind::primitive);
 model.complete_type(integer,{4,4});
 std::array<id,64> objects{};
 for (size_t index=0;index<objects.size();++index) {
  objects[index]=model.declare_object(model.who(root,std::to_string(index),kind::object),integer);
  model.define_object(objects[index]);
 }
 std::array<initialization_apply_result,64> results{};
 {
  std::barrier rendezvous(8);
  std::array<std::jthread,8> workers;
  for (size_t worker=0;worker<workers.size();++worker) {
   workers[worker]=std::jthread([&,worker] {
    for (size_t index=worker;index<objects.size();index+=workers.size()) {
     const auto value=cw::server::construction_value::constant(cw::server::construction_kind::signed_integer,index+1);
     results[index]=model.apply_resolved_initialization({objects[index],0,integer},value,
      [&](bool){
       if (index<8) rendezvous.arrive_and_wait();
       return index%3!=0;
      });
    }
   });
  }
 }
 const auto& records=model.semantic().initializations;
 check(records.size()==42);
 for (size_t i=0;i<objects.size();++i) {
  const auto& result=results[i];
  check(result.applied==(i%3!=0));
  if (result.applied) check(records.at(result.slot).target.object==objects[i]);
  else check(result.slot==UINT32_MAX);
  check(model.physical().view()[4*i]==static_cast<std::byte>(result.applied?i+1:0));
 }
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
void binding_order_contract() {
 std::array<unsigned,3> order{0,1,2};
 do {
  project_model model;
  const auto root=model.who(0,"root",kind::project);
  const auto integer=model.declare_type(model.who(root,"int",kind::type),type_kind::primitive);
  model.complete_type(integer,{4,4});
  const auto pointer=model.declare_type(model.who(root,"pointer",kind::type),type_kind::pointer);
  model.complete_indirect(pointer,integer);
  auto define=[&](const char* name,id type) {
   const auto object=model.declare_object(model.who(root,name,kind::object),type);
   model.define_object(object);
   return object;
  };
  const auto destination=define("destination",pointer);
  const std::array targets{define("B",integer),define("C",integer),define("D",integer)};
  for (const auto index:order)
   model.bind({destination,0,pointer},{targets[index],0,integer},{index+1,1});
  model.resolve_bindings();
  const auto& g=model.semantic();
  check(g.links.size()==1 && g.links[0].to.object==targets[2]);
  check(g.link_at_target(destination,0)==1 && g.competing_bindings.at(0).size()==3);
  check(g.binding_warnings.size()==2);
  for (unsigned index=0;index<2;++index)
   check(g.binding_warnings[index].previous.source==index+1 && g.binding_warnings[index].winner.source==3);
  rejects([&]{model.bind({destination,0,pointer},{targets[0],0,integer},{1,1});});
  check(model.remove_binding({destination,0,pointer},{3,1}));
  model.resolve_bindings();
  check(g.link_at_target(destination,0)==1 && g.links[0].to.object==targets[1]);
  check(g.binding_warnings.size()==1 && g.binding_warnings[0].winner.source==2);
 } while (std::next_permutation(order.begin(),order.end()));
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
void binding_copy_measurement() {
 constexpr id count=100000;
 binding_state state;
 state.links.reserve(count);
 state.link_target_index.reserve(count);
 for (id object=1;object<=count;++object) {
  state.link_target_index.emplace(binding_destination{object,0},state.links.size());
  state.links.push_back({{object,0,1},{1,0,1},{1,object}});
 }
 std::array<double,5> samples{};
 for (auto& sample:samples) {
  const auto start=std::chrono::steady_clock::now();
  const binding_state copy=state;
  sample=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
  check(copy.links.size()==count && copy.link_at_target(count,0)==count);
 }
 std::ranges::sort(samples);
 std::cout<<"BINDING_COPY_100000_MEDIAN_MS "<<samples[2]<<" (links and destination index)\n";
}
int main() { binding_copy_measurement(); dynamic_binding_contract(); concurrent_initialization_contract(); initialization_decision_contract(); construction_scale_contract(); project_source_contract(); binding_contract(); binding_order_contract(); abi_contract(); construction_contract(); project_model p; auto root=p.who(0,"project",kind::project); auto f=p.declare_type(p.who(root,"float",kind::type),type_kind::primitive); p.complete_type(f,{4,4}); auto bw=p.who(root,"BLOCK",kind::type); auto b=p.declare_type(bw,type_kind::structure); auto x=p.who(root,"B1",kind::object); auto o=p.declare_object(x,b); rejects([&]{p.define_object(o);}); check(p.physical().view().empty()); p.complete_type(b,{8,4},{{p.who(bw,"SP",kind::member),f,0},{p.who(bw,"PV",kind::member),f,4}}); p.define_object(o); auto o2=p.declare_object(p.who(root,"B2",kind::object),b); p.define_object(o2); check(p.declare_object(x,b)==o); check(p.semantic().objects[o2].storage.offset==8); check(p.physical().view().size()==16); std::array<std::byte,4> v{std::byte{1}}; p.initialize(o,0,v); check(p.physical().view()[0]==std::byte{1}); check(p.physical().view()[8]==std::byte{0}); rejects([&]{p.define_object(o);}); rejects([&]{p.declare_object(x,f);}); std::cout<<"V7_G_SHM_CONTRACT_PASS\n"; }
