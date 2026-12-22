#pragma once
#include "cursor/cursor.hpp"
#include "preprocessor/directive_stream.hpp"
#include "../diagnostics/diagnostic_collection.hpp"
#include "../diagnostics/diagnostic_builder.hpp"
namespace se7::source {
// One occurrence, independent cursor; diagnostics belong to the caller/worker.
class source_context {
 uint32_t source,scope;
 snapshot data;
 cursor input;
 cw::server::diagnostic_collection& diagnostics;
 cw::server::operation_id operation;
public:
 source_context(uint32_t source_id,uint32_t scope_id,const snapshot& s,cw::server::diagnostic_collection& out,cw::server::operation_id op):source(source_id),scope(scope_id),data(s),input(data),diagnostics(out),operation(op) { if(!source||!scope) throw std::invalid_argument("source context identity"); }
 uint32_t source_id() const noexcept { return source; }
 uint32_t scope_id() const noexcept { return scope; }
 token peek() const { return input.peek(); }
 token next() {
  auto t=input.next();
  if(t.kind==token_kind::invalid) {
   auto file=diagnostics.add_snapshot(data.path,data.bytes); auto loc=diagnostics.locate(file,t.offset,t.length); loc.source=source;
   diagnostics.emit(cw::server::diagnostic(cw::server::diagnostics::project_lexical_error,operation).location(loc).detail("Invalid or unterminated raw lexical element").build());
  }
  return t;
 }
};
// Parser-facing context: one independent translation stream per project entry.
class compilation_context {
 uint32_t scope,entry;
 directive_input input;
 std::optional<source_element> look;
 uint64_t emitted{};
 source_element read_element(){
  uint32_t file,source;
  const auto value=input.next_token(file,source);
  if(value.kind==token_kind::end)return {};
  if(emitted==UINT32_MAX)throw std::runtime_error("source order overflow");
  return source_element::raw(value,file,source,(uint64_t(entry)<<32)|++emitted);
 }
public:
 using resolver_type=std::function<uint32_t(const snapshot&,std::string_view,bool)>;
 compilation_context(const source_store& store,uint32_t file,uint32_t project_order,uint32_t scope_id,resolver_type resolver,cw::server::diagnostic_collection& diagnostics,cw::server::operation_id op,directive_state* shared=nullptr):scope(scope_id),entry(project_order),input(store,file,std::move(resolver),diagnostics,op,shared){if(!entry||!scope)throw std::invalid_argument("compilation context identity");}
 uint32_t scope_id() const noexcept{return scope;}
 uint32_t project_order() const noexcept{return entry;}
 uint32_t file_for_source(uint32_t n) const {return input.file_for_source(n);}
 cursor* enter(uint32_t& file,uint32_t& source){
  if(look)look.reset();
  return input.enter(file,source);
 }
 [[noreturn]] void invalid(){input.invalid();}
 source_element next(){look.reset();return read_element();}
 const source_element& peek(){if(!look){
   uint32_t file,source;
   auto* raw=input.enter(file,source);
   if(!raw)look=source_element{};
   else {
    auto t=raw->peek();
    if(t.kind==token_kind::invalid)input.invalid();
    if(emitted==UINT32_MAX)throw std::runtime_error("source order overflow");
    look=source_element::raw(t,file,source,(uint64_t(entry)<<32)|(emitted+1));
   }
  }
  return *look;}
};
}
