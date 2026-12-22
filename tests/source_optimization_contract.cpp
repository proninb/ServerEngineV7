#include "../server_engine/source_compiler/source_context.hpp"
#include <iostream>
#include <future>
#include <sstream>
using namespace se7::source;
static void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
static std::string consume(compilation_context& c){std::string out;for(;;){auto t=c.next();if(t.kind==token_kind::end)return out;out.append(t.text);out+=' ';}}
int main(){
 source_store store;
 auto add=[&](uint32_t id,std::string bytes){
  auto path=std::filesystem::current_path()/("optimization-"+std::to_string(id)+".h");
  {std::ofstream out(path,std::ios::binary);out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));}
  const auto& s=store.load(id,path);std::filesystem::remove(path);check(*s.bytes==bytes,"binary read");
 };
 add(1,"");add(2,std::string("A\0B",3));
 add(3,"#define TYPE\nTYPE ordinary_identifier_that_does_not_fit_sso\n#ifdef TYPE\nactive\n#endif //TYPE\n#undef TYPE\n#if TYPE\nwrong\n#endif\n");
 add(5,"#include \"include.h\"\nend_marker\n");
 add(6,"included_identifier\n");
 store.seal();
 check(store.get(1).bytes->empty(),"empty file");
 cursor embedded(store.get(2));check(embedded.next().text=="A"&&embedded.next().kind==token_kind::invalid&&embedded.next().text=="B","embedded NUL");
 const std::string ops="<=> <<= >>= ... ->* ## :: -> ++ -- << >> <= >= == != && || += -= *= /= %= &= |= ^= .*";
 snapshot opdata{0,{},std::make_shared<const std::string>(ops)};cursor op(opdata);
 std::istringstream expected(ops);std::string word;
 while(expected>>word){auto t=op.next();check(t.kind==token_kind::punctuation&&t.text==word,"operator maximal munch");}
 check(op.next().kind==token_kind::end,"operator end");
 auto resolver=[](const snapshot&,std::string_view name,bool)->uint32_t{return name=="include.h"?6:0;};
 cw::server::diagnostic_collection d;
 compilation_context c(store,3,1,1,resolver,d,{});
 auto type=c.next(),raw=c.next();
 check(type.text=="TYPE"&&raw.text.data()==store.get(3).bytes->data()+raw.offset,"raw source");
 check(consume(c)=="active ","directive state");
 compilation_context inc(store,5,3,1,resolver,d,{});
 auto from_include=inc.next();check(from_include.file==6&&from_include.source==2,"include provenance");
 check(consume(inc)=="end_marker ","include lifetime");
 auto worker=[&](uint32_t rank){
  cw::server::diagnostic_collection local;
  compilation_context ctx(store,3,rank,1,resolver,local,{});
  auto first=ctx.next();check(first.text=="TYPE"&&(first.order>>32)==rank,"independent context rank");
  auto rest=consume(ctx);check(local.empty(),"worker diagnostics");return rest;
 };
 auto a=std::async(std::launch::async,worker,6u),b=std::async(std::launch::async,worker,7u);
 check(a.get()==b.get(),"parallel context consistency");
 std::cout<<"SOURCE_OPTIMIZATION_CONTRACT_PASS\n";
}
