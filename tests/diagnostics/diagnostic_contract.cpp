#include "diagnostics/compiler_diagnostics.hpp"
#include "diagnostics/diagnostic_formatter.hpp"
#include "diagnostics/diagnostic_registry.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
using namespace cw::server;
unsigned checks=0;
void check(bool value, const char* label) {
    if (!value) throw std::runtime_error(label);
    ++checks;
}
int main() try {
    { diagnostic_collection shared; auto text=std::make_shared<const std::string>("a\r\nb\rc\n"); auto id=shared.add_snapshot("shared.h",text); check(shared.add_snapshot("shared.h",text)==id,"shared identity"); check(shared.sources().find(id)->text==text,"no copy"); check(shared.locate(id,5).line==3,"CRLF and CR"); text.reset(); check(shared.sources().line_text(id,3)=="c","snapshot lifetime"); }
    check(diagnostic_descriptors.size()==68, "all descriptors registered");
#define V5_DIAGNOSTIC(symbol, number) \
    check(diagnostics::symbol.id.value()==number && diagnostic_registry.find(diagnostic_id{number}) && \
        diagnostic_registry.find(diagnostic_id{number})->name==diagnostics::symbol.name, #symbol);
#include "diagnostic_catalog.inc"
#undef V5_DIAGNOSTIC
    check(!diagnostic_registry.find(diagnostic_id{0}), "invalid id");
    diagnostic_collection d;
    const auto file=d.add_source("fixture.hpp", "one\n\tbad;\n");
    auto loc=d.locate(file,5,3);
    check(loc.offset==5 && loc.length==3 && loc.line==2 && loc.column==2, "byte coordinates");
    check(loc.file_id==file && loc.has_range(), "source identity");
    d.emit(diagnostic(diagnostics::project_duplicate_initialization,operation_id{9}).location(loc).detail("first warning").build());
    check(!d.has_errors() && d.records().size()==1, "warning not failure");
    emit_compiler_failure(d,operation_id{9},compiler_failure_kind::semantic,loc,"unknown member");
    check(d.has_errors() && d.records().size()==2,"error state");
    check(d.records()[1].operation.value()==9 && d.records()[1].id.value()==2025,"operation correlation");
    check(compiler_descriptor(compiler_failure_kind::lexical).id.value()==2017,"lexical id");
    check(compiler_descriptor(compiler_failure_kind::preprocessing).id.value()==2019,"preprocessing id");
    check(compiler_descriptor(compiler_failure_kind::syntax).id.value()==2025,"syntax id");
    check(compiler_descriptor(compiler_failure_kind::unsupported).id.value()==2025,"unsupported id");
    std::ostringstream rendered; format_diagnostics(rendered,d);
    auto text=rendered.str();
    check(text.find("Unknown diagnostic")==std::string::npos,"2034 registered");
    check(text.find("fixture.hpp:2:2:")!=std::string::npos,"formatter coordinates");
    check(text.find("detail: unknown member")!=std::string::npos && text.find('^')!=std::string::npos,"source range and detail");
    d.sort_deterministic();
    check(d.records()[0].id.value()==2025 && d.records()[1].id.value()==2034,"deterministic ordering");
    d.clear(); check(d.empty()&&!d.has_errors(),"clear operation");
    bool invalid=false; try{(void)compiler_descriptor(compiler_failure_kind::none);}catch(const std::invalid_argument&){invalid=true;}
    check(invalid,"reject none failure");
    {
        diagnostic_collection a,b,x,y;
        auto snapshot=std::make_shared<const std::string>("first\nsecond\n");
        auto af=a.add_snapshot("z.h",snapshot);
        auto bf=b.add_source("a.h","other\n");
        auto br=b.add_snapshot("z.h",snapshot);
        auto al=a.locate(af,0,5); al.source=2;
        auto bl=b.locate(bf,0,5); bl.source=1;
        auto related=b.locate(br,6,6); related.source=3;
        a.emit(diagnostic(diagnostics::project_duplicate_initialization,operation_id{9}).location(al).build());
        b.emit(diagnostic(diagnostics::project_duplicate_initialization,operation_id{9}).location(bl).related(related,"winner").build());
        x.merge(a); x.merge(b); y.merge(b); y.merge(a);
        a.clear(); b.clear(); x.sort_deterministic(); y.sort_deterministic();
        std::ostringstream xx,yy; format_diagnostics(xx,x); format_diagnostics(yy,y);
        check(xx.str()==yy.str(),"merge order independent");
        check(x.records()[0].location.source==1,"project order");
        check(xx.str().find("z.h:2:1: note: winner")!=std::string::npos,"related rendering");
        check(x.sources().line_text(x.records()[0].related[0].location.file_id,2)=="second","related remap");
        check(x.records()[0].related[0].location.file_id==x.records()[1].location.file_id,"snapshot dedup");
        check(x.sources().find(x.records()[1].location.file_id)->text==snapshot,"shared bytes");
        bool rejected=false; try{x.merge(x);}catch(const std::invalid_argument&){rejected=true;} check(rejected,"self merge");
    }
    std::cout<<"DIAGNOSTICS_CORE_PASS "<<checks<<" checks\n";
    return 0;
} catch(const std::exception& e){std::cerr<<"DIAGNOSTICS_CORE_FAIL "<<e.what()<<'\n';return 1;}
