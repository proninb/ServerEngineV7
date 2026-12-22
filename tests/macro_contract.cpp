#include "../server_engine/source_compiler/preprocessor/preprocessor.hpp"
#include <stdexcept>
int main(){se7::source::preprocessor_context p; p.define("IN"); if(!p.defined("IN"))throw std::runtime_error("define"); p.undef("IN"); if(p.defined("IN"))throw std::runtime_error("undef");}
