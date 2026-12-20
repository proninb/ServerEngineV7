#pragma once
// Direct cursor over immutable bytes. No stored lexical sequence.
#include "../source_manager/source_store.hpp"
#include <string_view>
namespace se7::source {
enum class token_kind { end, identifier, number, literal, punctuation, invalid };
struct token { token_kind kind; uint32_t offset,length; std::string_view text; bool line_start{}; };
class cursor {
 std::shared_ptr<const std::string> bytes;
 size_t pos{};
 bool first=true;
 static bool alpha(char c) { return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'; }
 static bool digit(char c) { return c>='0'&&c<='9'; }
 char at(size_t n) const { return n<bytes->size()?(*bytes)[n]:'\0'; }
 token make(token_kind k,size_t start) {
  bool beginning=first;
  if(k!=token_kind::end) first=false;
  return {k,static_cast<uint32_t>(start),static_cast<uint32_t>(pos-start),std::string_view(*bytes).substr(start,pos-start),beginning};
 }
 // Longest operator match; only examine characters with the same prefix.
 void punctuation(char c) {
  const char n=at(pos);
  switch(c) {
   case '<': if(n=='<'){++pos;if(at(pos)=='=')++pos;}else if(n=='='){++pos;if(at(pos)=='>')++pos;} break;
   case '>': if(n=='>'){++pos;if(at(pos)=='=')++pos;}else if(n=='=')++pos; break;
   case '-': if(n=='>'){++pos;if(at(pos)=='*')++pos;}else if(n=='-'||n=='=')++pos; break;
   case '.': if(n=='.'&&at(pos+1)=='.')pos+=2;else if(n=='*')++pos; break;
   case '+': if(n=='+'||n=='=')++pos; break;
   case '&': if(n=='&'||n=='=')++pos; break;
   case '|': if(n=='|'||n=='=')++pos; break;
   case ':': if(n==':')++pos; break;
   case '#': if(n=='#')++pos; break;
   case '=': case '!': case '*': case '/': case '%': case '^': if(n=='=')++pos; break;
   default: break;
  }
 }
public:
 explicit cursor(const snapshot& s):bytes(s.bytes) { if(!bytes) throw std::invalid_argument("null snapshot"); }
 // The directive reader consumes a complete logical line. No backwards search.
 void resume_after_directive(uint32_t n) {
  if(n>bytes->size()) throw std::out_of_range("cursor seek");
  pos=n;first=true;
 }
 uint32_t offset() const noexcept { return static_cast<uint32_t>(pos); }
 token next() {
  while(pos<bytes->size()) {
   char c=at(pos);
   if(c=='\n'){++pos;first=true;continue;}
   if(c==' '||c=='\t'||c=='\r'||c=='\v'||c=='\f'){++pos;continue;}
   if(c=='/'&&at(pos+1)=='/'){pos+=2;while(pos<bytes->size()&&at(pos)!='\n')++pos;continue;}
   if(c=='/'&&at(pos+1)=='*'){
    auto start=pos;pos+=2;
    while(pos<bytes->size()&&!(at(pos)=='*'&&at(pos+1)=='/')){if(at(pos)=='\n')first=true;++pos;}
    if(pos==bytes->size())return make(token_kind::invalid,start);
    pos+=2;continue;
   }
   break;
  }
  auto start=pos;if(pos==bytes->size())return make(token_kind::end,start);
  char c=at(pos++);
  if(alpha(c)){while(alpha(at(pos))||digit(at(pos)))++pos;return make(token_kind::identifier,start);}
  if(digit(c)||(c=='.'&&digit(at(pos)))){while(alpha(at(pos))||digit(at(pos))||at(pos)=='.'||at(pos)=='\''||((at(pos)=='+'||at(pos)=='-')&&(at(pos-1)=='e'||at(pos-1)=='E'||at(pos-1)=='p'||at(pos-1)=='P')))++pos;return make(token_kind::number,start);}
  if(c=='"'||c=='\''){while(pos<bytes->size()){char x=at(pos++);if(x==c)return make(token_kind::literal,start);if(x=='\n'||x=='\r'){auto t=make(token_kind::invalid,start);if(x=='\n')first=true;return t;}if(x=='\\'&&pos<bytes->size())++pos;}return make(token_kind::invalid,start);}
  punctuation(c);
  return make(std::string_view("{}[]();:,.?~!+-*/%&|^<>=#").find(c)!=std::string_view::npos?token_kind::punctuation:token_kind::invalid,start);
 }
 token peek() const {auto copy=*this;return copy.next();}
};
}
