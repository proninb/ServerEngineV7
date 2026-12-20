#include "../server_engine/source_compiler/source_context.hpp"
#include "diagnostics/diagnostic_formatter.hpp"
#include <chrono>
#include <iostream>
#include <sstream>
#include <atomic>
#include <thread>
#include <charconv>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif
using namespace se7::source;
namespace fs=std::filesystem;
using clock_type=std::chrono::steady_clock;
static fs::path utf8_path(std::string_view s){return fs::path(std::u8string(s.begin(),s.end()));}
static double ms(clock_type::time_point t){return std::chrono::duration<double,std::milli>(clock_type::now()-t).count();}
static uint64_t peak(){
#ifdef _WIN32
 PROCESS_MEMORY_COUNTERS p{};p.cb=sizeof(p);return GetProcessMemoryInfo(GetCurrentProcess(),&p,sizeof(p))?p.PeakWorkingSetSize:0;
#else
 rusage r{};return getrusage(RUSAGE_SELF,&r)==0?uint64_t(r.ru_maxrss)*1024:0;
#endif
}
// Fingerprinting is a separate correctness run, never included in performance comparisons.
struct entry_result {uint64_t count{}, fingerprint=14695981039346656037ull;std::string error;};
static void mix_byte(uint64_t& h,unsigned char b){h^=b;h*=1099511628211ull;}
static void mix_number(uint64_t& h,uint64_t n){for(unsigned i=0;i<8;++i){mix_byte(h,static_cast<unsigned char>(n));n>>=8;}}
template<class Element> static void mix_element(uint64_t& h,const Element& t){
 mix_number(h,static_cast<unsigned>(t.kind));mix_number(h,t.file);mix_number(h,t.source);
 mix_number(h,t.offset);mix_number(h,t.length);mix_number(h,t.order);mix_number(h,t.text.size());
 for(unsigned char b:t.text)mix_byte(h,b);
}
int main(int argc,char** argv){try{
 if(argc<3||argc>5)throw std::runtime_error("usage: source_qualification catalog.txt entries.txt [workers] [--fingerprint]");
 unsigned requested=1;
 if(argc>=4){std::string_view s(argv[3]);auto r=std::from_chars(s.data(),s.data()+s.size(),requested);if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!requested||requested>256)throw std::runtime_error("workers must be 1..256");}
 const bool fingerprint=argc==5&&std::string_view(argv[4])=="--fingerprint";
 if(argc==5&&!fingerprint)throw std::runtime_error("unknown qualification option");
 source_store store;se7::flat_index<fs::path,uint32_t> ids;std::vector<uint32_t> entries;uint64_t bytes=0;auto start=clock_type::now();
 auto read=[&](const char* path,auto fn){std::ifstream in(path);if(!in)throw std::runtime_error("cannot open list");std::string line;while(std::getline(in,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(!line.empty())fn(fs::weakly_canonical(utf8_path(line)));}};
 read(argv[1],[&](const fs::path& p){if(ids.contains(p))return;auto id=static_cast<uint32_t>(ids.size()+1);bytes+=store.load(id,p).bytes->size();ids.emplace(p,id);});store.seal();
 read(argv[2],[&](const fs::path& p){entries.push_back(ids.at(p));});if(entries.empty()||entries.size()>UINT32_MAX)throw std::runtime_error("invalid entries");
 const auto workers=std::min<size_t>(requested,entries.size());
 std::cout<<"files="<<ids.size()<<" bytes="<<bytes<<" entries="<<entries.size()<<" load_ms="<<ms(start)<<" workers="<<workers<<std::endl;
 // Preserve the same resolution rules as the baseline. The sealed catalog is read-only.
 const auto& catalog=ids;
 auto resolve=[&](const snapshot& from,std::string_view name,bool angle)->uint32_t{
  auto path=utf8_path(name);
  if(!angle){auto i=catalog.find(fs::weakly_canonical(from.path.parent_path()/path));if(i!=catalog.end())return i->second;}
  uint32_t match=0;auto b=path.generic_string();
  for(const auto& [p,id]:catalog){auto a=p.generic_string();if(a==b||(a.size()>b.size()&&a.ends_with("/"+b))){if(match)return 0;match=id;}}
  return match;
 };
 std::vector<entry_result> results(entries.size());std::atomic<size_t> next{};
 auto worker=[&](){
  for(;;){
   const auto i=next.fetch_add(1,std::memory_order_relaxed);if(i>=entries.size())return;
   auto& result=results[i];cw::server::diagnostic_collection d;
   try{
    compilation_context c(store,entries[i],static_cast<uint32_t>(i+1),1,resolve,d,{});
    if(fingerprint){for(;;){auto t=c.next();if(t.kind==token_kind::end)break;mix_element(result.fingerprint,t);++result.count;}}
    else while(c.next().kind!=token_kind::end)++result.count;
    if(d.has_errors())throw std::runtime_error("preprocessing diagnostics");
   }catch(const std::exception& e){
    std::ostringstream out;cw::server::format_diagnostics(out,d);out<<e.what();result.error=out.str();
   }catch(...){result.error="unknown preprocessing failure";}
  }
 };
 start=clock_type::now();
 if(workers==1)worker();else {std::vector<std::jthread> pool;pool.reserve(workers);for(size_t i=0;i<workers;++i)pool.emplace_back(worker);}
 const auto preprocess_ms=ms(start);uint64_t tokens=0;bool ok=true;
 // Reporting follows project order, not worker completion order.
 for(size_t i=0;i<entries.size();++i){
  const auto& r=results[i];tokens+=r.count;
  std::cout<<"entry="<<store.get(entries[i]).path.string()<<" tokens="<<r.count;
  if(fingerprint)std::cout<<" fingerprint="<<std::hex<<r.fingerprint<<std::dec;
  std::cout<<'\n';
  if(!r.error.empty()){ok=false;std::cout<<"FAIL "<<r.error<<'\n';}
 }
 std::cout<<(ok?"QUALIFICATION_PASS":"QUALIFICATION_FAIL")<<" tokens="<<tokens<<" preprocess_ms="<<preprocess_ms<<" peak_rss_bytes="<<peak()<<std::endl;
 return ok?0:2;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 3;}}
