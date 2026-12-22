#pragma once

#include "../source_manager/source_store.hpp"

#include <optional>
#include <string_view>

namespace se7::source {

enum class token_kind { end, identifier, number, literal, punctuation, invalid };

struct token {
    token_kind kind;
    uint32_t offset, length;
    std::string_view text;
    bool line_start{};
};

class cursor {
    std::shared_ptr<const std::string> bytes_;
    const char* begin_{};
    const char* current_{};
    const char* end_{};
    bool first_=true;

    struct borrowed {};
    cursor(const cursor& other,borrowed) noexcept
        : begin_(other.begin_),current_(other.current_),end_(other.end_),first_(other.first_) {}

    static bool alpha(char c) noexcept {
        return (c>='a' && c<='z') || (c>='A' && c<='Z') || c=='_';
    }

    static bool digit(char c) noexcept { return c>='0' && c<='9'; }
    static bool identifier_char(char c) noexcept { return alpha(c) || digit(c); }

    token emit(token_kind kind,const char* start) noexcept {
        const bool first=first_;
        if (kind!=token_kind::end) first_=false;
        return {kind,static_cast<uint32_t>(start-begin_),static_cast<uint32_t>(current_-start),
                {start,static_cast<size_t>(current_-start)},first};
    }

    // Return the start of an unterminated comment so next() can report its span.
    const char* skip_trivia() noexcept {
        while (current_!=end_) {
            switch (*current_) {
            case '\n': first_=true; [[fallthrough]];
            case ' ': case '\t': case '\r': case '\v': case '\f': ++current_; continue;
            case '/':
                if (end_-current_<2) return nullptr;
                if (current_[1]=='/') {
                    current_+=2;
                    while (current_!=end_ && *current_!='\n') ++current_;
                    continue;
                }
                if (current_[1]=='*') {
                    const auto start=current_;
                    current_+=2;
                    while (current_!=end_) {
                        const char c=*current_++;
                        if (c=='\n') first_=true;
                        if (c=='*' && current_!=end_ && *current_=='/') break;
                    }
                    if (current_==end_) return start;
                    ++current_;
                    continue;
                }
                return nullptr;
            default: return nullptr;
            }
        }
        return nullptr;
    }

    token identifier() noexcept {
        const auto start=current_++;
        while (current_!=end_ && identifier_char(*current_)) ++current_;
        return emit(token_kind::identifier,start);
    }

    bool starts_number() const noexcept {
        return current_!=end_ &&
               (digit(*current_) || (*current_=='.' && end_-current_>=2 && digit(current_[1])));
    }

    token number() noexcept {
        const auto start=current_++;
        while (current_!=end_) {
            const auto c=*current_;
            if (!(identifier_char(c) || c=='.' || c=='\'' ||
                  ((c=='+' || c=='-') && (current_[-1]=='e' || current_[-1]=='E' ||
                                         current_[-1]=='p' || current_[-1]=='P')))) break;
            ++current_;
        }
        return emit(token_kind::number,start);
    }

    token literal() noexcept {
        const auto start=current_++;
        const auto quote=*start;
        while (current_!=end_) {
            const char c=*current_++;
            if (c==quote) return emit(token_kind::literal,start);
            if (c=='\n' || c=='\r') {
                const auto result=emit(token_kind::invalid,start);
                if (c=='\n') first_=true;
                return result;
            }
            if (c=='\\' && current_!=end_) ++current_;
        }
        return emit(token_kind::invalid,start);
    }

    bool take_raw(char c) noexcept {
        if (current_==end_ || *current_!=c) return false;
        ++current_;
        return true;
    }

    bool punctuation(char c) noexcept {
        switch(c) {
        case '{': case '}': case '[': case ']': case '(': case ')':
        case ';': case ',': case '?': case '~': return true;
        case '<': if(take_raw('<')) take_raw('='); else if(take_raw('=')) take_raw('>'); break;
        case '>': if(take_raw('>')) take_raw('='); else take_raw('='); break;
        case '-': if(take_raw('>')) take_raw('*'); else if(!take_raw('-')) take_raw('='); break;
        case '.':
            if(end_-current_>=2 && current_[0]=='.' && current_[1]=='.') current_+=2;
            else take_raw('*');
            break;
        case '+': if(!take_raw('+')) take_raw('='); break;
        case '&': if(!take_raw('&')) take_raw('='); break;
        case '|': if(!take_raw('|')) take_raw('='); break;
        case ':': case '#': take_raw(c); break;
        case '=': case '!': case '*': case '/': case '%': case '^': take_raw('='); break;
        default: return false;
        }
        return true;
    }

public:
    explicit cursor(const snapshot& source) : bytes_(source.bytes) {
        if (!bytes_) throw std::invalid_argument("null snapshot");
        begin_=current_=bytes_->data();
        end_=begin_+bytes_->size();
    }

