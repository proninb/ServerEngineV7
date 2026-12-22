#pragma once
#include "header_parser/header_parser.hpp"
namespace se7 {
// One ordered project declaration stream; discard on failure. Independent
// translation streams must own separate directive state.
class project_source_compiler {
 source::directive_state directives;
 template_resolver templates;
 project_model& model;
 const source::source_store& store;
 id scope;
 uint32_t rank{};
 bool failed{};
public:
 project_source_compiler(project_model& m,const source::source_store& s,id project_scope,const std::vector<std::string>& predefined={}):model(m),store(s),scope(project_scope){for(const auto& name:predefined)directives.macros.define(name); }
 bool compile(uint32_t file,source::compilation_context::resolver_type resolver,cw::server::diagnostic_collection& d){
  if(failed||rank==UINT32_MAX)throw std::logic_error("invalid project compiler state");
  source::compilation_context c(store,file,++rank,scope,std::move(resolver),d,{},&directives);
  header_parser parser(model,c,store,d,{},&templates);
  failed=!parser.parse()||d.has_errors();return !failed;
 }
};
}
