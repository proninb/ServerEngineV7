#include "../server_engine/source_compiler/project_context.hpp"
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
static uint64_t private_peak(){
#ifdef _WIN32
 PROCESS_MEMORY_COUNTERS_EX p{};p.cb=sizeof(p);return GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p),sizeof(p))?p.PeakPagefileUsage:0;
#else
 return 0;
#endif
}
static uint64_t peak(){
#ifdef _WIN32
 PROCESS_MEMORY_COUNTERS p{};p.cb=sizeof(p);return GetProcessMemoryInfo(GetCurrentProcess(),&p,sizeof(p))?p.PeakWorkingSetSize:0;
#else
 rusage r{};return getrusage(RUSAGE_SELF,&r)==0?uint64_t(r.ru_maxrss)*1024:0;
#endif
}
int main(int argc,char** argv){try{
 if(argc!=3)throw std::runtime_error("usage: v7_header_audit catalog.txt entries.txt");
 source_store store;se7::flat_index<fs::path,uint32_t> ids;std::vector<uint32_t> entries;uint64_t bytes=0;auto start=clock_type::now();
 auto read=[&](const char* path,auto fn){std::ifstream in(path);if(!in)throw std::runtime_error("cannot open list");std::string line;while(std::getline(in,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(!line.empty())fn(fs::weakly_canonical(utf8_path(line)));}};
 read(argv[1],[&](const fs::path& p){if(ids.contains(p))return;auto id=static_cast<uint32_t>(ids.size()+1);bytes+=store.load(id,p).bytes->size();ids.emplace(p,id);});store.seal();
 read(argv[2],[&](const fs::path& p){entries.push_back(ids.at(p));});if(entries.empty()||entries.size()>UINT32_MAX)throw std::runtime_error("invalid entries");

 std::cout<<"files="<<ids.size()<<" bytes="<<bytes<<" entries="<<entries.size()<<" load_ms="<<ms(start)<<std::endl;
 // Preserve the same resolution rules as the baseline. The sealed catalog is read-only.
 const auto& catalog=ids;
 auto resolve=[&](const snapshot& from,std::string_view name,bool angle)->uint32_t{
  auto path=utf8_path(name);
  if(!angle){auto i=catalog.find(fs::weakly_canonical(from.path.parent_path()/path));if(i!=catalog.end())return i->second;}
  uint32_t match=0;auto b=path.generic_string();
  for(const auto& [p,id]:catalog){auto a=p.generic_string();if(a==b||(a.size()>b.size()&&a.ends_with("/"+b))){if(match)return 0;match=id;}}
  return match;
 };
 se7::project_model model;auto scope=model.who(0,"project",se7::kind::project);
 se7::project_source_compiler compiler(model,store,scope);
 size_t passed=0;double parse_ms=0;
 for(size_t i=0;i<entries.size();++i){
  cw::server::diagnostic_collection d;auto t=clock_type::now();
  bool ok=compiler.compile(entries[i],resolve,d);auto elapsed=ms(t);parse_ms+=elapsed;
  std::cout<<"entry="<<i+1<<" path="<<store.get(entries[i]).path.string()<<" status="<<(ok?"PASS":"FAIL")<<" parse_ms="<<elapsed<<'\n';
  cw::server::format_diagnostics(std::cout,d);if(!ok)break;++passed;
 }
 const auto& g=model.semantic();size_t complete=0,records=0;for(size_t i=1;i<g.types.size();++i){const auto& t=g.types[i];if(t.complete){++complete;if(t.category==se7::type_kind::structure||t.category==se7::type_kind::class_type||t.category==se7::type_kind::union_type)++records;}}
 size_t members=0,bindings=0,writes=0; for(const auto& t:g.types)members+=t.members.size(); for(const auto& x:g.default_bindings)bindings+=x.second.size(); for(const auto& x:g.construction_writes)writes+=x.second.size();
 std::cout<<"members="<<members<<" bindings="<<bindings<<" writes="<<writes<<" peak_commit_bytes="<<private_peak()<<'\n';
 std::cout<<"passed_entries="<<passed<<" total_entries="<<entries.size()<<" complete_types="<<complete<<" record_types="<<records<<" objects="<<g.objects.size()-1<<" links="<<g.links.size()<<" shm_bytes="<<model.physical().view().size()<<" parse_ms="<<parse_ms<<" peak_rss_bytes="<<peak()<<'\n';
#ifdef SE7_OWNERSHIP_AUDIT
 se7::ownership::report(std::cout);
#endif
#ifdef SE7_PHASE_PROFILE
 se7::ownership::report_phases(std::cout);
#endif
 std::cout<<(passed==entries.size()?"HEADER_AUDIT_PASS_SCOPED":"HEADER_AUDIT_BLOCKED")<<std::endl;return passed==entries.size()?0:2;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 3;}}
