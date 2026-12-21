#pragma once
#include <vector>
#include "ownership_audit.hpp"
#include <optional>
#include <string_view>
#include <string>
#include <functional>
#include <stdexcept>
#include <cstdint>
#include <utility>
namespace se7 {
inline size_t mix_key(size_t x) { x ^= x >> 16; x *= size_t(0x7feb352d); x ^= x >> 15; x *= size_t(0x846ca68b); return x ^ (x >> 16); }
template<class K> struct flat_hash { size_t operator()(const K& k) const { return mix_key(std::hash<K>{}(k)); } };
template<> struct flat_hash<std::string> { size_t operator()(std::string_view k) const {return std::hash<std::string_view>{}(k);} };
template<class A,class B> struct flat_hash<std::pair<A,B>> {size_t operator()(const std::pair<A,B>& k) const {return mix_key(flat_hash<A>{}(k.first) ^ (flat_hash<B>{}(k.second)+size_t(0x9e3779b9)));}};
// Dense entries and open-addressed slot indices; zero means empty. No nodes.
template<class K,class V,class H=flat_hash<K>> class flat_index {
 using entry=std::pair<K,V>; std::vector<entry> entries; std::vector<size_t> slots;
 template<class Q> size_t locate(const Q& k) const {SE7_COUNT(index_locates,1); SE7_COUNT(index_probes,1);auto p=H{}(k)&(slots.size()-1);while(slots[p] && !(entries[slots[p]-1].first==k)){SE7_COUNT(index_probes,1);p=(p+1)&(slots.size()-1);}return p;}
 void rebuild(size_t n){SE7_COUNT(index_rebuilds,1);SE7_COUNT(index_rehashed,entries.size());std::vector<size_t> fresh(n);slots.swap(fresh);for(size_t i=0;i<entries.size();++i){SE7_COUNT(index_locates,1);SE7_COUNT(index_probes,1);auto p=H{}(entries[i].first)&(slots.size()-1);while(slots[p]){SE7_COUNT(index_probes,1);p=(p+1)&(slots.size()-1);}slots[p]=i+1;}}
public:
 using iterator=typename std::vector<entry>::iterator; using const_iterator=typename std::vector<entry>::const_iterator;
 auto end(){return entries.end();} auto end() const{return entries.end();} auto begin(){return entries.begin();} auto begin() const{return entries.begin();} size_t size() const{return entries.size();}
 template<class Q> auto find(const Q& k){if(slots.empty())return end();auto i=slots[locate(k)];return i?begin()+static_cast<ptrdiff_t>(i-1):end();}
 template<class Q> auto find(const Q& k) const{if(slots.empty())return end();auto i=slots[locate(k)];return i?begin()+static_cast<ptrdiff_t>(i-1):end();}
 auto find(const K& k){return find<K>(k);} auto find(const K& k) const{return find<K>(k);}
 bool contains(const K& k) const{return find(k)!=end();}
 const V& at(const K& k) const{auto i=find(k);if(i==end())throw std::out_of_range("flat index");return i->second;}
 // Locate once in the current table; only growth invalidates the slot.
 std::pair<iterator,bool> emplace(K k,V v){
  if(slots.empty())rebuild(16);
  auto p=locate(k);
  if(slots[p])return {begin()+static_cast<ptrdiff_t>(slots[p]-1),false};
  return append_at(p,std::move(k),std::move(v));
 }
 void insert_or_assign(K k,V v){
  if(slots.empty())rebuild(16);
  auto p=locate(k);
  if(slots[p])entries[slots[p]-1].second=std::move(v);
  else append_at(p,std::move(k),std::move(v));
 }
private:
 std::pair<iterator,bool> append_at(size_t p,K&& k,V&& v){
  if(entries.size()+1>slots.size()/2){rebuild(slots.size()*2);p=locate(k);}
  SE7_COUNT(index_entry_growth,entries.size()==entries.capacity());
  entries.emplace_back(std::move(k),std::move(v));slots[p]=entries.size();return {entries.end()-1,true};
 }
public:
 void erase(iterator i){entries.erase(i);rebuild(slots.size());}
};
}
