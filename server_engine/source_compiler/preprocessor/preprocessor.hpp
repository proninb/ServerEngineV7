#pragma once
#include "../cursor/cursor.hpp"
#include <set>
#include <vector>
#include <functional>
#include <optional>
#include <algorithm>
namespace se7::source {
struct source_element {
 token_kind kind=token_kind::end;
 std::string_view text;
 uint32_t offset{},length{},file{},source{};
 uint64_t order{};
 static source_element raw(token t,uint32_t file=0,uint32_t source=0,uint64_t order=0){return {t.kind,t.text,t.offset,t.length,file,source,order};}
};
class preprocessor_context {
 std::set<std::string,std::less<>> symbols;
public:
 void define(std::string name){symbols.insert(std::move(name));}
 void undef(std::string_view name){auto i=symbols.find(name);if(i!=symbols.end())symbols.erase(i);}
 bool defined(std::string_view name) const{return symbols.find(name)!=symbols.end();}
};
}
