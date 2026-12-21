#include "server_engine/model/flat_index.hpp"
#include <cstdlib>
#define assert(x) do { if (!(x)) std::abort(); } while (false)
#include <map>
#include <random>
struct collision { size_t operator()(int) const {return 0;} };
int main(){se7::flat_index<int,int,collision> x;std::map<int,int> ref;std::mt19937 r(17);for(int i=0;i<10000;++i){int k=r()%200,v=r();switch(r()%4){case 0:{auto a=x.emplace(k,v);auto b=ref.emplace(k,v);assert(a.second==b.second&&a.first->second==b.first->second);break;}case 1:x.insert_or_assign(k,v);ref[k]=v;break;case 2:{auto a=x.find(k);if(a!=x.end())x.erase(a);ref.erase(k);break;}default:break;}assert(x.size()==ref.size());for(auto [key,val]:ref)assert(x.at(key)==val);}se7::flat_index<std::string,int> s;s.emplace("abc",1);assert(s.find(std::string_view("abc"))->second==1);}
