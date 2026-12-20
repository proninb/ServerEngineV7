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
 add(3,"/* leading comment */ #define TYPE float\r\n#define MEMBER TYPE SP\n"
       "#define CAT(a,b) a ## b\n#define STR(a) #a\n"
       "MEMBER ordinary_identifier_that_does_not_fit_sso\nCAT(very_long_,name) STR(TYPE + 1)\n"
       "#undef TYPE\n#define TYPE int\nMEMBER\n"
       "ordinary # not_directive\n/* multi\nline */ #define FLAG 1\n#if FLAG\nactive\n#endif\n");
 add(4,"#define F(a) old a\nF\n#undef F\n#define F(a) replacement a\n(9) F(10)\n");
 add(5,"#include \"include.h\"\nend_marker\n");
 add(6,"included_identifier\n");
 add(7,"#define R (R)\n#define EMPTY\n#define CAT(a,b) a ## b\n#define F(a) a+a\n"
       "R EMPTY CAT(,abc) CAT(def,) F(F(2))\n");
 std::string longline;for(int i=0;i<20000;++i)longline+="int a; ";longline+="\n#define X 7\nX\n";add(8,longline);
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
 auto type=c.next(),member=c.next(),raw=c.next(),paste=c.next(),string=c.next();
 check(type.text=="float"&&member.text=="SP"&&type.spelling&&member.spelling,"macro definition owner");
 check(raw.text=="ordinary_identifier_that_does_not_fit_sso"&&!raw.spelling&&raw.text.data()==store.get(3).bytes->data()+raw.offset,"zero copy source span");
 check(paste.text=="very_long_name"&&paste.spelling&&string.text=="\"TYPE + 1\""&&string.spelling,"generated spelling owners");
 check(consume(c)=="int SP ordinary # not_directive active ","directive state");
 check(type.text=="float"&&member.text=="SP"&&paste.text=="very_long_name"&&string.text=="\"TYPE + 1\"","owner after undef/redefine");
 check(d.empty(),"diagnostics");
 compilation_context redef(store,4,2,1,resolver,d,{});
 check(consume(redef)=="old 9 replacement 10 ","definition selected before pull crosses directive");
 compilation_context inc(store,5,3,1,resolver,d,{});
 auto from_include=inc.next();check(from_include.file==6&&from_include.source==2,"include provenance");
 check(consume(inc)=="end_marker "&&from_include.text=="included_identifier"&&from_include.text.data()==store.get(6).bytes->data()+from_include.offset,"include lifetime");
 compilation_context nested(store,7,4,1,resolver,d,{});
 check(consume(nested)=="( R ) abc def 2 + 2 + 2 + 2 ","recursion, paste and argument prescan");
 compilation_context line(store,8,5,1,resolver,d,{});
 uint64_t count=0;for(;;){auto t=line.next();if(t.kind==token_kind::end)break;++count;check(t.order==(uint64_t(5)<<32)+count,"emission order");if(count==60001)check(t.text=="7","directive after long line");}
 check(count==60001&&d.empty(),"long line");
 auto worker=[&](uint32_t rank){
  cw::server::diagnostic_collection local;
  compilation_context ctx(store,3,rank,1,resolver,local,{});
  auto first=ctx.next();check(first.text=="float"&&(first.order>>32)==rank,"independent context rank");
  auto rest=consume(ctx);check(local.empty(),"worker diagnostics");return rest;
 };
 auto a=std::async(std::launch::async,worker,6u),b=std::async(std::launch::async,worker,7u);
 check(a.get()==b.get(),"parallel context consistency");
 std::cout<<"SOURCE_OPTIMIZATION_CONTRACT_PASS\n";
}
