#include "server_engine/model/model.hpp"
#include <array>
#include <iostream>
using namespace se7;
void check(bool b) { if(!b) throw std::runtime_error("contract"); }
template<class F> void rejects(F f) { try { f(); } catch(const std::invalid_argument&) { return; } throw std::runtime_error("expected rejection"); }
int main() { project_model p; auto root=p.who(0,"project",kind::project); auto f=p.declare_type(p.who(root,"float",kind::type),type_kind::primitive); p.complete_type(f,{4,4}); auto bw=p.who(root,"BLOCK",kind::type); auto b=p.declare_type(bw,type_kind::structure); auto x=p.who(root,"B1",kind::object); auto o=p.declare_object(x,b); rejects([&]{p.define_object(o);}); check(p.physical().view().empty()); p.complete_type(b,{8,4},{{p.who(bw,"SP",kind::member),f,0},{p.who(bw,"PV",kind::member),f,4}}); p.define_object(o); auto o2=p.declare_object(p.who(root,"B2",kind::object),b); p.define_object(o2); check(p.declare_object(x,b)==o); check(p.semantic().objects[o2].storage.offset==8); check(p.physical().view().size()==16); std::array<std::byte,4> v{std::byte{1}}; p.initialize(o,0,v); check(p.physical().view()[0]==std::byte{1}); check(p.physical().view()[8]==std::byte{0}); rejects([&]{p.define_object(o);}); rejects([&]{p.declare_object(x,f);}); std::cout<<"V7_G_SHM_CONTRACT_PASS\n"; }
