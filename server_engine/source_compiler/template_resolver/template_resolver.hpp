#pragma once
#include "../../model/flat_index.hpp"
#include "../../model/model.hpp"
#include <memory>
namespace se7 {
// Compilation-only semantic descriptors. No source token sequences are retained.
struct template_expression { enum class op {literal,parameter,add,subtract}; op kind{}; int64_t value{}; std::shared_ptr<template_expression> left,right; };
struct template_type;
struct template_argument { std::shared_ptr<template_type> type; template_expression integer; };
struct template_type { enum class op {concrete,parameter,pointer,reference,array,application}; op kind{}; id value{}; std::shared_ptr<template_type> element; template_expression count; std::vector<template_argument> arguments; };
struct template_member { std::string name; template_type type; source_ref source; enum class init {none,empty,binding,scalar}; init initialization{}; std::string target; std::vector<init_write> writes; };
struct template_definition { id scope{}; std::string name; source_ref source; std::vector<std::pair<std::string,bool>> parameters; std::vector<template_type> bases; std::vector<template_member> members; std::string index_member; };
struct template_resolver { std::vector<template_definition> definitions; flat_index<std::pair<id,std::string>,id> names; flat_index<std::pair<id,std::string>,id> instances; std::set<std::pair<id,std::string>> active; };
}
