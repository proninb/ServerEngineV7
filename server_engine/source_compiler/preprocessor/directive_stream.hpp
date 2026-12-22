#pragma once
// Worker-local directive state and lazy include traversal.
#include "preprocessor.hpp"
#include "../../diagnostics/compiler_diagnostics.hpp"
#include <charconv>
namespace se7::source {
// Shared only by entries of one ordered project declaration stream.
struct directive_state { std::set<uint32_t> once; preprocessor_context macros; uint32_t occurrence{}; std::vector<uint32_t> occurrence_files; };
class directive_input {
 struct condition { bool parent, taken, active, otherwise{}; };
 struct frame { snapshot data; cursor raw; uint32_t source; std::vector<condition> conditions; frame(snapshot s,uint32_t id):data(std::move(s)),raw(data),source(id){} };
 const source_store& store;
 std::function<uint32_t(const snapshot&,std::string_view,bool)> resolve;
 cw::server::diagnostic_collection& diagnostics;
 cw::server::operation_id operation;
 std::vector<frame> stack;
 directive_state local_state;
 directive_state& state;
 bool failed{};
 static std::string trim(std::string_view s) { auto a=s.find_first_not_of(" \t\r\n"); if(a==s.npos)return {}; return std::string(s.substr(a,s.find_last_not_of(" \t\r\n")-a+1)); }
 static std::string word(std::string& s) { s=trim(s); size_t n=0; while(n<s.size()&&((s[n]>='a'&&s[n]<='z')||(s[n]>='A'&&s[n]<='Z')||(s[n]>='0'&&s[n]<='9')||s[n]=='_'))++n; auto w=s.substr(0,n);s.erase(0,n);return w; }
 static void require(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
 bool active() const {auto& c=stack.back().conditions;return c.empty()||c.back().active;}
 void push(uint32_t id){if(state.once.contains(id))return;require(stack.size()<128,"include depth limit");require(state.occurrence!=UINT32_MAX,"source identity overflow");stack.emplace_back(store.get(id),++state.occurrence);state.occurrence_files.push_back(id);}
 bool evaluate(std::string s) {
  snapshot input{0,{},std::make_shared<const std::string>(s)};cursor raw(input);std::vector<source_element> v;
  for(auto t=raw.next();t.kind!=token_kind::end;t=raw.next()) { if(t.text=="defined") {auto n=raw.next();bool par=n.text=="(";if(par)n=raw.next();require(n.kind==token_kind::identifier,"expected defined identifier");v.push_back({token_kind::number,state.macros.defined(n.text)?"1":"0"});if(par)require(raw.next().text==")","expected )");}else v.push_back(source_element::raw(t)); }
  size_t i=0;auto take=[&](std::string_view x){if(i<v.size()&&v[i].text==x){++i;return true;}return false;};
  std::function<int64_t()> expr,atom,cmp,land;
  atom=[&]()->int64_t{if(take("!"))return !atom();if(take("(")){auto n=expr();require(take(")"),"expected )");return n;}require(i<v.size(),"expected condition operand");const auto& t=v[i++];if(t.kind==token_kind::identifier)return state.macros.defined(t.text);int64_t n{};auto r=std::from_chars(t.text.data(),t.text.data()+t.text.size(),n);require(r.ec==std::errc{}&&r.ptr==t.text.data()+t.text.size(),"unsupported condition operand");return n;};
  cmp=[&](){auto n=atom();for(;;){if(take("=="))n=n==atom();else if(take("!="))n=n!=atom();else if(take("<"))n=n<atom();else if(take(">"))n=n>atom();else if(take("<="))n=n<=atom();else if(take(">="))n=n>=atom();else return n;}};
  land=[&](){auto n=cmp();while(take("&&")){auto r=cmp();n=n&&r;}return n;};expr=[&](){auto n=land();while(take("||")){auto r=land();n=n||r;}return n;};auto n=expr();require(i==v.size(),"unsupported condition expression");return n!=0;
 }
 void directive(std::string s){auto name=word(s);auto& c=stack.back().conditions;
  if(name=="if"||name=="ifdef"||name=="ifndef"){bool p=active(),a=false;if(p){if(name=="if")a=evaluate(s);else{snapshot data{0,{},std::make_shared<const std::string>(s)};cursor cur(data);auto n=cur.next();require(n.kind==token_kind::identifier&&cur.next().kind==token_kind::end,"invalid conditional identifier");a=state.macros.defined(n.text);if(name=="ifndef")a=!a;}}c.push_back({p,a,p&&a});return;}
  if(name=="elif"||name=="else"||name=="endif"){require(!c.empty(),"unmatched conditional");auto& x=c.back();if(name=="endif"){c.pop_back();return;}require(!x.otherwise,"conditional after else");bool a=x.parent&&!x.taken&&(name=="else"||evaluate(s));x.active=a;x.taken|=a;x.otherwise=name=="else";return;}
  if(!active())return;
  if(name=="define"||name=="undef"){snapshot data{0,{},std::make_shared<const std::string>(s)};cursor c(data);auto n=c.next();require(n.kind==token_kind::identifier&&c.next().kind==token_kind::end,"expected configuration symbol only; macro replacement unsupported");if(name=="define")state.macros.define(std::string(n.text));else state.macros.undef(n.text);return;}
  if(name=="pragma"&&trim(s)=="once"){state.once.insert(stack.back().data.file);return;}
  if(name=="include"){s=trim(s);require(s.size()>=2,"invalid include");bool angle=s.front()=='<';require((angle&&s.back()=='>')||(s.front()=='"'&&s.back()=='"'),"unsupported include operand");auto id=resolve(stack.back().data,std::string_view(s).substr(1,s.size()-2),angle);require(id!=0,"include not found");push(id);return;}
  if(name=="error")throw std::runtime_error(trim(s));if(name.empty())return;throw std::runtime_error("unsupported directive: "+name);
 }
 // Return the active file cursor without consuming a grammar element.
 cursor* seek(uint32_t& file,uint32_t& source){
  while(!stack.empty()){
   auto& f=stack.back();
   const auto& b=*f.data.bytes;
   const bool clean=f.raw.skip_space();
   auto start=f.raw.offset();
   if(start==b.size()){
    require(f.conditions.empty(),"unterminated conditional");
    stack.pop_back();
    continue;
   }
   if(clean && f.raw.boundary()){
    size_t end=start+1;std::string s;while(end<b.size()){char ch=b[end++];if(ch=='\\'&&end<b.size()&&(b[end]=='\n'||(b[end]=='\r'&&end+1<b.size()&&b[end+1]=='\n'))){if(b[end]=='\r')++end;++end;continue;}if(ch=='\n')break;s+=ch;}f.raw.resume_after_directive(static_cast<uint32_t>(end));directive(s);
    continue;
   }
   if(!active()){f.raw.next();continue;}
   if(!clean){
    // skip_space leaves an unterminated comment pending for the lexer.
    f.raw.next();
    throw std::runtime_error("invalid lexical element");
   }
   file=f.data.file;
   source=f.source;
   return &f.raw;
  }
  file=source=0;
  return nullptr;
 }
public:
 directive_input(const source_store& s,uint32_t root,decltype(resolve) resolver,
                 cw::server::diagnostic_collection& d,cw::server::operation_id op,
                 directive_state* shared=nullptr)
  :store(s),resolve(std::move(resolver)),diagnostics(d),operation(op),state(shared?*shared:local_state){push(root);}

 void report(const char* message){
   failed=true;
   if(!stack.empty()){
    auto& f=stack.back();
    auto id=diagnostics.add_snapshot(f.data.path,f.data.bytes);
    auto loc=diagnostics.locate(id,f.raw.offset(),0);
    loc.source=f.source;
    cw::server::emit_compiler_failure(diagnostics,operation,cw::server::compiler_failure_kind::preprocessing,loc,message);
   }
 }
 cursor* enter(uint32_t& file,uint32_t& source){
  SE7_PHASE(preprocessor);
  if(failed)return nullptr;
  try{return seek(file,source);}
  catch(const std::exception& e){report(e.what());throw;}
 }
 [[noreturn]] void invalid(){
  report("invalid lexical element");
  throw std::runtime_error("invalid lexical element");
 }
 token next_token(uint32_t& file,uint32_t& source){
  auto* raw=enter(file,source);
  if(!raw)return {token_kind::end,0,0,{}};
  auto t=raw->next();
  if(t.kind==token_kind::invalid)invalid();
  return t;
 }
 uint32_t file_for_source(uint32_t n) const {return n && n<=state.occurrence_files.size()?state.occurrence_files[n-1]:0;}
};

// Token transport is retained for consumers of the public stream API.
class directive_stream {
 directive_input input;
 std::optional<source_element> look;
 uint32_t root_order;
 uint64_t emitted{};
 source_element read() {
  uint32_t file,source;
  const auto value=input.next_token(file,source);
  if(value.kind==token_kind::end)return {};
  if(emitted==UINT32_MAX)throw std::runtime_error("source order overflow");
  return source_element::raw(value,file,source,(uint64_t(root_order)<<32)|++emitted);
 }
public:
 directive_stream(const source_store& s,uint32_t root,
     std::function<uint32_t(const snapshot&,std::string_view,bool)> resolver,
     cw::server::diagnostic_collection& d,cw::server::operation_id op,
     uint32_t project_order=0,directive_state* shared=nullptr)
  :input(s,root,std::move(resolver),d,op,shared),root_order(project_order){}
 uint32_t file_for_source(uint32_t n) const {return input.file_for_source(n);}
 source_element next(){if(look){auto t=*look;look.reset();return t;}return read();}
 const source_element& peek(){if(!look)look=read();return *look;}
};
}
