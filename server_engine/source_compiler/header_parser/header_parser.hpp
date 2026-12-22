#pragma once
#include "../../model/flat_index.hpp"
// Scoped direct declaration parser; a failed compilation must discard its model.
#include "../../model/model.hpp"
#include "../template_resolver/template_resolver.hpp"
#include <charconv>
#include <cmath>
#include <bit>
#include <array>
#include <limits>
#include <optional>
#include <deque>
#include "../source_context.hpp"
#include "../../diagnostics/compiler_diagnostics.hpp"
namespace se7 {
class header_parser {
 project_model& model;
 template_resolver local_templates;
 template_resolver& templates;
 source::compilation_context& input;
 const source::source_store& store;
 cw::server::diagnostic_collection& diagnostics;
 cw::server::operation_id operation;
 source::source_element current, last;
 std::deque<source::source_element> pending_elements;
 source_ref binding_error_location{};
 using failure=cw::server::compiler_failure_kind;
 struct parse_error:std::runtime_error { failure category; parse_error(failure k,const char* s):std::runtime_error(s),category(k){} };
 [[noreturn]] static void fail(const char* s,failure k=failure::syntax){throw parse_error(k,s);}
 void advance(){if(current.file)last=current;if(pending_elements.empty())current=input.next();else{current=pending_elements.front();pending_elements.pop_front();}}
 std::string_view peek_element(size_t n){while(pending_elements.size()<n)pending_elements.push_back(input.next());return pending_elements[n-1].text;}
 bool take(std::string_view s){if(current.text!=s)return false;advance();return true;}
 void expect(std::string_view s){if(!take(s))fail("unexpected declaration element");}
 static bool reserved(std::string_view s){return s=="struct"||s=="class"||s=="union"||s=="int"||s=="float"||s=="double"||s=="char"||s=="bool"||s=="short"||s=="__int64"||s=="long"||s=="signed"||s=="unsigned"||s=="void"||s=="const"||s=="volatile"||s=="static"||s=="public"||s=="private"||s=="protected"||s=="template"||s=="using"||s=="typedef"||s=="enum"||s=="virtual"||s=="auto"||s=="return"||s=="namespace"||s=="operator";}
 std::string name(){if(current.kind!=source::token_kind::identifier||reserved(current.text))fail("expected identifier");std::string n(current.text);advance();return n;}
 source_ref provenance() const {return {current.source,current.offset};}
 id lookup(id scope,std::string_view name,bool parents=true) const {
  return model.find_type(scope,name,parents);
 }
 id scope_lookup(id scope,const std::string& n,bool parents=true) const {
  const auto& registry=model.semantic();
  const auto name=registry.find_name(n);
  if (!name) return 0;
  for (;;) {
   if (const auto who=registry.find(scope,name,kind::scope)) return who;
   if (!scope || !parents) return 0;
   scope=registry.identities.at(scope).scope;
  }
 }
 bool null_pointer_literal(){return take("nullptr")||take("0");}
 id prefix(id t){while(take("*")){if(model.checked_type(t).category==type_kind::reference)fail("pointer to reference",failure::semantic);t=model.qualify(model.derive(t,type_kind::pointer),qualifiers());}if(take("&")){if(model.checked_type(t).category==type_kind::reference)fail("reference to reference",failure::semantic);t=model.derive(t,type_kind::reference);}return t;}
 id suffix(id t){std::vector<uint64_t> bounds;while(take("[")){uint64_t n=0;if(current.kind!=source::token_kind::number)fail("expected decimal array bound");for(char c:current.text){if(c<'0'||c>'9'||n>(UINT64_MAX-static_cast<unsigned>(c-'0'))/10)fail("invalid array bound");n=n*10+static_cast<unsigned>(c-'0');}if(!n)fail("zero array bound",failure::semantic);advance();expect("]");bounds.push_back(n);}if(!bounds.empty()&&model.checked_type(t).category==type_kind::reference)fail("array of references",failure::semantic);for(auto i=bounds.rbegin();i!=bounds.rend();++i)t=model.derive(t,type_kind::array,*i);return t;}
 // Grouped indirect declarators: the array suffix applies to the pointee, not the slot.
 std::string declarator_name(id& t){
  if(!take("("))return name();
  bool ref=take("&");if(!ref)expect("*");auto q=ref?uint8_t{0}:qualifiers();auto n=name();expect(")");
  t=suffix(t);if(model.checked_type(t).category==type_kind::reference)fail("indirect reference target",failure::semantic);
  t=model.qualify(model.derive(t,ref?type_kind::reference:type_kind::pointer),q);return n;
 }
 void alias_decl(id scope){auto p=provenance();bool using_form=take("using");if(!using_form)expect("typedef");std::string n;id t;if(using_form){n=name();expect("=");t=suffix(prefix(field_type(scope)));}else{t=prefix(field_type(scope));n=declarator_name(t);t=suffix(t);}expect(";");const auto& g=model.semantic();auto str=g.string_index.find(n);if(str!=g.string_index.end()&&g.identity_index.contains({scope,str->second,kind::type}))fail("alias conflicts with type",failure::semantic);if(using_form && (model.checked_type(t).category==type_kind::primitive||model.checked_type(t).category==type_kind::pointer))t=model.named_representation(model.who(scope,"@nominal:"+n,kind::type),t,0,p);model.declare_alias(model.who(scope,n,kind::alias),t,p);}
 uint8_t qualifiers(){uint8_t q=0;while(current.text=="const"||current.text=="volatile"){uint8_t bit=current.text=="const"?1:2;if(q&bit)fail("duplicate qualifier");q|=bit;advance();}return q;}
 id field_type(id scope){auto q=qualifiers();auto t=base_type(scope);return model.qualify(t,static_cast<uint8_t>(q|qualifiers()));}
 id base_type(id scope){
  if(take("void"))return model.declare_type(model.who(0,"void",kind::type),type_kind::void_type);
  auto n=std::string(current.text);
  if(n=="unsigned"||n=="signed"){advance();auto sign=n; if(current.text=="char"||current.text=="short"||current.text=="long"||current.text=="__int64"||current.text=="int"){n=std::string(current.text);advance();}else n="int";if(n=="__int64")n="long long";else if(n=="long"&&take("long"))n="long long";if(n=="short"||n=="long"||n=="long long")take("int");auto size=n=="char"?1u:n=="short"?2u:n=="long long"?8u:4u;return model.intrinsic(sign=="signed"&&n!="char"?n:sign+" "+n,{size,size});}
  if(n=="bool"||n=="char"||n=="short"||n=="int"||n=="long"||n=="__int64"||n=="float"||n=="double"){advance();if(n=="__int64")n="long long";else if(n=="long"&&take("long"))n="long long";if(n=="short"||n=="long"||n=="long long")take("int");auto size=n=="bool"||n=="char"?1u:n=="short"?2u:n=="double"||n=="long long"?8u:4u;return model.intrinsic(n,{size,size});}
  n=name();bool qualified_name=false;while(current.text=="::"){auto ns=scope_lookup(scope,n,!qualified_name);if(!ns)break;advance();scope=ns;n=name();qualified_name=true;}if(current.text=="<")return template_instance(scope,n);auto w=lookup(scope,n,!qualified_name);
  // MSVC x64 fixed-width intrinsic aliases; explicit project declarations take precedence.
  if(!w&&!qualified_name){
   if(n=="int8_t")w=model.intrinsic("signed char",{1,1});
   else if(n=="uint8_t")w=model.intrinsic("unsigned char",{1,1});
   else if(n=="int16_t")w=model.intrinsic("short",{2,2});
   else if(n=="uint16_t")w=model.intrinsic("unsigned short",{2,2});
   else if(n=="int32_t")w=model.intrinsic("int",{4,4});
   else if(n=="uint32_t")w=model.intrinsic("unsigned int",{4,4});
   else if(n=="int64_t")w=model.intrinsic("long long",{8,8});
   else if(n=="uint64_t")w=model.intrinsic("unsigned long long",{8,8});
  }
  if(!w)fail("unknown member type",failure::semantic);while(take("::")){w=lookup(model.checked_type(w).who,name(),false);if(!w)fail("unknown qualified type",failure::semantic);}return w;
 }
 std::optional<constant> find_constant(id scope,std::string_view name) const {
  return model.find_constant(scope,name);
 }
 void enum_decl(id scope){auto p=provenance();expect("enum");bool scoped=take("class")||take("struct");auto who=model.who(scope,name(),kind::type);auto w=model.declare_type(who,type_kind::enumeration,p);auto u=model.intrinsic("int",{4,4});if(take(":"))u=field_type(scope);const auto& t=model.checked_type(u);const auto& g=model.semantic();auto n=g.strings.at(g.identities.at(t.who).name);if(t.category!=type_kind::primitive||t.underlying||n=="float"||n=="double"||n=="bool")fail("unsupported enum underlying type",failure::unsupported);auto bits=t.abi.size*8;bool uns=n.starts_with("unsigned");int64_t lo=uns?0:bits==64?INT64_MIN:-(int64_t{1}<<(bits-1));int64_t hi=bits==64?INT64_MAX:uns?static_cast<int64_t>((uint64_t{1}<<bits)-1):(int64_t{1}<<(bits-1))-1;expect("{");int64_t v=0;bool first=true;while(!take("}")){auto at=provenance();auto e=name();if(take("=")){bool neg=take("-");if(!neg)take("+");if(current.kind==source::token_kind::identifier){auto c=find_constant(who,name());if(!c|| (neg&&c->value==INT64_MIN))fail("invalid enumerator",failure::semantic);v=neg?-c->value:c->value;}else{auto text=current.text;int base=10;if(text.starts_with("0x")||text.starts_with("0X")){base=16;text.remove_prefix(2);}uint64_t x{};auto r=std::from_chars(text.data(),text.data()+text.size(),x,base);if(r.ec!=std::errc{}||r.ptr!=text.data()+text.size()||x>uint64_t(INT64_MAX))fail("unsupported enum literal",failure::unsupported);v=neg?-static_cast<int64_t>(x):static_cast<int64_t>(x);advance();}}else if(!first){if(v==INT64_MAX)fail("enum overflow",failure::semantic);++v;}first=false;if(v<lo||v>hi)fail("enum range",failure::semantic);model.declare_constant(model.who(who,e,kind::constant),w,v,at);if(!scoped)model.declare_constant(model.who(scope,e,kind::constant),w,v,at);if(take("}"))break;expect(",");}expect(";");model.complete_enum(w,u);}
 void balanced(std::string_view closing){std::vector<std::string_view> stack{closing};while(!stack.empty()){if(current.kind==source::token_kind::end||current.kind==source::token_kind::invalid)fail("unterminated method");if(current.kind==source::token_kind::punctuation){auto t=current.text;if(t=="("||t=="["||t=="{")stack.push_back(t=="("?")":t=="["?"]":"}");else if(t==")"||t=="]"||t=="}"){if(t!=stack.back())fail("unbalanced method");stack.pop_back();}}advance();}}
 void operator_method(id scope,bool conversion){
  expect("operator");
  if(conversion){prefix(field_type(scope));}
  else if(take("[")){expect("]");}
  else if(take("(")){expect(")");}
  else {auto op=current.text;if(op!="="&&op!="=="&&op!="!="&&op!="<"&&op!=">"&&op!="<="&&op!=">="&&op!="+"&&op!="-"&&op!="*"&&op!="/"&&op!="!"&&op!="+="&&op!="-="&&op!="*="&&op!="/="&&op!="++"&&op!="--"&&op!="%"&&op!="&"&&op!="|"&&op!="^"&&op!="~"&&op!="&&"&&op!="||")fail("unsupported operator declaration",failure::unsupported);advance();}
  expect("(");ordinary_method();
 }
 void ordinary_method(){balanced(")");qualifiers();if(take("noexcept")){if(take("("))balanced(")");}if(take(";"))return;expect("{");balanced("}");take(";");}
 template<class T> static init_write bytes(uint64_t off,T value){auto a=std::bit_cast<std::array<std::byte,sizeof(T)>>(value);return {off,{a.begin(),a.end()}};}
 init_write scalar(id w,uint64_t off,id scope){
  if(model.checked_type(w).category==type_kind::enumeration){const auto& t=model.checked_type(w);auto n=name();auto c=find_constant(scope,n);if(take("::")){auto ew=lookup(scope,n);if(!ew)fail("unknown enum type",failure::semantic);c=find_constant(model.checked_type(ew).who,name());}if(!c||c->type!=w)fail("enum initializer type",failure::semantic);uint64_t v=static_cast<uint64_t>(c->value);init_write out{off,{}};for(size_t i=0;i<t.abi.size;++i)out.bytes.push_back(static_cast<std::byte>((v>>(8*i))&255));return out;}
  const auto& t=model.checked_type(model.representation(w));if(t.category!=type_kind::primitive)fail("unsupported scalar initializer",failure::unsupported);
  const auto& g=model.semantic();auto n=g.strings.at(g.identities.at(t.who).name);
  bool neg=take("-");if(!neg)take("+");
  if(n=="bool"){if(neg)fail("invalid bool initializer");if(take("true"))return bytes(off,uint8_t{1});if(take("false"))return bytes(off,uint8_t{0});}
  std::string v;
  if(current.kind==source::token_kind::identifier){
   auto c=find_constant(scope,std::string(current.text));
   if(!c)fail("unknown scalar constant",failure::semantic);
   if(n=="float"||n=="double"||n=="bool")fail("unsupported enum conversion",failure::unsupported);
   if(c->value<0)neg=!neg;
   auto magnitude=c->value<0?uint64_t{0}-static_cast<uint64_t>(c->value):static_cast<uint64_t>(c->value);
   v=std::to_string(magnitude);advance();
  }else{if(current.kind!=source::token_kind::number)fail("expected numeric literal");v=std::string(current.text);advance();}
  if(n=="float"||n=="double"){
   if(!v.empty()&&(v.back()=='f'||v.back()=='F'))v.pop_back();
   if(neg)v.insert(v.begin(),'-');
   double x{};auto r=std::from_chars(v.data(),v.data()+v.size(),x);if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!std::isfinite(x))fail("invalid floating initializer",failure::semantic);
   if(n=="float"){if(std::abs(x)>std::numeric_limits<float>::max())fail("float overflow",failure::semantic);return bytes(off,static_cast<float>(x));}return bytes(off,x);
  }
  uint64_t x{};auto r=std::from_chars(v.data(),v.data()+v.size(),x);if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size())fail("unsupported integer literal",failure::unsupported);
  if(n=="bool"){if(neg||x>1)fail("bool initializer out of range",failure::semantic);return bytes(off,static_cast<uint8_t>(x));}
  auto bits=t.abi.size*8;bool u=n.starts_with("unsigned");uint64_t max=u?(bits==64?UINT64_MAX:(uint64_t{1}<<bits)-1):((uint64_t{1}<<(bits-1))-1);
  if((neg&&u)||x>max+static_cast<uint64_t>(neg&&!u))fail("integer initializer out of range",failure::semantic);
  if(neg)x=uint64_t{0}-x;
  switch(t.abi.size){case 1:return bytes(off,static_cast<uint8_t>(x));case 2:return bytes(off,static_cast<uint16_t>(x));case 4:return bytes(off,static_cast<uint32_t>(x));case 8:return bytes(off,x);default:fail("unsupported scalar size");}
 }
 bool string_literal() const {return current.kind==source::token_kind::literal&&current.text.starts_with('"');}
 init_write string_initializer(id w,uint64_t off){
  const auto& t=model.checked_type(w);if(!model.is_character_array(w))fail("string initializer requires char array",failure::semantic);
  init_write out{off,{}};
  do{auto text=std::string(current.text);advance();for(size_t i=1;i+1<text.size();++i){unsigned v=static_cast<unsigned char>(text[i]);if(v==92){if(++i>=text.size()-1)fail("invalid string escape");switch(text[i]){case 'n':v=10;break;case 'r':v=13;break;case 't':v=9;break;case '0':v=0;if(i+1<text.size()-1&&text[i+1]>='0'&&text[i+1]<='7')fail("octal escape unsupported",failure::unsupported);break;case 92:v=92;break;case 34:v=34;break;case 39:v=39;break;default:fail("unsupported string escape",failure::unsupported);}}if(out.bytes.size()>=t.abi.size-1)fail("string initializer exceeds array capacity",failure::semantic);out.bytes.push_back(static_cast<std::byte>(v));}}while(string_literal());
  out.bytes.resize(static_cast<size_t>(t.abi.size));return out;
 }
 void initializer(id w,uint64_t off,std::vector<init_write>& writes,id scope=0,std::vector<default_binding>* ab=nullptr,std::vector<std::string>* ap=nullptr,bool allow_elision=false,bool force_elision=false){
  const auto& t=model.checked_type(w);if(!t.complete)fail("incomplete initializer type",failure::semantic);
  if(string_literal()){writes.push_back(string_initializer(w,off));return;}
  if(t.category==type_kind::enumeration){bool brace=take("{");if(brace&&take("}")){writes.push_back({off,std::vector<std::byte>(static_cast<size_t>(t.abi.size))});return;}writes.push_back(scalar(w,off,scope));if(brace)expect("}");return;}
  if(t.category==type_kind::primitive){bool brace=take("{");if(brace&&take("}")){writes.push_back({off,std::vector<std::byte>(static_cast<size_t>(t.abi.size))});return;}writes.push_back(scalar(w,off,scope));if(brace)expect("}");return;}
  if(ab&&ap&&(t.category==type_kind::pointer||t.category==type_kind::reference)){auto p=provenance();bool brace=take("{");auto n=binding_name(w);if(brace)expect("}");ab->push_back({off,w,{},false,p});ap->push_back(std::move(n));return;}
  if(t.category==type_kind::pointer){bool brace=take("{");if(!null_pointer_literal())fail("only null pointer initializer supported",failure::unsupported);if(brace)expect("}");writes.push_back(bytes(off,uint64_t{0}));return;}
  if(t.category==type_kind::reference||t.category==type_kind::union_type||t.category==type_kind::class_type)fail("unsupported aggregate initializer",failure::unsupported);
  const bool braced=!force_elision&&take("{");if(!braced&&!allow_elision)fail("expected aggregate initializer braces",failure::semantic);if(braced&&take("}"))return;
  if(string_literal()&&t.category==type_kind::array){writes.push_back(string_initializer(w,off));take(",");expect("}");return;}
  uint64_t i=0;auto count=t.category==type_kind::array?t.count:static_cast<uint64_t>(t.bases.size()+t.members.size());
  bool designated=braced&&current.text==".";std::set<uint64_t> seen;do{if(designated){expect(".");auto n=name();expect("=");i=count;for(size_t j=0;j<t.members.size();++j)if(model.semantic().strings.at(model.semantic().identities.at(t.members[j].who).name)==n){i=t.bases.size()+j;break;}}if(i>=count||!seen.insert(i).second)fail("invalid or duplicate initializer",failure::semantic);if(t.category==type_kind::array)initializer(t.target,off+i*model.checked_type(t.target).abi.size,writes,scope,ab,ap,!designated);else if(i<t.bases.size())initializer(t.bases[static_cast<size_t>(i)].type,off+t.bases[static_cast<size_t>(i)].offset,writes,scope,ab,ap,!designated);else{const auto& m=t.members[static_cast<size_t>(i-t.bases.size())];
   // Declarative flattened list: a sole array member may start with an empty element.
   // An explicit empty array followed by another initializer cannot fit this aggregate.
   const bool flat_empty=braced&&!designated&&count==1&&model.checked_type(m.type).category==type_kind::array&&current.text=="{"&&peek_element(1)=="}"&&peek_element(2)==",";
   initializer(m.type,off+m.offset,writes,scope,ab,ap,!designated,flat_empty);}++i;if(!braced&&(i==count||current.text=="}"))return;if(braced&&take("}"))return;expect(",");if(braced&&take("}"))return;if(!braced&&current.text=="}")return;}while(true);
 }
 bool requires_reference(id w) const {const auto& t=model.checked_type(w);if(t.category==type_kind::reference)return true;if(t.category==type_kind::array)return requires_reference(t.target);for(auto b:t.bases)if(requires_reference(b.type))return true;for(auto m:t.members)if(requires_reference(m.type))return true;return false;}
 endpoint binding_argument(id scope,id slot){
  const auto& t=model.checked_type(slot);if(t.category==type_kind::pointer){if(null_pointer_literal())return {};expect("&");}else if(t.category!=type_kind::reference)fail("unsupported binding argument",failure::unsupported);else if(take("unconnected"))return {};
  auto n=name();const auto& g=model.semantic();auto str=g.string_index.find(n);if(str==g.string_index.end())fail("unknown binding object",failure::semantic);
  for(;;){auto i=g.identity_index.find({scope,str->second,kind::object});if(i!=g.identity_index.end()){auto w=g.object_where.at(i->second);auto target=g.objects.at(w).type;auto converted=model.convert_binding_target(slot,{w,0,target});if(!converted)fail("binding type mismatch",failure::semantic);return *converted;}if(!scope)break;scope=g.identities.at(scope).scope;}fail("unknown binding object",failure::semantic);
 }
 struct pending_binding {size_t member; std::string target; source_ref source; std::string path; endpoint resolved{}; id rule_destination{};};
 struct pending_write {size_t member; std::string target; init_write value; bool copy; uint64_t relative_offset; id type;};
 std::string binding_name(id slot){if(model.checked_type(slot).category==type_kind::pointer){if(null_pointer_literal())return {};expect("&");}else if(model.checked_type(slot).category==type_kind::reference&&take("unconnected"))return {};return path_name();}
 std::string path_name(){auto n=name();for(;;){if(take(".")){n+="."+name();}else if(take("[")){if(current.kind!=source::token_kind::number)fail("expected array index");n+="["+std::string(current.text)+"]";advance();expect("]");}else return n;}}
 endpoint path_tail(endpoint e,const std::string& n,size_t pos,bool indirect=false){endpoint root{};std::vector<indirect_step> steps;while(pos<n.size()){if(indirect&&model.checked_type(e.type).category==type_kind::reference){if(steps.empty()&&!root.type)root=e;else steps.push_back({e.offset,e.type});e={0,0,model.checked_type(e.type).target};}const auto& t=model.checked_type(e.type);if(n[pos]=='.'){auto end=n.find_first_of(".[",++pos);auto key=n.substr(pos,end-pos);const auto& g=model.semantic();auto str=g.string_index.find(key);auto hit=str==g.string_index.end()?project_model::member_match{}:model.find_member(e.type,str->second);if(hit.ambiguous)fail("ambiguous member path",failure::semantic);bool found=hit.value.has_value();if(found){e.offset+=hit.value->offset;e.type=hit.value->type;}if(!found){auto msg="unknown member path; path="+n+"; member="+key+"; owner="+type_audit(e.type)+"; offset="+std::to_string(e.offset);if(t.category==type_kind::reference||t.category==type_kind::pointer)msg+="; indirect traversal requires resolved binding endpoint";fail(msg.c_str(),failure::semantic);}pos=end==std::string::npos?n.size():end;}else{auto end=n.find(']',++pos);if(end==std::string::npos)fail("unterminated array path",failure::semantic);uint64_t i{};auto r=std::from_chars(n.data()+pos,n.data()+end,i);if(t.category!=type_kind::array){auto m=model.index_member(e.type);if(!m)fail("invalid array path: type is not indexed",failure::semantic);e.offset+=m->offset;e.type=m->type;}const auto& array=model.checked_type(e.type);if(r.ec!=std::errc{}||r.ptr!=n.data()+end||array.category!=type_kind::array||i>=array.count)fail("invalid array path: index out of bounds",failure::semantic);e.offset+=i*model.checked_type(array.target).abi.size;e.type=array.target;pos=end+1;}}if(root.type){steps.push_back({e.offset,e.type});root.indirect=model.add_indirect_path(std::move(steps));return root;}return e;}
 std::string identity_name(id who) const {const auto& g=model.semantic();std::string r;while(who){const auto& i=g.identities.at(who);r=g.strings.at(i.name)+(r.empty()?"":"::"+r);who=i.scope;}return r;}
 std::string type_audit(id w) const {const auto& t=model.checked_type(w);auto r=identity_name(t.who)+" [WHO="+std::to_string(t.who)+", WHERE="+std::to_string(w)+", kind="+std::to_string(static_cast<unsigned>(t.category))+"]";if(t.target)r+=" target="+identity_name(model.checked_type(t.target).who)+" WHERE="+std::to_string(t.target);for(auto b:t.bases)r+=" base="+identity_name(model.checked_type(b.type).who)+" WHERE="+std::to_string(b.type)+" offset="+std::to_string(b.offset);return r;}
 endpoint named_target(id scope,const std::string& n,id wanted,const std::vector<member>& members,bool& relative,source_ref at={},const std::string& destination={},id slot=0){relative=false;if(n.empty())return {};auto pos=n.find_first_of(".[");if(pos==std::string::npos)pos=n.size();auto root=n.substr(0,pos);const auto& g=model.semantic();endpoint e{};bool found=false;for(auto m:members)if(g.strings.at(g.identities.at(m.who).name)==root){if(found)fail("ambiguous construction target",failure::semantic);e={0,m.offset,m.type};found=true;relative=true;}if(!found){auto str=g.string_index.find(root);if(str!=g.string_index.end())for(;;){auto i=g.identity_index.find({scope,str->second,kind::object});if(i!=g.identity_index.end()){auto w=g.object_where.at(i->second);e={w,0,g.objects[w].type};found=true;break;}if(!scope)break;scope=g.identities.at(scope).scope;}}if(!found)fail(("unknown construction target: "+n).c_str(),failure::semantic);binding_error_location=at;e=path_tail(e,n,pos,slot!=0);binding_error_location={};auto converted=slot?model.convert_binding_target(slot,e):std::optional<endpoint>{e};if(!converted||(!slot&&e.type!=wanted)){binding_error_location=at;auto msg="binding target type; destination="+destination+"; source="+n+"; source offset="+std::to_string(e.offset)+"; expected="+type_audit(wanted)+"; actual="+type_audit(e.type);fail(msg.c_str(),failure::semantic);}return *converted;}
 // Transient lookup view; inherited members remain owned by their declaring type in G.
 std::vector<member> visible_members(const std::vector<member>& own,const std::vector<base_member>& bases){
  SE7_COUNT(visible_calls,1);SE7_COUNT(visible_own_copies,own.size());auto out=own;const auto& g=model.semantic();auto key=[&](const member& m){return g.identities.at(m.who).name;};
  for(auto b:bases){const auto& t=model.checked_type(b.type);for(auto m:visible_members(t.members,t.bases)){if(std::any_of(own.begin(),own.end(),[&](auto x){return key(x)==key(m);}))continue;m.offset+=b.offset;SE7_COUNT(visible_inherited_copies,1);out.push_back(m);}}
  return out;
 }
 void default_constructor(id scope,const std::vector<member>& members,std::vector<std::pair<size_t,init_write>>& defaults,std::vector<pending_binding>& bindings,std::vector<pending_write>& body,size_t own_count){
  auto member_index=[&](const std::string& n){const auto& g=model.semantic();size_t found=members.size();for(size_t i=0;i<members.size();++i)if(g.strings.at(g.identities.at(members[i].who).name)==n){if(found!=members.size())fail("ambiguous constructor member",failure::semantic);found=i;}if(found==members.size())fail("unknown constructor member",failure::semantic);return found;};
  std::set<size_t> seen;if(take(":")){do{auto p=provenance();auto i=member_index(name());if(i>=own_count)fail("inherited member initializer list",failure::semantic);if(!seen.insert(i).second)fail("duplicate initializer",failure::semantic);auto t=members[i].type;auto k=model.checked_type(t).category;expect("(");if(k==type_kind::reference||k==type_kind::pointer){std::erase_if(bindings,[&](const auto& b){
 if(b.member!=i)return false;
 if(b.rule_destination)model.clear_member_binding(b.rule_destination);
 return true;
});bindings.push_back({i,binding_name(t),p});}else{std::erase_if(defaults,[&](auto& v){return v.first==i;});defaults.emplace_back(i,string_literal()?string_initializer(t,0):scalar(t,0,scope));}expect(")");}while(take(","));}
  // Track explicit body assignments once per type, before any folding.
  struct assignment_site {uint32_t file,source,offset,length;};
  flat_index<std::string,assignment_site> previous;
  auto diagnostic_site=[&](assignment_site at){cw::server::diagnostic_location loc{};loc.source=at.source;loc.offset=at.offset;loc.length=at.length;if(at.file){const auto& snap=store.get(at.file);auto f=diagnostics.add_snapshot(snap.path,snap.bytes);loc=diagnostics.locate(f,at.offset,at.length);loc.source=at.source;}return loc;};
  expect("{");while(!take("}")){auto at=current;auto p=provenance();auto path=path_name();auto pos=path.find_first_of(".[");if(pos==std::string::npos)pos=path.size();auto i=member_index(path.substr(0,pos));expect("=");auto destination=path_tail({0,0,members[i].type},path,pos,true);auto t=model.endpoint_type(destination);auto k=model.checked_type(t).category;
   auto warn_override=[&]{
    assignment_site site{at.file,at.source,at.offset,at.length};
    auto [old,inserted]=previous.emplace(path,site);
    if(!inserted){auto first=diagnostic_site(old->second);auto next=diagnostic_site(site);diagnostics.emit(cw::server::diagnostic(cw::server::diagnostics::project_duplicate_initialization,operation).location(first).related(next,"Overriding assignment").build());old->second=site;}
   };
   if(k==type_kind::pointer||k==type_kind::reference){auto target=binding_name(t);bindings.push_back({i,std::move(target),p,path,destination});expect(";");warn_override();continue;}if(destination.indirect)fail("indirect scalar destination unsupported",failure::unsupported);if(string_literal()){body.push_back({i,{},string_initializer(t,0),false,destination.offset,t});expect(";");warn_override();continue;}if(k!=type_kind::primitive&&k!=type_kind::enumeration)fail("non-scalar constructor assignment",failure::unsupported);if(k!=type_kind::enumeration&&current.kind==source::token_kind::identifier&&current.text!="true"&&current.text!="false"&&!find_constant(scope,std::string(current.text)))body.push_back({i,path_name(),{},true,destination.offset,t});else body.push_back({i,{},scalar(t,0,scope),false,destination.offset,t});expect(";");warn_override();}
 }
 // Non-default constructors are syntax only; never produce initialization operations.
 void ignored_constructor(){balanced(")");if(take("noexcept")){if(take("("))balanced(")");}if(take("=")){if(!take("delete")&&!take("default"))fail("constructor specifier");expect(";");return;}if(take(";"))return;if(take(":")){do{name();while(take("::"))name();if(take("("))balanced(")");else if(take("{"))balanced("}");else fail("constructor initializer syntax");}while(take(","));}expect("{");balanced("}");take(";");}
 bool has_construction(id w) const {const auto& t=model.checked_type(w);const auto& g=model.semantic();if(g.default_bindings.contains(w)||g.construction_writes.contains(w))return true;if(t.category==type_kind::array)return has_construction(t.target);for(auto b:t.bases)if(has_construction(b.type))return true;for(auto m:t.members)if(has_construction(m.type))return true;return false;}
 void objects(id scope){bool ext=take("extern");bool stat=take("static");if((ext&&stat)||(stat&&current.text=="extern"))fail("conflicting storage specifiers",failure::semantic);auto t=field_type(scope);do{auto mt=prefix(t);auto p=provenance();auto n=declarator_name(mt);mt=suffix(mt);auto w=model.declare_object(model.who(scope,n,kind::object),mt,p);bool init=take("=")||current.text=="{";auto k=model.checked_type(mt).category;if(init&&(k==type_kind::reference||k==type_kind::pointer)){bool brace=take("{");auto target=binding_argument(scope,mt);if(brace)expect("}");model.define_object(w);if(k!=type_kind::reference||target.object)model.bind({w,0,mt},target,p);continue;}std::vector<init_write> writes;std::vector<default_binding> ab;std::vector<std::string> ap;if(init){initializer(mt,0,writes,scope,&ab,&ap);for(size_t j=0;j<ab.size();++j)ab[j].target=named_target(scope,ap[j],model.checked_type(ab[j].slot).target,{},ab[j].relative,ab[j].source,n+"@"+std::to_string(ab[j].offset),ab[j].slot); }if(!ext||init){if(!model.default_reference_ready(mt,0,ab))fail("reference object initialization not supported",failure::unsupported);model.define_object(w,writes,ab);}}while(take(","));expect(";");}
 std::string index_attribute(){if(!take("["))return {};expect("[");expect("cw");expect("::");expect("index");expect("(");auto n=name();expect(")");expect("]");expect("]");return n;}
 void register_index(id w,const std::string& n){if(n.empty())return;const auto& t=model.checked_type(w);for(auto m:visible_members(t.members,t.bases))if(model.semantic().strings.at(model.semantic().identities.at(m.who).name)==n){model.set_index_member(w,m);return;}fail("unknown index member",failure::semantic);}
 endpoint member_binding_target(id scope,id target_who,id slot,
                                bool& relative,source_ref at,const std::string& destination) {
  const auto& g=model.semantic();
  const auto name=g.identities.at(target_who).name;
  // The WHO is available at the declaration, even if the MEMBER is completed later.
  const auto* found=model.member_by_who(target_who);
  if(!found)
   return named_target(scope,g.strings.at(name),model.checked_type(slot).target,{},relative,at,destination,slot);
  relative=true;
  const endpoint target{0,found->offset,found->type};
  if(auto converted=model.convert_binding_target(slot,target)) return *converted;
  binding_error_location=at;
  const auto message="binding target type; destination="+destination+"; source="+g.strings.at(name)+
   "; source offset="+std::to_string(found->offset)+"; expected="+
   type_audit(model.checked_type(slot).target)+"; actual="+type_audit(found->type);
  fail(message.c_str(),failure::semantic);
 }
 void record(id scope){auto s=provenance();auto k=current.text=="struct"?type_kind::structure:current.text=="class"?type_kind::class_type:type_kind::union_type;advance();auto index=index_attribute();auto n=name();if(current.text=="<")n=specialization_name(scope,n);const auto& g=model.semantic();auto str=g.string_index.find(n);if(str!=g.string_index.end()&&g.identity_index.contains({scope,str->second,kind::alias}))fail("type conflicts with alias",failure::semantic);auto who=model.who(scope,n,kind::type);auto w=model.declare_type(who,k,s);if(take(";"))return;std::vector<id> bases;if(take(":")){do{if(current.text=="public"||current.text=="private"||current.text=="protected")advance();bases.push_back(field_type(scope));}while(take(","));}expect("{");if(model.checked_type(w).complete)fail("duplicate record definition",failure::semantic);project_model::record_writer writer(model,w,bases);bool default_ctor=false;std::vector<pending_binding> bindings;std::vector<std::tuple<size_t,default_binding,std::string>> aggregate_bindings;std::vector<pending_write> body;std::vector<std::pair<size_t,init_write>> defaults;while(!take("}")){
   if(current.text=="public"||current.text=="private"||current.text=="protected"){advance();expect(":");continue;}
   if(current.text=="enum"){enum_decl(who);continue;}
   if(current.text=="using"||current.text=="typedef"){alias_decl(who);continue;}
   if(current.text=="struct"||current.text=="class"||current.text=="union"){record(who);continue;}
   if(current.text=="operator"){operator_method(who,true);continue;}
   id self_type=0;if(current.text==n){advance();if(current.text=="("){advance();if(take(")")){if(default_ctor)fail("duplicate default constructor",failure::semantic);default_ctor=true;if(take("=")){expect("default");expect(";");continue;}std::vector<base_member> pending_bases;for(auto b:bases)pending_bases.push_back({b,0});auto visible=visible_members(model.checked_type(w).members,pending_bases);default_constructor(who,visible,defaults,bindings,body,writer.count());}else ignored_constructor();continue;}self_type=w;}
   auto t=self_type?self_type:field_type(who);do{auto mt=prefix(t);auto p=provenance();if(current.text=="operator"){operator_method(who,false);goto next_member;}auto m=declarator_name(mt);if(take("(")){ordinary_method();goto next_member;}if(default_ctor)fail("members after default constructor unsupported",failure::unsupported);mt=suffix(mt);if(k==type_kind::union_type&&model.checked_type(mt).category==type_kind::reference)fail("union reference member",failure::semantic);if(take("=")||current.text=="{"){if(k!=type_kind::union_type&&(model.checked_type(mt).category==type_kind::reference||model.checked_type(mt).category==type_kind::pointer)){bool brace=take("{");auto target=binding_name(mt);
id target_who=0;
if(bases.empty()&&!target.empty()&&target.find_first_of(".[:")==std::string::npos)
 target_who=model.who(who,target,kind::member);
const auto destination=target_who ? model.who(who,m,kind::member) : 0;
if(destination)model.declare_member_binding(destination,target_who);
bindings.push_back({writer.count(),target_who ? std::string{} : std::move(target),p,{}, {},destination});if(brace)expect("}");}else{if(k==type_kind::union_type)fail("union member defaults unsupported",failure::unsupported);std::vector<init_write> writes;std::vector<default_binding> ab;std::vector<std::string> ap;initializer(mt,0,writes,who,&ab,&ap);for(size_t j=0;j<ab.size();++j)aggregate_bindings.emplace_back(writer.count(),ab[j],std::move(ap[j]));for(auto& v:writes)defaults.emplace_back(writer.count(),std::move(v));}}writer.append({model.who(who,m,kind::member),mt,0,p});}while(take(","));expect(";");next_member:;
  }expect(";");writer.finish();register_index(w,index);SE7_PHASE(construction);std::vector<init_write> writes;for(auto& [i,v]:defaults){v.offset+=model.checked_type(w).members[i].offset;writes.push_back(std::move(v));}if(!writes.empty())model.set_defaults(w,std::move(writes));const auto& record_type=model.checked_type(w);const auto inherited=record_type.bases.empty()||(aggregate_bindings.empty()&&bindings.empty()&&body.empty())?std::vector<member>{}:visible_members(record_type.members,record_type.bases);const auto& placed=record_type.bases.empty()?record_type.members:inherited;project_model::construction_writer construction(model,w);construction.use_resolved_paths();for(auto& [i,b,n]:aggregate_bindings){b.offset+=placed.at(i).offset;b.target=named_target(who,n,model.checked_type(b.slot).target,placed,b.relative,b.source,identity_name(placed.at(i).who)+"@"+std::to_string(b.offset),b.slot);construction.binding(b);}for(const auto& b:bindings){const auto& m=placed.at(b.member);endpoint dst{};if(b.resolved.type&&!b.resolved.indirect){dst=b.resolved;dst.offset+=m.offset;}else if(b.path.empty()){dst={0,m.offset,m.type};}else{auto pos=b.path.find_first_of(".[");binding_error_location=b.source;dst=path_tail({0,m.offset,m.type},b.path,pos==std::string::npos?b.path.size():pos,true);binding_error_location={};}auto slot=model.endpoint_type(dst);bool relative=false;auto destination=b.path.empty()?identity_name(m.who):identity_name(who)+"::"+b.path;auto target=b.rule_destination?member_binding_target(who,model.member_binding_target(b.rule_destination),slot,relative,b.source,destination):named_target(who,b.target,model.checked_type(slot).target,placed,relative,b.source,destination,slot);construction.binding({dst.offset,slot,target,relative,b.source,dst,b.rule_destination,model.member_binding_target(b.rule_destination)},true);}for(auto& b:body){const auto& m=placed.at(b.member);bool relative=false;endpoint target{};if(b.copy)target=named_target(who,b.target,b.type,placed,relative);construction.write({m.offset+b.relative_offset,b.type,target,relative,std::move(b.value),b.copy});}construction.finish(true);}

 using TE=template_expression; using TT=template_type; using TA=template_argument; using TD=template_definition; using TM=template_member;
 struct resolved_arg {bool is_type; int64_t value;};
 id template_find(id scope,const std::string& n){for(;;){auto i=templates.names.find({scope,n});if(i!=templates.names.end())return i->second;if(!scope)break;scope=model.semantic().identities.at(scope).scope;}fail("unknown template",failure::semantic);}
 TE expression_atom(const TD& d){if(take("(")){auto e=expression(d);expect(")");return e;}if(take("-")){TE e;e.kind=TE::op::subtract;e.left=std::make_shared<TE>();e.right=std::make_shared<TE>(expression_atom(d));return e;}for(size_t i=0;i<d.parameters.size();++i)if(!d.parameters[i].second&&current.text==d.parameters[i].first){advance();return {TE::op::parameter,static_cast<int64_t>(i),{}, {}};}int64_t v{};auto t=current.text;auto r=std::from_chars(t.data(),t.data()+t.size(),v);if(r.ec!=std::errc{}||r.ptr!=t.data()+t.size())fail("integer template expression");advance();return {TE::op::literal,v,{},{}};}
 TE expression(const TD& d){auto e=expression_atom(d);while(current.text=="+"||current.text=="-"){bool add=take("+");if(!add)expect("-");e={add?TE::op::add:TE::op::subtract,0,std::make_shared<TE>(e),std::make_shared<TE>(expression_atom(d))};}return e;}
 int64_t evaluate(const TE& e,const std::vector<resolved_arg>& a){if(e.kind==TE::op::literal)return e.value;if(e.kind==TE::op::parameter)return a.at(static_cast<size_t>(e.value)).value;auto x=evaluate(*e.left,a),y=evaluate(*e.right,a);if(e.kind==TE::op::add){if((y>0&&x>INT64_MAX-y)||(y<0&&x<INT64_MIN-y))fail("template integer overflow",failure::semantic);return x+y;}if((y<0&&x>INT64_MAX+y)||(y>0&&x<INT64_MIN+y))fail("template integer overflow",failure::semantic);return x-y;}
 TT type_expression(const TD& d){TT t;bool found=false;for(size_t i=0;i<d.parameters.size();++i)if(d.parameters[i].second&&current.text==d.parameters[i].first){advance();t.kind=TT::op::parameter;t.value=static_cast<id>(i);found=true;break;}if(!found){auto n=std::string(current.text);id f=0;bool known=false;for(auto scope=d.scope;;scope=model.semantic().identities.at(scope).scope){auto it=templates.names.find({scope,n});if(it!=templates.names.end()){f=it->second;known=true;break;}if(!scope)break;}if(known){advance();t.kind=TT::op::application;t.value=f;t.arguments=arguments(f,d);}else{t.value=field_type(d.scope);}}return t;}
 TT indirect_expression(TT t){while(current.text=="*"||current.text=="&"){bool ptr=take("*");if(!ptr)expect("&");TT next;next.kind=ptr?TT::op::pointer:TT::op::reference;next.element=std::make_shared<TT>(std::move(t));t=std::move(next);}return t;}
 std::vector<TA> arguments(id f,const TD& context){expect("<");std::vector<TA> a;auto params=templates.definitions.at(f).parameters;for(size_t i=0;i<params.size();++i){if(i)expect(",");TA v;if(params[i].second)v.type=std::make_shared<TT>(indirect_expression(type_expression(context)));else v.integer=expression(context);a.push_back(std::move(v));}expect(">");return a;}
 std::vector<resolved_arg> resolve_arguments(const std::vector<TA>& a,const std::vector<resolved_arg>& env){std::vector<resolved_arg> out;for(auto& v:a)out.push_back(v.type?resolved_arg{true,resolve_type(*v.type,env)}:resolved_arg{false,evaluate(v.integer,env)});return out;}
 id resolve_type(const TT& t,const std::vector<resolved_arg>& a){switch(t.kind){case TT::op::concrete:return t.value;case TT::op::parameter:return static_cast<id>(a.at(t.value).value);case TT::op::application:return materialize(t.value,resolve_arguments(t.arguments,a));case TT::op::pointer:return model.derive(resolve_type(*t.element,a),type_kind::pointer);case TT::op::reference:return model.derive(resolve_type(*t.element,a),type_kind::reference);case TT::op::array:{auto n=evaluate(t.count,a);if(n<=0)fail("invalid dependent array bound",failure::semantic);return model.derive(resolve_type(*t.element,a),type_kind::array,static_cast<uint64_t>(n));}}fail("invalid template type");}
 std::string instance_name(id f,const std::vector<resolved_arg>& a){auto n=templates.definitions.at(f).name+"<";for(auto v:a)n+=(v.is_type?"t":"i")+std::to_string(v.value)+",";return n+">";}
 id materialize(id f,const std::vector<resolved_arg>& a){auto& d=templates.definitions.at(f);auto n=instance_name(f,a);auto key=std::make_pair(f,n);if(templates.active.contains(key))fail("recursive template layout",failure::semantic);if(auto w=lookup(d.scope,n,false)){if(!model.checked_type(w).complete)fail("incomplete specialization",failure::semantic);return w;}if(!templates.active.insert(key).second)fail("recursive template layout",failure::semantic);auto who=model.who(d.scope,n,kind::type);auto w=model.declare_type(who,type_kind::structure,d.source);std::vector<id> bases;for(auto& b:d.bases)bases.push_back(resolve_type(b,a));project_model::record_writer writer(model,w,bases);for(auto& m:d.members)writer.append({model.who(who,m.name,kind::member),resolve_type(m.type,a),0,m.source});writer.finish();register_index(w,d.index_member);SE7_PHASE(construction);const auto& placed=model.checked_type(w).members;project_model::construction_writer construction(model,w);construction.use_resolved_paths();std::vector<init_write> writes;for(size_t i=0;i<d.members.size();++i){auto& m=d.members[i];auto v=placed.at(i);if(m.initialization==TM::init::binding){bool relative=false;auto visible=visible_members(placed,model.checked_type(w).bases);auto target=named_target(who,m.target,model.checked_type(v.type).target,visible,relative,m.source,identity_name(v.who),v.type);construction.binding({v.offset,v.type,target,relative,m.source});}for(auto x:m.writes){x.offset+=v.offset;writes.push_back(std::move(x));}}if(!writes.empty())model.set_defaults(w,std::move(writes));construction.finish();templates.active.erase(key);return w;}
 id template_instance(id scope,const std::string& n){auto f=template_find(scope,n);TD context;context.scope=scope;return materialize(f,resolve_arguments(arguments(f,context),{}));}
 std::string specialization_name(id scope,const std::string& n){auto f=template_find(scope,n);TD context;context.scope=scope;return instance_name(f,resolve_arguments(arguments(f,context),{}));}
 void template_decl(id scope){auto p=provenance();expect("template");expect("<");if(take(">")){record(scope);return;}TD d;d.scope=scope;d.source=p;do{bool type=take("typename")||take("class");if(!type)expect("int");auto n=name();for(auto& v:d.parameters)if(v.first==n)fail("duplicate template parameter",failure::semantic);d.parameters.emplace_back(n,type);}while(take(","));expect(">");expect("struct");if(take("[")){expect("[");expect("cw");expect("::");expect("index");expect("(");d.index_member=name();expect(")");expect("]");expect("]");}d.name=name();if(take(":")){do{take("public");d.bases.push_back(type_expression(d));}while(take(","));}expect("{");while(!take("}")){auto base=type_expression(d);do{TM m;m.type=indirect_expression(base);m.source=provenance();m.name=name();if(take("(")){ordinary_method();break;}while(take("[")){TT t;t.kind=TT::op::array;t.element=std::make_shared<TT>(std::move(m.type));t.count=expression(d);expect("]");m.type=std::move(t);}if(take("=")||current.text=="{"){if(take("{")){expect("}");m.initialization=TM::init::empty;}else if(m.type.kind==TT::op::reference||m.type.kind==TT::op::pointer){m.initialization=TM::init::binding;if(m.type.kind==TT::op::reference){if(!take("unconnected"))m.target=path_name();}else if(!null_pointer_literal()){expect("&");m.target=path_name();}}else if(m.type.kind==TT::op::concrete){m.initialization=TM::init::scalar;m.writes.push_back(scalar(m.type.value,0,scope));}else fail("dependent nonempty initializer unsupported",failure::unsupported);}d.members.push_back(std::move(m));if(!take(",")){expect(";");break;}}while(true);}expect(";");if(!templates.names.emplace(std::make_pair(scope,d.name),static_cast<id>(templates.definitions.size())).second)fail("duplicate template",failure::semantic);templates.definitions.push_back(std::move(d));}

 void report(failure k,const char* message){cw::server::diagnostic_location loc{};auto at=current.file?current:last;if(binding_error_location.source){auto file=input.file_for_source(binding_error_location.source);if(file){at.file=file;at.source=binding_error_location.source;at.offset=binding_error_location.offset;at.length=0;}}if(at.file){const auto& snap=store.get(at.file);auto f=diagnostics.add_snapshot(snap.path,snap.bytes);loc=diagnostics.locate(f,at.offset,at.length);loc.source=at.source;}cw::server::emit_compiler_failure(diagnostics,operation,k,loc,message);}
