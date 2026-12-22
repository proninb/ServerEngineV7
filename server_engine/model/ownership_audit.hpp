#pragma once
#include <cstdint>
#include <ostream>
namespace se7::ownership {
struct counters {
 uint64_t macro_expansions{};
 uint64_t intern_calls{};
 uint64_t intern_misses{};
 uint64_t identity_calls{};
 uint64_t identity_misses{};
 uint64_t index_locates{};
 uint64_t index_probes{};
 uint64_t index_rebuilds{};
 uint64_t index_rehashed{};
 uint64_t index_entry_growth{};
 uint64_t member_append{};
 uint64_t member_growth{};
 uint64_t visible_calls{};
 uint64_t visible_own_copies{};
 uint64_t visible_inherited_copies{};
 uint64_t endpoint_checks{};
 uint64_t endpoint_member_visits{};
 uint64_t construction_validations{};
 uint64_t binding_validations{};
 uint64_t write_validations{};
 uint64_t collect_calls{};
 uint64_t object_definitions{};
 uint64_t shm_growth{};
 uint64_t shm_old_bytes{};
 uint64_t qualified_member_copies{};
 uint64_t type_growth{};
 uint64_t string_growth{};
 uint64_t identity_growth{};
};
inline thread_local counters c;
inline void report(std::ostream& o){o<<"ownership"<<" intern_calls="<<c.intern_calls<<" intern_misses="<<c.intern_misses<<" identity_calls="<<c.identity_calls<<" identity_misses="<<c.identity_misses<<" index_locates="<<c.index_locates<<" index_probes="<<c.index_probes<<" index_rebuilds="<<c.index_rebuilds<<" index_rehashed="<<c.index_rehashed<<" index_entry_growth="<<c.index_entry_growth<<" member_append="<<c.member_append<<" member_growth="<<c.member_growth<<" visible_calls="<<c.visible_calls<<" visible_own_copies="<<c.visible_own_copies<<" visible_inherited_copies="<<c.visible_inherited_copies<<" endpoint_checks="<<c.endpoint_checks<<" endpoint_member_visits="<<c.endpoint_member_visits<<" construction_validations="<<c.construction_validations<<" binding_validations="<<c.binding_validations<<" write_validations="<<c.write_validations<<" collect_calls="<<c.collect_calls<<" object_definitions="<<c.object_definitions<<" shm_growth="<<c.shm_growth<<" shm_old_bytes="<<c.shm_old_bytes<<" qualified_member_copies="<<c.qualified_member_copies<<" type_growth="<<c.type_growth<<" string_growth="<<c.string_growth<<" identity_growth="<<c.identity_growth<<"\n";}
}
#ifdef SE7_OWNERSHIP_AUDIT
#define SE7_COUNT(k,v) (::se7::ownership::c.k += (v))
#else
#define SE7_COUNT(k,v) ((void)0)
#endif

#ifdef SE7_PHASE_PROFILE
#include <array>
#include <chrono>

namespace se7::ownership {
enum class phase { parser, preprocessor, identity, abi, construction, count };
using clock = std::chrono::steady_clock;
inline thread_local phase current = phase::count;
inline thread_local clock::time_point started;
inline thread_local std::array<clock::duration,static_cast<unsigned>(phase::count)> elapsed{};

class phase_scope {
    phase previous = current;
    bool changed;
public:
    explicit phase_scope(phase next) : changed(next!=previous) {
        if (!changed) return;
        const auto now=clock::now();
        if (previous!=phase::count) elapsed[static_cast<unsigned>(previous)]+=now-started;
        current=next;
        started=now;
    }
    ~phase_scope() {
        if (!changed) return;
        const auto now=clock::now();
        elapsed[static_cast<unsigned>(current)]+=now-started;
        current=previous;
        started=now;
    }
};

inline void report_phases(std::ostream& out) {
    constexpr std::array names{"parser_other", "preprocessor", "identity", "abi", "construction"};
    out<<"phase_ms";
    for (unsigned i=0;i<names.size();++i)
        out<<" "<<names[i]<<"="<<std::chrono::duration<double,std::milli>(elapsed[i]).count();
    out<<"\n";
}
}
#define SE7_PHASE(p) ::se7::ownership::phase_scope phase_scope_##__LINE__(::se7::ownership::phase::p)
#else
#define SE7_PHASE(p) ((void)0)
#endif
