#include "server_engine/runtime/graph_storage.hpp"
#include "server_engine/runtime/runtime_query.hpp"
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
void runtime_graph_view_contract() {
 using namespace se7::runtime;
 const std::array<index,3> locations{0,1,2};
 cw::server::diagnostic_collection diagnostics;
 graph_storage types(diagnostics);
 const auto first_type=types.declare_type(1);
 const auto second_type=types.declare_type(2);
 const std::array<object_record,3> objects{{{},{first_type,object_record::live_bit},{second_type,object_record::live_bit}}};
 const std::array<range,2> member_ranges{{{0,1},{1,1}}};
 const std::array<member_record,2> members{{{1,second_type,0},{2,first_type,4}}};
 const std::array<uint64_t,3> placements{0,4,8};
 const std::array<static_connection,2> connections{{{},{4,8}}};
 const std::array<range,3> child_ranges{{{0,1},{1,1},{2,0}}};
 const std::array<index,2> children{1,2};
 std::array<std::byte,12> shm{};
 shm[8]=std::byte{42};
 const graph_view view{locations,objects,member_ranges,members,placements,
                       connections,child_ranges,children,shm};
 const auto object=view.where(2);
 check(object==2 && view.object_type(object)==second_type);
 check(view.member(1,0).offset==4);
 check(view.object_offset(object)==8);
 check(view.children_of(1).front()==object);
 check(view.read(view.connection(1).source,4).front()==std::byte{42});
}
void runtime_graph_storage_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage storage(diagnostics);
 const auto integer=storage.intrinsic(intrinsic_type::signed_int);
 const auto forward=storage.declare_type(7,named_type_kind::class_type);
 const auto pointer=storage.derive(forward,derived_type_kind::pointer);
 check(pointer==storage.derive(forward,derived_type_kind::pointer));
 check(storage.layout_of(pointer).size==8);
 check(!storage.layout_of(forward).size);
 const auto wide_intrinsic=storage.intrinsic(intrinsic_type::double_type);
 const std::array forward_fields{member_record{1,integer,0},member_record{2,wide_intrinsic,0}};
 {
  graph_storage::record_writer writer(storage,forward);
  check(writer.append(forward_fields[0]));
  check(writer.count()==1 && !storage.layout_of(forward).size);
  check(writer.append(forward_fields[1]) && writer.finish());
 }
 check(storage.layout_of(forward).size==16);
 check(storage.view().member(storage.named_slot(forward),1).offset==8);
 const auto variant=storage.declare_type(8,named_type_kind::union_type);
 storage.complete_record(variant,forward_fields);
 check(storage.layout_of(variant).size==8);
 check(storage.view().member(storage.named_slot(variant),1).offset==0);
 const auto enumeration=storage.declare_type(9,named_type_kind::enumeration);
 storage.complete_enum(enumeration,intrinsic_type::unsigned_short);
 check(storage.layout_of(enumeration).size==2);
 const auto retry=storage.declare_type(10);
 const std::array invalid_fields{member_record{1,integer,0},member_record{2,retry,0}};
 check(!storage.complete_record(retry,invalid_fields) && diagnostics.has_errors());
 storage.complete_record(retry,std::span{forward_fields}.first(1),1);
 check(storage.layout_of(retry).alignment==1);
 const auto array=storage.derive(integer,derived_type_kind::bounded_array,3);
 check(storage.layout_of(array).size==12);
 const std::array fields{member_record{2,integer,4}};
 const std::array bases{base_record{integer,0}};
 const auto record=storage.add_type(2,{8,4},fields,bases);
 const auto wide=storage.add_type(3,{8,8});
 const auto reference=storage.derive(integer,derived_type_kind::lvalue_reference);
 const auto qualified_reference=storage.derive(reference,derived_type_kind::const_qualified);
 check(!storage.derive(qualified_reference,derived_type_kind::pointer));
 check(!storage.derive(reference,derived_type_kind::bounded_array,10));
 check(!storage.derive(storage.intrinsic(intrinsic_type::void_type),derived_type_kind::lvalue_reference));
 const auto plain_base=storage.declare_type(11);
 const auto poly_base=storage.declare_type(12);
 const auto child=storage.declare_type(13);
 storage.complete_record(plain_base,std::span{forward_fields}.first(1));
 storage.complete_record(poly_base,{},8,{},true);
 const std::array inheritance{plain_base,poly_base};
 storage.complete_record(child,std::span{forward_fields}.first(1),8,inheritance,true);
 const auto child_slot=storage.named_slot(child);
 const auto published=storage.view();
 check(published.named(child).abi.size==16);
 check(published.bases_of(child_slot)[0].offset==8 && published.bases_of(child_slot)[1].offset==0);
 check(published.member(child_slot,0).offset==12 && published.derived(pointer).child==forward);
 const auto first=storage.add_object(4,integer);
 check(storage.prepare_initialization(wide));
 const auto second=storage.add_object(5,wide);
 check(storage.prepare_initialization(record));
 const auto third=storage.add_object(6,record,{},first);
 check(storage.finish_object_tree());
 check(!storage.add_object(6,record));
 const auto view=storage.view();
 check(view.where(2)==storage.named_slot(record) && view.where(6)==third);
 check(view.object_type(third)==record);
 check(view.member(storage.named_slot(record),0).offset==4);
 check(storage.bases_of(record).front().type==integer);
 check(view.object_offset(first)==0 && view.object_offset(second)==8);
 check(view.object_offset(third)==16 && view.shm.size()==24);
 check(view.objects[third].live());
 check(view.children_of(0).size()==2 && view.children_of(0)[1]==second);
 check(view.children_of(first).size()==1 && view.children_of(first)[0]==third);
 check(view.children_of(third).empty());
 check(view.named_at(storage.named_slot(record)).abi.size==8);
 check(std::ranges::all_of(view.read(view.object_offset(third),8),
                           [](std::byte value){return value==std::byte{};}));
 const auto oversized=storage.derive(integer,derived_type_kind::bounded_array,UINT32_MAX);
 const auto overflow_record=storage.declare_type(14);
 const std::array oversized_field{member_record{1,oversized,0}};
 const auto count=diagnostics.records().size();
 check(!storage.complete_record(overflow_record,oversized_field));
 check(storage.exhausted() && diagnostics.records().size()==count+1);
 check(!storage.add_object(15,integer) && storage.view().where(15)==0);
}
void runtime_graph_diagnostics_contract() {
 using namespace se7::runtime;
 using namespace cw::server;
 diagnostic_collection diagnostics;
 const auto motor=diagnostics.add_source("Motor.h","// Motor\nstruct Motor {};\n");
 const auto device=diagnostics.add_source("Device.h","struct Motor {};\n");
 graph_storage graph(diagnostics,operation_id{37},[&](se7::source_ref at) {
  auto location=diagnostics.locate(at.source==4 ? motor : device,at.offset,1);
  location.source=at.source;
  return location;
 });
 const auto type=graph.declare_type(1,named_type_kind::structure,{5,7});
 check(graph.complete_record(type,{},8,{},false,{5,7}));
 check(!diagnostics.has_errors());
 check(!graph.complete_record(type,{},8,{},false,{4,16}));
 const auto& conflict=diagnostics.records().front();
 check(conflict.id==cw::server::diagnostics::project_type_redefinition.id);
 check(conflict.severity==diagnostic_severity::error && conflict.operation.value()==37);
 check(conflict.location.source==4 && conflict.location.file_id==motor &&
       conflict.location.line==2 && conflict.location.column==8);
 check(conflict.related.size()==1 && conflict.related.front().location.file_id==device &&
       conflict.related.front().location.line==1 && conflict.related.front().location.column==8);
 const auto reference=graph.derive(graph.intrinsic(intrinsic_type::signed_int),derived_type_kind::lvalue_reference);
 check(!graph.derive(reference,derived_type_kind::pointer,0,{4,16}));
 check(diagnostics.records().back().id==cw::server::diagnostics::project_pointer_to_reference.id);
 check(diagnostics.records().back().message=="Pointer to reference is not allowed");
 check(diagnostics.has_errors());
}
void runtime_default_construction_contract() {
 using namespace se7::runtime;
 using cw::server::construction_kind;
 using cw::server::construction_value;
 cw::server::diagnostic_collection diagnostics;
 graph_storage storage(diagnostics);
 const auto integer=storage.intrinsic(intrinsic_type::signed_int);
 const std::array field{member_record{1,integer,0}};
 const auto base=storage.declare_type(1);
 const auto child=storage.declare_type(2);
 check(storage.complete_record(base,field));
 const std::array bases{base};
 check(storage.complete_record(child,field,8,bases));
 const auto literal=[](std::uint64_t value) {
  return construction_value::constant(construction_kind::signed_integer,value);
 };
 const std::array invalid{default_initializer{0,literal(99),{}},default_initializer{2,literal(1),{}}};
 check(!storage.set_defaults(base,invalid));
 const std::array base_defaults{default_initializer{0,literal(0x1234),{}}};
 const std::array child_defaults{default_initializer{0,literal(0x56),{}}};
 check(storage.set_defaults(base,base_defaults));
 check(storage.set_defaults(child,child_defaults));
 const auto array=storage.derive(child,derived_type_kind::bounded_array,2);
 check(storage.prepare_initialization(array));
 check(!storage.set_defaults(child,child_defaults));
 check(storage.prepare_initialization(array));
 const auto object=storage.add_object(3,array);
 const auto view=storage.view();
 const std::array expected{std::byte{0x34},std::byte{0x12},std::byte{},std::byte{},
                           std::byte{0x56},std::byte{},std::byte{},std::byte{}};
 check(std::ranges::equal(view.read(view.object_offset(object),8),expected));
 check(std::ranges::equal(view.read(view.object_offset(object)+8,8),expected));
 check(!storage.set_defaults(child,child_defaults));
}
void runtime_copy_and_bind_contract() {
 using namespace se7::runtime;
 using cw::server::construction_kind;
 using cw::server::construction_value;
 cw::server::diagnostic_collection diagnostics;
 graph_storage storage(diagnostics);
 const auto integer=storage.intrinsic(intrinsic_type::signed_int);
 const auto pointer=storage.derive(integer,derived_type_kind::pointer);
 const auto owner=storage.declare_type(1);
 const std::array fields{member_record{1,integer,0},member_record{2,integer,0},member_record{3,pointer,0}};
 check(storage.complete_record(owner,fields));
 const auto constant=[](unsigned bits) {
  return construction_value::constant(construction_kind::signed_integer,bits);
 };
 const std::array defaults{default_initializer{0,constant(7),{}},
                           default_initializer{1,{},{},0},
                           default_initializer{0,constant(9),{}}};
 check(storage.set_defaults(owner,defaults) && storage.prepare_initialization(owner));
 const auto object=storage.add_object(2,owner);
 const auto first=storage.add_object(3,integer);
 const auto second=storage.add_object(4,integer);
 check(!storage.bind_object(object,0,first));
 const auto connection=storage.bind_object(object,2,first);
 check(connection && storage.bind_object(object,2,second)==connection);
 const auto immutable_owner=storage.derive(owner,derived_type_kind::const_qualified);
 check(storage.prepare_initialization(immutable_owner));
 const auto immutable=storage.add_object(5,immutable_owner);
 check(!storage.bind_object(immutable,2,first));
 const auto const_integer=storage.derive(integer,derived_type_kind::const_qualified);
 check(storage.prepare_initialization(const_integer));
 const auto const_target=storage.add_object(6,const_integer);
 check(!storage.bind_object(object,2,const_target));
 const std::array path{endpoint_step{endpoint_step_kind::member,2}};
 check(storage.bind_paths(object,path,second,{}, {},20,se7::runtime::binding_order{2,1,1})==connection);
 check(storage.bind_paths(object,path,first,{}, {},20,se7::runtime::binding_order{1,9,99})==connection);
 check(!storage.bind_paths(object,path,first,{}, {},21,se7::runtime::binding_order{3,1,1}));
 check(storage.bind_paths(object,path,second,{}, {},20,se7::runtime::binding_order{2,1,2})==connection);
 const auto view=storage.view();
 check(view.where(20)==connection && !view.where(21));
 const auto offset=view.object_offset(object);
 check(view.read(offset,1).front()==std::byte{9});
 check(view.read(offset+4,1).front()==std::byte{7});
 check(view.connection(connection).destination==offset+8);
 check(view.connection(connection).source==view.object_offset(second));
 check(view.read(offset+8,1).front()==static_cast<std::byte>(view.object_offset(second)+1));
 check(diagnostics.records().back().severity==cw::server::diagnostic_severity::warning);
}
void runtime_array_default_bind_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto scalar=graph.intrinsic(intrinsic_type::float_type);
 const auto sensor=graph.declare_object(1,scalar);
 const auto ref=graph.derive(scalar,derived_type_kind::lvalue_reference);
 const auto fb=graph.declare_type(2);
 const std::array fields{member_record{1,scalar,0},member_record{2,scalar,0},member_record{3,ref,0}};
 check(graph.complete_record(fb,fields));
 const auto twenty=cw::server::construction_value::constant(cw::server::construction_kind::real,0x41a00000);
 const std::array defaults{default_initializer{0,twenty,{}},
                           default_initializer{1,{},{},0},
                           default_initializer{2,{},{},{},1}};
 check(graph.set_defaults(fb,defaults));
 const auto array=graph.derive(fb,derived_type_kind::bounded_array,1000);
 check(graph.prepare_initialization(array));
 const auto motors=graph.add_object(3,array);
 check(!graph.view().objects[sensor].live());
 check(graph.view().read(graph.view().object_offset(motors)+8,1).front()==std::byte{});
 check(graph.add_object(1,scalar)==sensor);
 check(graph.resolve_deferred_bindings());
 const auto view=graph.view();
 check(motors && view.static_connections.size()==1001);
 const std::array real_bytes{std::byte{0},std::byte{0},std::byte{0xa0},std::byte{0x41}};
 for (index i=0;i<1000;++i) {
  const auto offset=view.object_offset(motors)+i*16;
  check(std::ranges::equal(view.read(offset,4),real_bytes));
  check(std::ranges::equal(view.read(offset+4,4),real_bytes));
  const auto& connection=view.connection(i+1);
  check(connection.destination==offset+8 && connection.source==view.object_offset(sensor));
  check(view.read(offset+8,1).front()==static_cast<std::byte>(view.object_offset(sensor)+1));
 }
 check(diagnostics.empty());
 const auto readings=graph.derive(fb,derived_type_kind::bounded_array,2);
 check(graph.prepare_initialization(readings));
 const auto sensors=graph.add_object(4,readings);
 const std::array destination{endpoint_step{endpoint_step_kind::array_element,20},
                              endpoint_step{endpoint_step_kind::member,2}};
 const std::array source{endpoint_step{endpoint_step_kind::array_element,1},
                         endpoint_step{endpoint_step_kind::member,1}};
 const auto handle=graph.bind_paths(motors,destination,sensors,source);
 check(handle==21);
 const auto rebound=graph.view();
 check(rebound.static_connections.size()==1003);
 check(rebound.connection(handle).destination==rebound.object_offset(motors)+20*16+8);
 check(rebound.connection(handle).source==rebound.object_offset(sensors)+16+4);
 const std::array invalid{endpoint_step{endpoint_step_kind::array_element,2}};
 check(!graph.bind_paths(motors,destination,sensors,invalid));
 check(graph.view().connection(handle).source==rebound.connection(handle).source);
}
void runtime_binding_qualification_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto scalar=graph.intrinsic(intrinsic_type::float_type);
 const auto qualified=graph.derive(scalar,derived_type_kind::const_qualified);
 const auto reference=graph.derive(qualified,derived_type_kind::lvalue_reference);
 const auto sensor=graph.add_object(1,scalar);
 const auto fb=graph.declare_type(2);
 const std::array fields{member_record{1,reference,0}};
 const std::array defaults{default_initializer{0,{},{},{},1}};
 check(graph.complete_record(fb,fields));
 check(graph.set_defaults(fb,defaults) && graph.prepare_initialization(fb));
 const auto object=graph.add_object(3,fb);
 check(sensor && object && graph.view().static_connections.size()==2);
 check(graph.bind_object(object,0,sensor)==1);
 check(!diagnostics.has_errors());
}
void runtime_query_contract() {
 using namespace se7::runtime;
 std::array<std::byte,40> shm{};
 graph_view graph{};
 graph.shm=shm;
 shm[0]=std::byte{17}; // Relocatable pointer to offset 16.
 shm[8]=std::byte{0xff}; // Signed index -1, with origin -2.
 shm[22]=std::byte{42};
 shm[26]=std::byte{91};
 const std::array steps{
  dynamic_step{dynamic_step_kind::reference,2},
  dynamic_step{dynamic_step_kind::array_index,0,8,4,3,-2,1,true}
 };
 const std::array endpoints{prepared_endpoint{22,1},prepared_endpoint{0,1,steps},
                            prepared_endpoint{40,1}};
 std::array<runtime_value,3> values;
 check(getvars(graph,endpoints,values));
 check(values[0] && values[0]->front()==std::byte{42});
 check(values[1] && values[1]->front()==std::byte{42});
 check(!values[2]);
 shm[8]=std::byte{0};
 const auto moved=getvar(graph,endpoints[1]);
 check(moved && moved->front()==std::byte{91});
 shm[8]=std::byte{1};
 check(!getvar(graph,endpoints[1]));
 shm[0]=std::byte{};
 check(!getvar(graph,endpoints[1]));
 check(!getvars(graph,endpoints,std::span{values}.first(2)));
}
void runtime_endpoint_preparation_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto integer=graph.intrinsic(intrinsic_type::signed_int);
 const auto item=graph.declare_type(1);
 const std::array fields{member_record{1,integer,0}};
 check(graph.complete_record(item,fields));
 const auto literal=cw::server::construction_value::constant(cw::server::construction_kind::signed_integer,1);
 const std::array defaults{default_initializer{0,literal,{}}};
 check(graph.set_defaults(item,defaults));
 const auto array=graph.derive(item,derived_type_kind::bounded_array,2);
 const auto ref=graph.derive(array,derived_type_kind::lvalue_reference);
 const auto owner_type=graph.declare_type(2);
 const std::array owner_fields{member_record{2,ref,0}};
 check(graph.complete_record(owner_type,owner_fields));
 check(graph.prepare_initialization(array) && graph.prepare_initialization(owner_type));
 const auto array_object=graph.add_object(3,array);
 const auto index_object=graph.add_object(4,item);
 const auto owner=graph.add_object(5,owner_type);
 check(graph.bind_object(owner,0,array_object)!=0);
 const std::array index_path{endpoint_step{endpoint_step_kind::member,0}};
 const std::array path{
  endpoint_step{endpoint_step_kind::member,0},
  endpoint_step{endpoint_step_kind::dereference},
  endpoint_step{endpoint_step_kind::dynamic_index,0,index_object,index_path},
  endpoint_step{endpoint_step_kind::member,0}
 };
 std::vector<dynamic_step> steps;
 const auto prepared=graph.prepare_endpoint(owner,path,steps);
 check(prepared && steps.size()==2 && prepared->size==4);
 const auto view=graph.view();
 const auto offset=se7::runtime::resolve_endpoint(view,*prepared);
 check(offset && *offset==view.object_offset(array_object)+4);
 const auto value=getvar(view,*prepared);
 check(value && value->front()==std::byte{1});
 std::vector<dynamic_step> static_steps;
 const auto stat=graph.prepare_endpoint(index_object,index_path,static_steps);
 check(stat && static_steps.empty() && stat->offset==view.object_offset(index_object));
 const std::array bad{endpoint_step{endpoint_step_kind::dereference}};
 check(!graph.prepare_endpoint(index_object,bad,steps) && steps.empty());
}
void runtime_nested_record_writer_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto integer=graph.intrinsic(intrinsic_type::signed_int);
 const auto outer=graph.declare_type(1);
 const auto inner=graph.declare_type(2);
 const auto discarded=graph.declare_type(3);
 graph_storage::record_writer outer_writer(graph,outer);
 check(outer_writer.append({1,integer,0}));
 {
  graph_storage::record_writer inner_writer(graph,inner);
  check(inner_writer.append({2,integer,0}) && inner_writer.finish());
 }
 {
  graph_storage::record_writer abandoned(graph,discarded);
  check(abandoned.append({3,integer,0}));
 }
 check(outer_writer.append({4,inner,0}) && outer_writer.finish());
 const auto view=graph.view();
 check(view.members.size()==3 && view.named(outer).abi.size==8);
 check(view.member(graph.named_slot(outer),0).name==1);
 check(view.member(graph.named_slot(outer),1).offset==4);
 check(view.member(graph.named_slot(inner),0).name==2);
 check(!graph.layout_of(discarded).size && diagnostics.empty());
}
void runtime_semantic_lookup_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto root=graph.who(0,"Project",kind::project);
 const auto child=graph.who(root,"Branch",kind::scope);
 const auto who=graph.who(root,"Motor",kind::type);
 check(graph.who(root,"Motor",kind::type)==who);
 check(!graph.find_type(child,"Motor"));
 const auto motor=graph.declare_type(who);
 check(graph.find_type(child,"Motor")==motor);
 check(!graph.find_type(child,"Motor",false));
 const auto alias=graph.who(child,"Drive",kind::alias);
 check(graph.declare_alias(alias,motor));
 check(graph.find_type(child,"Drive",false)==motor);
 graph_storage::record_writer writer(graph,motor);
 const auto scalar=graph.intrinsic(intrinsic_type::signed_int);
 const auto member=graph.who(who,"Speed",kind::member);
 check(writer.append({graph.identities().identities[member].name,scalar,0}) && writer.finish());
 check(graph.view().named(motor).abi.size==4 && diagnostics.empty());
}
void runtime_enum_explicit_initializer_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto scope=graph.who(0,"Project",kind::project);
 const auto enum_who=graph.who(scope,"Mode",kind::type);
 const auto enumeration=graph.declare_type(enum_who,named_type_kind::enumeration);
 const auto on=graph.who(enum_who,"On",kind::constant);
 check(graph.declare_constant(on,enumeration,2));
 check(graph.complete_enum(enumeration,intrinsic_type::unsigned_short));
 const auto value=graph.find_constant(enum_who,"On");
 check(value && value->type==enumeration && value->value==2);
 check(!graph.find_constant(scope,"On"));
 check(!graph.declare_constant(on,enumeration,3));
 const auto who=graph.who(scope,"OperatingMode",kind::object);
 const std::array literal{static_cast<std::byte>(value->value),std::byte{0}};
 const std::array invalid{explicit_write{1,literal,{}}};
 check(graph.prepare_initialization(enumeration));
 check(!graph.add_object(who,enumeration,{},0,invalid));
 check(!graph.view().where(who) && graph.view().shm.empty());
 const std::array writes{explicit_write{0,literal,{}}};
 const auto object=graph.add_object(who,enumeration,{},0,writes);
 check(object && std::ranges::equal(graph.view().read(graph.view().object_offset(object),2),literal));
}
void runtime_explicit_binding_override_contract() {
 using namespace se7::runtime;
 cw::server::diagnostic_collection diagnostics;
 graph_storage graph(diagnostics);
 const auto integer=graph.intrinsic(intrinsic_type::signed_int);
 const auto sensor1=graph.declare_object(1,integer);
 const auto sensor2=graph.declare_object(2,integer);
 const auto motor=graph.declare_type(3);
 const auto reference=graph.derive(integer,derived_type_kind::lvalue_reference);
 const std::array fields{member_record{1,reference,0}};
 const std::array defaults{default_initializer{0,{},{},{},1}};
 check(graph.complete_record(motor,fields) && graph.set_defaults(motor,defaults));
 check(graph.prepare_initialization(motor));
 const std::array path{endpoint_step{endpoint_step_kind::member,0}};
 const std::array bytes{std::byte{42}};
 const std::array invalid{explicit_write{0,bytes,{},path}};
 check(!graph.add_object(4,motor,{},0,invalid));
 check(!graph.view().where(4) && graph.view().shm.empty());
 const std::array overrides{explicit_binding{path,2,{}}};
 const auto object=graph.add_object(4,motor,{},0,{},overrides);
 check(object && graph.view().static_connections.size()==2);
 check(graph.add_object(2,integer)==sensor2);
 check(graph.resolve_deferred_bindings());
 const auto view=graph.view();
 const auto destination=view.object_offset(object);
 check(!view.objects[sensor1].live());
 check(view.connection(1).destination==destination);
 check(view.connection(1).source==view.object_offset(sensor2));
 check(view.read(destination,1).front()==static_cast<std::byte>(view.object_offset(sensor2)+1));
}
int main() { runtime_explicit_binding_override_contract(); runtime_enum_explicit_initializer_contract(); runtime_semantic_lookup_contract(); runtime_nested_record_writer_contract(); runtime_endpoint_preparation_contract(); runtime_query_contract(); runtime_binding_qualification_contract(); runtime_array_default_bind_contract(); runtime_copy_and_bind_contract(); runtime_default_construction_contract(); runtime_graph_diagnostics_contract(); runtime_graph_storage_contract(); runtime_graph_view_contract(); binding_copy_measurement(); dynamic_binding_contract(); concurrent_initialization_contract(); initialization_decision_contract(); construction_scale_contract(); project_source_contract(); binding_contract(); binding_order_contract(); abi_contract(); construction_contract(); project_model p; auto root=p.who(0,"project",kind::project); auto f=p.declare_type(p.who(root,"float",kind::type),type_kind::primitive); p.complete_type(f,{4,4}); auto bw=p.who(root,"BLOCK",kind::type); auto b=p.declare_type(bw,type_kind::structure); auto x=p.who(root,"B1",kind::object); auto o=p.declare_object(x,b); rejects([&]{p.define_object(o);}); check(p.physical().view().empty()); p.complete_type(b,{8,4},{{p.who(bw,"SP",kind::member),f,0},{p.who(bw,"PV",kind::member),f,4}}); p.define_object(o); auto o2=p.declare_object(p.who(root,"B2",kind::object),b); p.define_object(o2); check(p.declare_object(x,b)==o); check(p.semantic().objects[o2].storage.offset==8); check(p.physical().view().size()==16); std::array<std::byte,4> v{std::byte{1}}; p.initialize(o,0,v); check(p.physical().view()[0]==std::byte{1}); check(p.physical().view()[8]==std::byte{0}); rejects([&]{p.define_object(o);}); rejects([&]{p.declare_object(x,f);}); std::cout<<"V7_G_SHM_CONTRACT_PASS\n"; }