public:
 header_parser(project_model& m,source::compilation_context& c,const source::source_store& s,cw::server::diagnostic_collection& d,cw::server::operation_id op={},template_resolver* shared=nullptr):model(m),templates(shared?*shared:local_templates),input(c),store(s),diagnostics(d),operation(op){}
 void declarations(id scope,bool nested=false){while(current.kind!=source::token_kind::end){if(nested&&take("}"))return;if(take(";"))continue;if(take("namespace")){auto ns=model.who(scope,name(),kind::scope);while(take("::"))ns=model.who(ns,name(),kind::scope);expect("{");declarations(ns,true);take(";");continue;}if(current.text=="template"){template_decl(scope);continue;}if(current.text=="enum"){enum_decl(scope);continue;}if(current.text=="using"||current.text=="typedef"){alias_decl(scope);continue;}if(current.text!="struct"&&current.text!="class"&&current.text!="union"){objects(scope);continue;}record(scope);}if(nested)fail("unterminated namespace");}
 bool parse(){SE7_PHASE(parser);try{advance();declarations(input.scope_id());return true;}catch(const parse_error& e){report(e.category,e.what());}catch(const std::invalid_argument& e){report(failure::semantic,e.what());}catch(const std::overflow_error& e){report(failure::semantic,e.what());}catch(const std::runtime_error& e){if(!diagnostics.has_errors())report(failure::semantic,e.what());}return false;}
};
}
