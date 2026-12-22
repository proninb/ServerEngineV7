#include "cursor_reference.hpp"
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
static uint64_t thread_cycles(){
#ifdef _WIN32
 ULONG64 cycles{};
 return QueryThreadCycleTime(GetCurrentThread(),&cycles)?cycles:0;
#else
 return 0;
#endif
}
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
template<class Input,class Skip,class Record>
static std::size_t scan_records(Input& input,Skip skip,Record record) {
 std::size_t records=0;
 auto token=input.next();
 while(token.kind!=token_kind::end) {
  const auto opening=token.offset;
  if(token.text!="struct" && token.text!="class" && token.text!="union") {
   token=input.next();
   continue;
  }
  token=input.next();
  if(token.kind!=token_kind::identifier) continue;
  token=input.next();
  if(token.text==":") {
   do {token=input.next();}
   while(token.kind!=token_kind::end && token.text!="{" && token.text!=";");
  }
  if(token.text!="{") continue;
  if(!skip(input)) throw std::runtime_error("unterminated record body");
  record(opening);
  ++records;
  token=input.next();
 }
 return records;
}

static auto skip_tokens=[](auto& input) {
 std::size_t depth=1;
 while(depth) {
  const auto part=input.next();
  if(part.kind==token_kind::end) return false;
  if(part.text=="{") ++depth;
  else if(part.text=="}") --depth;
 }
 return true;
};

static auto ignore_record=[](uint32_t){};

int main(int argc,char** argv){try{
 if(argc!=3 && argc!=4)
  throw std::runtime_error("usage: v7_header_audit catalog.txt entries.txt [bytes|delimiters|cursor|raw-records|direct-records|cursor-parity|preprocessor|minimal|counts]");
 const std::string_view mode=argc==4 ? argv[3] : "full";
 if(mode!="full" && mode!="bytes" && mode!="delimiters" && mode!="cursor" &&
    mode!="preprocessor" && mode!="minimal" && mode!="counts" &&
    mode!="raw-records" && mode!="direct-records" && mode!="cursor-parity")
  throw std::runtime_error("unknown header audit mode");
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
 if(mode!="full") {
  directive_state state;
  cw::server::diagnostic_collection diagnostics;
  std::size_t records=0;
  std::uint64_t expanded_tokens=0;
  const auto walk=[&](bool minimal) {
   uint32_t rank=0;
   for(auto file:entries) {
    compilation_context input(store,file,++rank,1,resolve,diagnostics,{},&state);
    if(minimal) records+=scan_records(input,skip_tokens,ignore_record);
    else if(mode=="counts") {
     while(input.next().kind!=token_kind::end) ++expanded_tokens;
    } else while(input.next().kind!=token_kind::end) {}
   }
  };
  const bool raw=mode=="bytes" || mode=="delimiters" || mode=="cursor" ||
                 mode=="raw-records" || mode=="direct-records" || mode=="cursor-parity";
  // Discover identical file occurrences outside the timed raw pass.
  if(raw) walk(false);
  uint64_t result=0;
  const auto initial_cycles=thread_cycles();
  const auto started=clock_type::now();
  if(mode=="bytes") {
   for(auto file:state.occurrence_files)
    for(unsigned char byte:*store.get(file).bytes) result+=byte;
  } else if(mode=="delimiters") {
   for(auto file:state.occurrence_files)
    for(char byte:*store.get(file).bytes) result+=byte=='{' || byte=='}' || byte==';';
  } else if(mode=="raw-records" || mode=="direct-records") {
   for(auto file:state.occurrence_files) {
    cursor input(store.get(file));
    if(mode=="raw-records") records+=scan_records(input,skip_tokens,ignore_record);
    else records+=scan_records(input,[](auto& raw_input){return raw_input.skip_balanced('{','}');},ignore_record);
   }
  } else if(mode=="cursor-parity") {
   for(auto file:state.occurrence_files) {
    test_reference::cursor old_cursor(store.get(file));
    cursor new_cursor(store.get(file));
    for (;;) {
     const auto a=old_cursor.next();
     const auto b=new_cursor.next();
     if(a.kind!=b.kind || a.text!=b.text || a.offset!=b.offset ||
        a.length!=b.length || a.line_start!=b.line_start)
      throw std::runtime_error("cursor token mismatch");
     if(a.kind==token_kind::end) break;
     ++result;
    }
    std::vector<uint32_t> expected, actual;
    cursor tokens(store.get(file)), direct(store.get(file));
    scan_records(tokens,skip_tokens,[&](auto offset){expected.push_back(offset);});
    scan_records(direct,[](auto& raw_input){return raw_input.skip_balanced('{','}');},
                 [&](auto offset){actual.push_back(offset);});
    if(expected!=actual) throw std::runtime_error("direct record offsets mismatch");
    records+=actual.size();
   }
  } else if(mode=="cursor") {
   for(auto file:state.occurrence_files) {
    cursor input(store.get(file));
    while(input.next().kind!=token_kind::end) {}
   }
  } else {
   walk(mode=="minimal");
  }
  const auto elapsed=ms(started);
  const auto final_cycles=thread_cycles();
  uint64_t occurrence_bytes=0;
  for(auto file:state.occurrence_files) occurrence_bytes+=store.get(file).bytes->size();
  cw::server::format_diagnostics(std::cout,diagnostics);
  std::cout<<"mode="<<mode<<" entries="<<entries.size()
           <<" occurrences="<<state.occurrence_files.size()<<" records="<<records
           <<" source_bytes="<<occurrence_bytes<<" result="<<result
           <<" elapsed_ms="<<elapsed;
  if(initial_cycles && final_cycles>=initial_cycles)
   std::cout<<" cpu_cycles="<<final_cycles-initial_cycles;
  std::cout<<'\n';
  if(mode=="counts") {
   uint64_t raw_tokens=0;
   for(auto file:state.occurrence_files) {
    cursor input(store.get(file));
    while(input.next().kind!=token_kind::end) ++raw_tokens;
   }
   std::cout<<"raw_tokens="<<raw_tokens<<" expanded_tokens="<<expanded_tokens;
#ifdef SE7_OWNERSHIP_AUDIT
   std::cout<<" macro_expansions="<<se7::ownership::c.macro_expansions;
#endif
   std::cout<<'\n';
  }
  return diagnostics.has_errors()?2:0;
 }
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