    [[nodiscard]] uint32_t offset() const noexcept {return static_cast<uint32_t>(current_-begin_);}

    void resume_after_directive(uint32_t offset) {
        if (offset>bytes_->size()) throw std::out_of_range("cursor seek");
        current_=begin_+offset;
        first_=true;
    }

    // Direct operations consume leading trivia. An unterminated comment is
    // left pending so a subsequent next() still reports the original span.
    bool skip_space() noexcept {
        if (const auto bad=skip_trivia()) {current_=bad;return false;}
        return true;
    }

    // At a grammar boundary, after skip_space(). Keep maximal munch for
    // operators (e.g. & vs &&) and keyword boundaries (int vs integer).
    bool boundary() const noexcept {
        return current_==end_ || (first_ && *current_=='#' &&
            (end_-current_==1 || current_[1]!='#'));
    }

    char leading() const noexcept {return current_==end_ ? 0 : *current_;}
    bool at_identifier() const noexcept {return alpha(leading());}

    bool accepts(std::string_view spelling) const noexcept {
        if(current_==end_ || spelling.empty() || *current_!=spelling.front()) return false;
        if(alpha(*current_)) {
            const auto size=spelling.size();
            return size<=static_cast<size_t>(end_-current_) &&
                std::string_view(current_,size)==spelling &&
                (current_+size==end_ || !identifier_char(current_[size]));
        }
        switch(*current_) {
        case '{': case '}': case '[': case ']': case '(': case ')':
        case ';': case ',': return spelling.size()==1;
        default:
            if(starts_number())return peek().text==spelling;
            cursor probe(*this,borrowed{});
            ++probe.current_;
            return probe.punctuation(*current_) &&
                std::string_view(current_,static_cast<size_t>(probe.current_-current_))==spelling;
        }
    }

    bool consume(std::string_view spelling) noexcept {
        if(!accepts(spelling)) return false;
        current_+=spelling.size();
        first_=false;
        return true;
    }

    bool match(char c) noexcept {
        if (!skip_space() || !take_raw(c)) return false;
        first_=false;
        return true;
    }

    bool match_keyword(std::string_view word) noexcept {
        if (word.empty() || !skip_space() || word.size()>static_cast<size_t>(end_-current_)) return false;
        const auto after=current_+word.size();
        if (std::string_view(current_,word.size())!=word ||
            (after!=end_ && identifier_char(*after))) return false;
        current_=after;
        first_=false;
        return true;
    }

    std::optional<token> read_identifier() noexcept {
        if (!skip_space() || current_==end_ || !alpha(*current_)) return std::nullopt;
        return identifier();
    }

    std::optional<token> read_number() noexcept {
        return skip_space() && starts_number() ? std::optional<token>{number()} : std::nullopt;
    }

    std::optional<token> read_literal() noexcept {
        if (!skip_space() || current_==end_ || (*current_!='"' && *current_!='\'')) return std::nullopt;
        return literal();
    }

    // The caller has consumed the opening delimiter. Raw operations require
    // an input region where bypassing preprocess directives is permitted.
    bool skip_balanced(char open,char close) noexcept {
        if (open==close) return false;
        auto p=current_;
        size_t depth=1;
        while(p!=end_) {
            const char c=*p++;
            if(c==open) ++depth;
            else if(c==close && !--depth) {
                current_=p;
                first_=false;
                return true;
            } else if(c=='"' || c=='\'') {
                while(p!=end_) {
                    const char part=*p++;
                    if(part==c || part=='\n' || part=='\r') break;
                    if(part=='\\' && p!=end_) ++p;
                }
            } else if(c=='/' && p!=end_) {
                if(*p=='/') {
                    ++p;
                    while(p!=end_ && *p!='\n') ++p;
                } else if(*p=='*') {
                    ++p;
                    while(p!=end_) {
                        if(*p++=='*' && p!=end_ && *p=='/') {++p;break;}
                    }
                }
            }
        }
        current_=end_;
        return false;
    }

    token next() noexcept {
        if (const auto bad=skip_trivia()) return emit(token_kind::invalid,bad);
        const auto start=current_;
        if (start==end_) return emit(token_kind::end,start);
        if (alpha(*start)) return identifier();
        if (starts_number()) return number();
        if (*start=='"' || *start=='\'') return literal();
        ++current_;
        return emit(punctuation(*start)?token_kind::punctuation:token_kind::invalid,start);
    }

    token peek() const noexcept {
        cursor lookahead(*this,borrowed{});
        return lookahead.next();
    }
};

} // namespace se7::source
