#pragma once
#include "../../model/flat_index.hpp"
// Macro state is worker-local. Ordinary source elements borrow immutable bytes.
#include "../cursor/cursor.hpp"
#include <deque>
#include <vector>
#include <optional>
#include <algorithm>
#include <functional>
#include <set>
#include <iterator>
namespace se7::source {
using macro_id=uint32_t;
using hide_set=std::shared_ptr<const std::vector<macro_id>>;
struct source_element {
 token_kind kind=token_kind::end;
 std::string_view text;
 uint32_t offset{},length{};
 uint32_t file{},source{};
 uint64_t order{};
 // Empty for raw file spans; generated/macro spelling retains its owner.
 std::shared_ptr<const std::string> spelling;
 hide_set hidden;
 static source_element raw(token t,uint32_t file=0,uint32_t source=0,uint64_t order=0) {
  return {t.kind,t.text,t.offset,t.length,file,source,order,{},{}};
 }
 static source_element generated(token_kind kind,std::string text,uint32_t offset=0,uint32_t length=0) {
  auto data=std::make_shared<const std::string>(std::move(text));
  return {kind,*data,offset,length,0,0,0,std::move(data),{}};
 }
};
class preprocessor_context {
 struct macro {
  macro_id id;
  std::optional<std::vector<std::string>> params;
  std::vector<source_element> body;
  hide_set suppression;
 };
 struct slot { macro_id id; std::shared_ptr<const macro> definition; };
 // Slots survive undef so expansion suppression still identifies the same name.
 flat_index<std::string,slot> definitions;
 macro_id last_id{};
 using queue=std::deque<source_element>;
 static bool contains(const hide_set& h,macro_id id) {
  return h&&std::binary_search(h->begin(),h->end(),id);
 }
 static hide_set unite(const hide_set& a,const hide_set& b) {
  if(!a)return b;if(!b||a==b)return a;
  if(std::includes(a->begin(),a->end(),b->begin(),b->end()))return a;
  if(std::includes(b->begin(),b->end(),a->begin(),a->end()))return b;
  auto out=std::make_shared<std::vector<macro_id>>();
  out->reserve(a->size()+b->size());
  std::set_union(a->begin(),a->end(),b->begin(),b->end(),std::back_inserter(*out));return out;
 }
 static hide_set extend(const hide_set& h,macro_id id) {
  if(contains(h,id))return h;
  auto out=std::make_shared<std::vector<macro_id>>();
  if(h){out->reserve(h->size()+1);auto pos=std::lower_bound(h->begin(),h->end(),id);out->insert(out->end(),h->begin(),pos);out->push_back(id);out->insert(out->end(),pos,h->end());}
  else out->push_back(id);
  return out;
 }
 // Only macro definition/replacement storage and generated paste spellings.
 static std::vector<source_element> split_replacement(std::string text) {
  snapshot s{0,{},std::make_shared<const std::string>(std::move(text))};cursor c(s);
  std::vector<source_element> out;
  for(;;){auto t=c.next();if(t.kind==token_kind::end)return out;if(t.kind==token_kind::invalid)throw std::runtime_error("invalid macro token");auto e=source_element::raw(t);e.spelling=s.bytes;out.push_back(std::move(e));}
 }
 void register_definition(std::string name,std::optional<std::vector<std::string>> params,std::string body) {
  auto replacement=split_replacement(std::move(body));
  auto it=definitions.find(name);
  if(it==definitions.end()) {
   if(last_id==UINT32_MAX)throw std::overflow_error("macro identity overflow");
   it=definitions.emplace(std::move(name),slot{++last_id,{}}).first;
  }
  it->second.definition=std::make_shared<const macro>(macro{it->second.id,std::move(params),std::move(replacement),extend({},it->second.id)});
 }
 static source_element end_input(){return {};}
 template<class Pull>
 source_element expand(queue& q,const Pull& pull,unsigned depth,size_t& budget) const {
  if(depth>128)throw std::runtime_error("macro nesting limit");
  auto take=[&](){if(q.empty())return pull();auto t=std::move(q.front());q.pop_front();return t;};
  for(;;) {
   auto t=take();if(t.kind!=token_kind::identifier)return t;
   auto it=definitions.find(t.text);
   if(it==definitions.end()||!it->second.definition||contains(t.hidden,it->second.id))return t;
   // Pull can process directives. Keep the selected immutable definition alive.
   auto m=it->second.definition;
   std::vector<std::vector<source_element>> args;
   if(m->params) {
    auto n=take();if(n.text!="("){q.push_front(std::move(n));return t;}
    args.emplace_back();unsigned nesting=0;
    for(;;){auto a=take();if(a.kind==token_kind::end)throw std::runtime_error("unterminated macro invocation");if(a.text==")"&&!nesting)break;if(a.text==","&&!nesting){args.emplace_back();continue;}if(a.text=="(")++nesting;else if(a.text==")")--nesting;args.back().push_back(std::move(a));}
    if(m->params->empty()&&args.size()==1&&args[0].empty())args.clear();
    if(!m->params->empty()&&m->params->back()=="__VA_ARGS__"){
     auto fixed=m->params->size()-1;if(args.size()<fixed)throw std::runtime_error("macro argument count");
     if(args.size()==fixed)args.emplace_back();
     for(size_t i=fixed+1;i<args.size();++i){args[fixed].push_back(source_element::generated(token_kind::punctuation,","));args[fixed].insert(args[fixed].end(),args[i].begin(),args[i].end());}args.resize(fixed+1);
    }else if(args.size()!=m->params->size())throw std::runtime_error("macro argument count");
   }
   if(!budget--)throw std::runtime_error("macro expansion limit");
   SE7_COUNT(macro_expansions,1);
   auto param=[&](std::string_view s)->std::optional<size_t>{
    if(m->params){auto p=std::find(m->params->begin(),m->params->end(),s);if(p!=m->params->end())return static_cast<size_t>(p-m->params->begin());}return {};
   };
   std::vector<source_element> result;result.reserve(m->body.size());bool paste=false;
   // One result buffer per invocation; no temporary vector per body element.
   auto append=[&](source_element e){
    if(!paste){result.push_back(std::move(e));return;}
    if(result.empty())throw std::runtime_error("invalid paste operands");
    auto left=std::move(result.back());result.pop_back();
    if(left.text.empty())result.push_back(std::move(e));
    else if(e.text.empty())result.push_back(std::move(left));
    else {
     std::string joined(left.text);joined.append(e.text);
     auto elements=split_replacement(std::move(joined));
     if(elements.size()!=1)throw std::runtime_error("invalid pasted token");
     elements[0].hidden=unite(left.hidden,e.hidden);result.push_back(std::move(elements[0]));
    }
    paste=false;
   };
   for(size_t i=0;i<m->body.size();++i) {
    const auto& b=m->body[i];
    if(b.text=="##"){if(i==0||i+1==m->body.size()||paste)throw std::runtime_error("invalid paste");paste=true;continue;}
    if(b.text=="#"&&m->params){
     if(++i==m->body.size())throw std::runtime_error("invalid stringify");
     auto p=param(m->body[i].text);if(!p)throw std::runtime_error("invalid stringify parameter");
     std::string s="\"";uint32_t end=0;bool first=true;
     for(const auto& a:args[*p]){if(!first&&a.offset!=end)s+=' ';first=false;end=a.offset+a.length;for(char c:a.text){if(c=='\\'||c=='"')s+='\\';s+=c;}}
     s+='"';append(source_element::generated(token_kind::literal,std::move(s),t.offset,t.length));
    } else if(auto p=param(b.text)) {
     const bool adjacent=paste||(i+1<m->body.size()&&m->body[i+1].text=="##");
     if(adjacent){
      if(args[*p].empty())append({});
      else for(const auto& a:args[*p])append(a);
     }else{
      queue aq(args[*p].begin(),args[*p].end());
      for(;;){auto a=expand(aq,&end_input,depth+1,budget);if(a.kind==token_kind::end)break;append(std::move(a));}
     }
    }else append(b);
   }
   const auto suppressed=t.hidden?extend(t.hidden,m->id):m->suppression;
   for(auto i=result.rbegin();i!=result.rend();++i)if(!i->text.empty()){
    i->hidden=unite(i->hidden,suppressed);i->offset=t.offset;i->length=t.length;i->file=t.file;i->source=t.source;i->order=t.order;q.push_front(std::move(*i));
   }
  }
 }
public:
 bool defined(std::string_view name) const {auto i=definitions.find(name);return i!=definitions.end()&&bool(i->second.definition);}
 template<class Pull> source_element next(queue& pending,const Pull& pull) const {size_t budget=100000;return expand(pending,pull,0,budget);}
 void define(std::string name,std::string body){register_definition(std::move(name),{},std::move(body));}
 void define_function(std::string name,std::vector<std::string> params,std::string body){
  if(std::set<std::string>(params.begin(),params.end()).size()!=params.size())throw std::runtime_error("duplicate macro parameter");
  register_definition(std::move(name),std::move(params),std::move(body));
 }
 void undef(std::string_view name){if(auto i=definitions.find(name);i!=definitions.end())i->second.definition.reset();}
 class stream {
  const preprocessor_context& context;cursor raw;queue pending;
 public:
  stream(const preprocessor_context& c,const snapshot& s):context(c),raw(s){}
  source_element next(){return context.next(pending,[&](){return source_element::raw(raw.next());});}
  source_element peek() const {auto copy=*this;return copy.next();}
 };
};
}
