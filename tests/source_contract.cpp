#include "../server_engine/source_compiler/source_context.hpp"
#include <iostream>
using namespace se7::source;
void check(bool b) { if(!b) throw std::runtime_error("source contract"); }
int main() {
 auto path=std::filesystem::current_path()/"source-contract-input.h";
 { std::ofstream f(path,std::ios::binary); f<<"// hi\r\nstruct A { float SP; }; /* ok */ x->y += 1e-3; \"bad"; }
 source_store store; auto& s=store.load(1,path); std::filesystem::remove(path); check(store.load(1,path).bytes==s.bytes); store.seal(); check(store.size()==1);
 cw::server::diagnostic_collection a,b; source_context x(1,10,s,a,{}),y(2,20,s,b,{});
 check(x.peek().text=="struct" && x.next().offset==7); check(y.next().text=="struct"); check(x.next().text=="A");
 bool arrow=false,number=false; for(;;) { auto t=x.next(); if(t.kind==token_kind::end) break; arrow|=t.text=="->"; number|=t.text=="1e-3"; }
 check(arrow&&number&&a.records().size()==1&&a.records()[0].id.value()==2017&&a.records()[0].location.source==1&&b.empty());
 check(x.next().kind==token_kind::end); check(y.next().text=="A");
 std::cout<<"SOURCE_MANAGER_CONTRACT_PASS\n";
}
