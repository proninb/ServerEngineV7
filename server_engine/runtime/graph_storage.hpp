#pragma once

#include "runtime_query.hpp"
#include "../diagnostics/compiler_diagnostics.hpp"
#include <cassert>
#include <cstring>
#include <compare>


#include "../model/identity_registry.hpp"
#include "../model/source_ref.hpp"
#include "../model/construction_value.hpp"
#include <functional>
#include <optional>
#include <array>

#include <algorithm>
#include <bit>
#include <limits>
#include <vector>

namespace se7::runtime {

enum class endpoint_step_kind : std::uint8_t { member, base, array_element, dereference, dynamic_index };

struct endpoint_step {
    endpoint_step_kind kind;
    std::uint64_t local{};
    index index_object{};
    std::span<const endpoint_step> index_path{};
    std::int32_t origin{};
};

struct binding_order {
    index project_order{};
    index source{};
    index local_order{};
    auto operator<=>(const binding_order&) const = default;
};

struct enum_constant {
    type_ref type;
    std::int64_t value{};
    source_ref source;
};

struct explicit_write {
    std::uint64_t offset{};
    std::span<const std::byte> bytes;
    source_ref source;
    std::span<const endpoint_step> path{};
};

struct explicit_binding {
    std::span<const endpoint_step> destination;
    index target_who{};
    source_ref source;
};

struct default_initializer {
    index member{};
    cw::server::construction_value value;
    source_ref source;
    std::optional<index> copy_from;
    index bind_target_who{};
};

// One generation owns both its tables and its SHM image.
// BUILD mutations require exclusive access while the pools can grow.
class graph_storage {
    identity_registry identities_;
    se7::flat_index<index,type_ref> aliases_;
    se7::flat_index<index,enum_constant> constants_;
    std::vector<index> locations_{0};
    struct derived_key {
        type_ref child;
        derived_type_kind kind;
        std::uint64_t payload;
        bool operator==(const derived_key&) const = default;
    };
    struct derived_hash {
        std::size_t operator()(const derived_key& key) const noexcept {
            return se7::mix_key(key.child.value() ^ se7::mix_key(key.payload) ^
                                se7::mix_key(static_cast<unsigned>(key.kind)));
        }
    };
    std::vector<named_type_record> layouts_{1};
    std::vector<derived_type_record> derived_{1};
    se7::flat_index<derived_key, index, derived_hash> canonical_;
    std::vector<bool> type_identities_{false};
    std::vector<range> member_ranges_{1};
    std::vector<range> base_ranges_{1};
    struct default_write {
        std::uint64_t bits;
        index offset;
        std::uint8_t byte_mask;
        std::uint8_t copy_size{};
        index target_who{};
        source_ref source{};
    };
    struct construction_record {
        range writes;
        bool registered{};
        bool prepared{};
        range operations;
        std::size_t binding_count{};
    };
    std::vector<construction_record> construction_{1};
    std::vector<default_write> default_writes_;
    struct initialization_operation {
        std::uint64_t offset;
        std::uint64_t stride_or_bits;
        std::uint64_t repeat;
        range child;
        std::uint8_t byte_mask;
        index target_who{};
        source_ref source{};
    };
    std::vector<initialization_operation> initialization_operations_;
    std::vector<construction_record> derived_construction_{1};
    std::vector<member_record> members_;
    std::vector<base_record> bases_;
    std::vector<object_record> objects_{1};

    std::vector<std::uint64_t> object_offsets_{0};
    std::vector<index> object_parents_{0};
    std::vector<range> child_ranges_;
    std::vector<index> children_;
    bool tree_ready_{};
    std::vector<std::byte> shm_;
    std::vector<static_connection> connections_{1};
    se7::flat_index<std::uint64_t,index> connection_slots_;
    std::size_t indexed_connections_=1;
    struct connection_origin {
        source_ref source;
        binding_order order;
        index who{};
        bool ordered{};
        index deferred_target{};
    };
    std::vector<connection_origin> connection_origins_{1};
    struct deferred_binding { index slot; index target_who; };
    std::vector<deferred_binding> deferred_bindings_;
    std::vector<bool> connection_identities_{false};

    cw::server::diagnostic_collection& diagnostics_;
    cw::server::operation_id operation_;
    bool exhausted_{};
    std::vector<source_ref> declarations_{1};
    std::vector<source_ref> definitions_{1};
    using source_resolver=std::function<cw::server::diagnostic_location(source_ref)>;
    source_resolver resolve_source_;

    cw::server::diagnostic_location locate(source_ref at) const {
        if (at.source && resolve_source_) return resolve_source_(at);
        cw::server::diagnostic_location location{};
        location.source=at.source;
        location.offset=at.offset;
        return location;
    }

    bool fail(std::string_view detail,source_ref at={},source_ref previous={},
              std::string_view note="Previous definition is here",
              const cw::server::diagnostic_descriptor& descriptor=cw::server::diagnostics::project_semantic_error) {
        auto diagnostic=cw::server::diagnostic(descriptor,operation_);
        diagnostic.location(locate(at)).message(detail);
        if (previous.source) diagnostic.related(locate(previous),note);
        diagnostics_.emit(std::move(diagnostic).build());
        return false;
    }

    bool capacity_error() {
        exhausted_=true;
        return fail("G or SHM capacity exceeded",{},{},"",cw::server::diagnostics::project_graph_capacity);
    }

    template<class T>
    bool pool_fits(const std::vector<T>& pool,std::size_t count,
                   std::size_t limit=UINT32_MAX) {
        const auto maximum=(std::min)(limit,pool.max_size());
        assert(pool.size()<=maximum);
        return count<=maximum-pool.size() || capacity_error();
    }

    bool prepare_identity(index who,source_ref at) {
        if (!who || (who<locations_.size() && locations_[who]))
            return fail("Duplicate or invalid G identity",at);
        if (who>=locations_.max_size()) return capacity_error();
        if (who>=locations_.size()) locations_.resize(std::size_t(who)+1);
        return true;
    }

    bool check_subobject(type_layout owner,type_ref child,index offset,source_ref at) {
        const auto abi=layout_of(child);
        return (abi.size && offset<=owner.size && abi.size<=owner.size-offset &&
                !(offset%abi.alignment) && owner.alignment>=abi.alignment) ||
                fail("Invalid subobject layout",at);
    }

public:
    explicit graph_storage(cw::server::diagnostic_collection& diagnostics,
                           cw::server::operation_id operation={},source_resolver resolve={})
        : diagnostics_(diagnostics),operation_(operation),resolve_source_(std::move(resolve)) {}

    [[nodiscard]] const identity_registry& identities() const noexcept { return identities_; }

    index who(index scope,std::string name,kind category) {
        return identities_.identify(scope,identities_.intern(std::move(name)),category);
    }

    [[nodiscard]] type_ref find_type(index scope,std::string_view name,bool parents=true) const {
        const auto key=identities_.find_name(name);
        if (!key) return {};
        for (;;) {
            const auto who=identities_.find(scope,key,kind::type);
            const auto type=type_ref::make(type_ref_kind::named,who);
            if (named_slot(type)) return type;
            const auto alias=identities_.find(scope,key,kind::alias);
            if (const auto entry=aliases_.find(alias);entry!=aliases_.end()) return entry->second;
            if (!scope || !parents) return {};
            scope=identities_.identities.at(scope).scope;
        }
    }

    bool declare_alias(index who,type_ref target,source_ref at={}) {
        if (exhausted_) return false;
        if (!who || who>=identities_.identities.size() ||
            identities_.identities[who].category!=kind::alias || !contains_type(target))
            return fail("Invalid type alias",at);
        const auto& identity=identities_.identities[who];
        if (identities_.find(identity.scope,identity.name,kind::type))
            return fail("Type alias conflicts with TYPE",at);
        if (const auto prior=aliases_.find(who);prior!=aliases_.end()) {
            if (prior->second==target) return true;
            return fail("Conflicting type alias",at);
        }
        aliases_.emplace(who,target);
        return true;
    }

    bool declare_constant(index who,type_ref type,std::int64_t value,source_ref at={}) {
        if (exhausted_) return false;
        const auto slot=named_slot(type);
        if (!who || who>=identities_.identities.size() ||
            identities_.identities[who].category!=kind::constant ||
            !slot || layouts_[slot].kind!=named_type_kind::enumeration)
            return fail("Invalid enum constant",at);
        if (const auto prior=constants_.find(who);prior!=constants_.end())
            return fail("Redefinition of enum constant",at,prior->second.source);
        constants_.emplace(who,enum_constant{type,value,at});
        return true;
    }

    [[nodiscard]] std::optional<enum_constant> find_constant(index scope,std::string_view name) const {
        const auto key=identities_.find_name(name);
        if (!key) return std::nullopt;
        for (;;) {
            const auto who=identities_.find(scope,key,kind::constant);
            if (const auto value=constants_.find(who);value!=constants_.end()) return value->second;
            if (!scope) return std::nullopt;
            scope=identities_.identities.at(scope).scope;
        }
    }

    [[nodiscard]] bool exhausted() const noexcept { return exhausted_; }

    static constexpr type_ref intrinsic(intrinsic_type type) noexcept {
        return type_ref::make(type_ref_kind::intrinsic, static_cast<index>(type));
    }

    [[nodiscard]] index named_slot(type_ref type) const {
        if (type.kind() != type_ref_kind::named || type.payload() >= type_identities_.size() ||
            !type_identities_[type.payload()])
            return 0;
        return locations_[type.payload()];
    }

    [[nodiscard]] type_layout layout_of(type_ref type) const {
        // V4 intrinsic_layout for the Windows x64 target.
        static constexpr std::array<index,22> widths{
            0,0,1,1,1,1,2,1,2,4,2,2,4,4,4,4,8,8,4,8,8,8
        };
        if (type.kind()==type_ref_kind::intrinsic && type.payload()<widths.size()) {
            if (const auto width=widths[type.payload()]) return {width,width};
        } else if (type.kind()==type_ref_kind::named) {
            if (const auto abi=layouts_.at(named_slot(type)).abi;abi.size) return abi;
        } else if (type.kind()==type_ref_kind::derived && type.payload() && type.payload()<derived_.size()) {
            const auto& record=derived_.at(type.payload());
            switch (record.kind) {
            case derived_type_kind::pointer:
            case derived_type_kind::lvalue_reference:
            case derived_type_kind::rvalue_reference:
                return {8,8};
            case derived_type_kind::const_qualified:
            case derived_type_kind::volatile_qualified:
                return layout_of(record.child);
            case derived_type_kind::bounded_array: {
                auto abi=layout_of(record.child);
                if (!abi.size || record.payload>UINT64_MAX/abi.size) return {};
                abi.size*=record.payload;
                return abi;
            }
            case derived_type_kind::unbounded_array:
                break;
            }
        }
        return {};
    }

    type_ref derive(type_ref child, derived_type_kind kind, std::uint64_t payload=0,source_ref at={}) {
        if (exhausted_) return {};
        if (!child.valid() || kind>derived_type_kind::unbounded_array ||
            ((kind==derived_type_kind::bounded_array)!=(payload!=0)))
            { fail("invalid derived type",at); return {}; }
        if (child.kind()==type_ref_kind::named && !named_slot(child)) { fail("Unknown named child",at); return {}; }
        if (child.kind()==type_ref_kind::derived && child.payload()>=derived_.size())
            { fail("unknown derived child",at); return {}; }
        if (child.kind()==type_ref_kind::intrinsic && child.payload()>static_cast<index>(intrinsic_type::nullptr_type))
            { fail("unknown intrinsic child",at); return {}; }
        // V4 graph::derive checks the child after peeling qualifiers.
        auto unqualified=child;
        bool child_reference=false;
        while (unqualified.kind()==type_ref_kind::derived) {
            const auto& record=derived_.at(unqualified.payload());
            if (record.kind!=derived_type_kind::const_qualified &&
                record.kind!=derived_type_kind::volatile_qualified) {
                child_reference=record.kind==derived_type_kind::lvalue_reference ||
                          record.kind==derived_type_kind::rvalue_reference;
                break;
            }
            unqualified=record.child;
        }
        const bool array_or_reference=kind==derived_type_kind::bounded_array ||
            kind==derived_type_kind::unbounded_array ||
            kind==derived_type_kind::lvalue_reference || kind==derived_type_kind::rvalue_reference;
        if ((child_reference && (array_or_reference || kind==derived_type_kind::pointer)) ||
            (unqualified==intrinsic(intrinsic_type::void_type) && array_or_reference))
            { fail(child_reference && kind==derived_type_kind::pointer ?
                "Pointer to reference is not allowed" : "Invalid derived child category",at,{},"",
                child_reference && kind==derived_type_kind::pointer
                    ? cw::server::diagnostics::project_pointer_to_reference
                    : cw::server::diagnostics::project_semantic_error); return {}; }
        const derived_key key{child,kind,payload};
        if (auto entry=canonical_.find(key);entry!=canonical_.end())
            return type_ref::make(type_ref_kind::derived,entry->second);
        if (!pool_fits(derived_,1,std::size_t(type_ref::maximum_payload)+1)) return {};
        if (!pool_fits(derived_construction_,1)) return {};
        const auto slot=static_cast<index>(derived_.size());
        const auto reference=type_ref::make(type_ref_kind::derived,slot);
        assert(reference);
        ensure_capacity(derived_,std::size_t(slot)+1);
        ensure_capacity(derived_construction_,std::size_t(slot)+1);
        canonical_.emplace(key,slot);
        derived_.push_back({payload,child,kind});
        derived_construction_.push_back({});
        return reference;
    }

    [[nodiscard]] std::span<const base_record> bases_of(type_ref type) const {
        const auto entries = base_ranges_.at(named_slot(type));
        return std::span<const base_record>(bases_).subspan(entries.begin, entries.count);
    }

    type_ref declare_type(index who,named_type_kind kind=named_type_kind::structure,source_ref at={}) {
        if (exhausted_) return {};
        const auto type=type_ref::make(type_ref_kind::named,who);
        if (!type) { fail("runtime type WHO",at); return {}; }
        if (who<type_identities_.size() && type_identities_[who]) {
            if (layouts_[locations_[who]].kind!=kind) { fail("Conflicting TYPE declaration",at,declarations_[locations_[who]],"Previous declaration is here"); return {}; }
            return type;
        }
        if (!pool_fits(layouts_,1) || !pool_fits(member_ranges_,1) ||
            !pool_fits(base_ranges_,1) || !pool_fits(construction_,1) || !prepare_identity(who,at)) return {};
        const auto slot=static_cast<index>(layouts_.size());
        ensure_capacity(layouts_,std::size_t(slot)+1);
        ensure_capacity(member_ranges_,std::size_t(slot)+1);
        ensure_capacity(base_ranges_,std::size_t(slot)+1);
        if (who>=type_identities_.size()) type_identities_.resize(std::size_t(who)+1);
        named_type_record record{};
        record.kind=kind;
        ensure_capacity(declarations_,std::size_t(slot)+1);
        ensure_capacity(definitions_,std::size_t(slot)+1);
        ensure_capacity(construction_,std::size_t(slot)+1);
        layouts_.push_back(record);
        declarations_.push_back(at);
        definitions_.push_back({});
        member_ranges_.push_back({});
        construction_.push_back({});
        base_ranges_.push_back({});
        locations_[who]=slot;
        type_identities_[who]=true;
        return type;
    }

    bool complete_type(type_ref type,type_layout abi,std::span<const member_record> members={},
                       std::span<const base_record> bases={},source_ref at={}) {
        const auto slot=named_slot(type);
        if (exhausted_) return false;
        if (!slot) return fail("Unknown TYPE",at);
        if (layouts_[slot].abi.size) return fail("Redefinition of TYPE",at,definitions_[slot],"Previous definition is here",
                        cw::server::diagnostics::project_type_redefinition);
        if (!abi.size || !std::has_single_bit(abi.alignment) || abi.size % abi.alignment)
            return fail("Invalid TYPE layout",at);
        for (auto member : members) if (!check_subobject(abi,member.type,member.offset,at)) return false;
        for (auto base : bases) if (!check_subobject(abi,base.type,base.offset,at)) return false;


        if (!pool_fits(members_,members.size()) || !pool_fits(bases_,bases.size())) return false;
        const range member_range{static_cast<index>(members_.size()), static_cast<index>(members.size())};
        const range base_range{static_cast<index>(bases_.size()), static_cast<index>(bases.size())};
        const auto member_end = static_cast<index>(members_.size() + members.size());
        const auto base_end = static_cast<index>(bases_.size() + bases.size());
        ensure_capacity(members_, member_end);
        ensure_capacity(bases_, base_end);
        members_.insert(members_.end(), members.begin(), members.end());
        bases_.insert(bases_.end(), bases.begin(), bases.end());
        layouts_[slot].abi=abi;
        definitions_[slot]=at;
        member_ranges_[slot]=member_range;
        base_ranges_[slot]=base_range;
        return true;
    }

    // Unfinished members belong to this definition. Finish publishes one dense range.
    class record_writer {
        graph_storage& graph_;
        index slot_{};
        std::vector<member_record> members_;
        index pack_{};
        std::uint64_t extent_{};
        index alignment_{1};
        source_ref source_;
        bool open_{};
        bool failed_{};

    public:
        record_writer(graph_storage& graph,type_ref type,index pack=8,source_ref at={})
            : graph_(graph),slot_(graph.named_slot(type)),pack_(pack),source_(at) {
            if (graph_.exhausted_) return;
            if (!slot_ || !std::has_single_bit(pack_) || pack_>16) {
                graph_.fail("Cannot open MEMBER range",at);
                return;
            }
            const auto& record=graph_.layouts_[slot_];
            if (record.abi.size) {
                graph_.fail("Redefinition of TYPE",at,graph_.definitions_[slot_],
                    "Previous definition is here",cw::server::diagnostics::project_type_redefinition);
                return;
            }
            if (record.kind==named_type_kind::enumeration) {
                graph_.fail("ENUM has no MEMBER range",at);
                return;
            }
            open_=true;
        }

        record_writer(const record_writer&)=delete;
        record_writer& operator=(const record_writer&)=delete;

        [[nodiscard]] std::size_t count() const noexcept { return members_.size(); }

        bool append(member_record member,source_ref at={}) {
            if (!open_ || failed_) return false;
            const auto abi=graph_.layout_of(member.type);
            if (!abi.size) {
                failed_=true;
                return graph_.fail("Incomplete MEMBER ABI",at.source ? at : source_,{},"",
                                   cw::server::diagnostics::project_incomplete_member);
            }
            if (!graph_.pool_fits(members_,1)) { failed_=true; return false; }
            const auto effective=(std::min)(abi.alignment,pack_);
            const auto alignment=(std::max)(alignment_,effective);
            const bool is_union=graph_.layouts_[slot_].kind==named_type_kind::union_type;
            const auto offset=is_union ? 0 : align_record(extent_,effective);
            const auto extent=is_union ? (std::max)(extent_,abi.size) : extend_record(offset,abi.size);
            if (align_record((std::max)(extent,std::uint64_t{1}),alignment)>UINT32_MAX) {
                failed_=true;
                return graph_.capacity_error();
            }
            member.offset=static_cast<index>(offset);
            members_.push_back(member);
            alignment_=alignment;
            extent_=extent;
            return true;
        }

        bool finish() {
            if (!open_ || failed_ || graph_.exhausted_) return false;
            auto& record=graph_.layouts_[slot_];
            if (record.abi.size)
                return graph_.fail("Redefinition of TYPE",source_,graph_.definitions_[slot_],
                    "Previous definition is here",cw::server::diagnostics::project_type_redefinition);
            if (!graph_.pool_fits(graph_.members_,members_.size())) return false;
            const auto begin=static_cast<index>(graph_.members_.size());
            graph_.ensure_capacity(graph_.members_,graph_.members_.size()+members_.size());
            graph_.members_.insert(graph_.members_.end(),members_.begin(),members_.end());
            record.abi={align_record((std::max)(extent_,std::uint64_t{1}),alignment_),alignment_};
            record.nonvirtual_size=static_cast<index>(extent_);
            record.empty=record.kind!=named_type_kind::union_type && count()==0;
            graph_.member_ranges_[slot_]={begin,static_cast<index>(count())};
            graph_.definitions_[slot_]=source_;
            open_=false;
            return true;
        }
    };

    bool complete_record(type_ref type,std::span<const member_record> declarations,
                         index pack=8,std::span<const type_ref> direct_bases={},
                         bool polymorphic=false,source_ref at={},
                         std::span<const source_ref> member_sites={},
                         std::span<const source_ref> base_sites={}) {
        if (exhausted_) return false;
        const auto slot=named_slot(type);
        if (!slot) return fail("Unknown record TYPE",at);
        const auto record=layouts_[slot];
        if (record.abi.size)
            return fail("Redefinition of TYPE",at,definitions_[slot],"Previous definition is here",
                        cw::server::diagnostics::project_type_redefinition);
        assert(member_sites.empty() || member_sites.size()==declarations.size());
        assert(base_sites.empty() || base_sites.size()==direct_bases.size());
        if (record.kind==named_type_kind::enumeration || !std::has_single_bit(pack) || pack>16 ||
            (record.kind==named_type_kind::union_type && (!direct_bases.empty() || polymorphic)))
            return fail("Invalid record definition",at);
        if (direct_bases.empty() && !polymorphic) {
            record_writer writer(*this,type,pack,at);
            for (std::size_t i=0;i<declarations.size();++i)
                if (!writer.append(declarations[i],member_sites.empty() ? at : member_sites[i])) return false;
            return writer.finish();
        }
        if (!pool_fits(members_,declarations.size()) || !pool_fits(bases_,direct_bases.size())) return false;
        const auto member_begin=static_cast<index>(members_.size());
        const auto base_begin=static_cast<index>(bases_.size());
        ensure_capacity(members_,members_.size()+declarations.size());
        ensure_capacity(bases_,bases_.size()+direct_bases.size());
        members_.resize(members_.size()+declarations.size());
        bases_.resize(bases_.size()+direct_bases.size());
        const record_request request{type,declarations,direct_bases,pack,polymorphic,at,member_sites,base_sites};
        record_job job{record,member_begin,base_begin};
        if (!layout_record(request,job)) {
            members_.resize(member_begin);
            bases_.resize(base_begin);
            if (job.capacity) return capacity_error();
            return fail(job.message,job.site,job.previous,job.note,*job.descriptor);
        }
        layouts_[slot]=job.record;
        definitions_[slot]=at;
        member_ranges_[slot]={member_begin,static_cast<index>(declarations.size())};
        base_ranges_[slot]={base_begin,static_cast<index>(direct_bases.size())};
        return true;
    }

    bool complete_enum(type_ref type,intrinsic_type underlying,source_ref at={}) {
        if (exhausted_) return false;
        const auto slot=named_slot(type);
        if (!slot) return fail("Unknown ENUM TYPE",at);
        auto& record=layouts_[slot];
        if (record.abi.size) return fail("Redefinition of TYPE",at,definitions_[slot],"Previous definition is here",
                        cw::server::diagnostics::project_type_redefinition);
        if (record.kind!=named_type_kind::enumeration ||
            underlying<intrinsic_type::bool_type || underlying>intrinsic_type::unsigned_long_long)
            return fail("Invalid ENUM definition",at);
        const auto base=intrinsic(underlying);
        record.abi=layout_of(base);
        record.underlying=base;
        definitions_[slot]=at;
        return true;
    }

    type_ref add_type(index who,type_layout abi,std::span<const member_record> members={},
                      std::span<const base_record> bases={},source_ref at={}) {
        const auto type=declare_type(who,named_type_kind::structure,at);
        return type && complete_type(type,abi,members,bases,at) ? type : type_ref{};
    }

    bool set_defaults(type_ref type,std::span<const default_initializer> initializers,source_ref at={}) {
        if (exhausted_) return false;
        const auto slot=named_slot(type);
        if (!slot || !layouts_[slot].abi.size) return fail("Incomplete construction TYPE",at);
        auto& program=construction_[slot];
        if (program.registered || program.prepared) return fail("Default construction is already fixed",at);
        if (!pool_fits(default_writes_,initializers.size())) return false;

        const auto first=default_writes_.size();
        ensure_capacity(default_writes_,first+initializers.size());
        const auto member_range=member_ranges_[slot];
        for (const auto& initializer:initializers) {
            const auto site=initializer.source.source ? initializer.source : at;
            if (initializer.member>=member_range.count) {
                default_writes_.resize(first);
                return fail("Unknown default initializer MEMBER",site);
            }
            const auto member=members_[member_range.begin+initializer.member];
            const auto abi=layout_of(member.type);
            const auto scalar=scalar_storage_type(member.type);
            if (initializer.bind_target_who) {
                const auto who=initializer.bind_target_who;
                const auto target=object_where(who);
                if (initializer.copy_from || layouts_[slot].kind==named_type_kind::union_type ||
                    !target || !binding_compatible({member.type,0},{objects_[target].type,0})) {
                    default_writes_.resize(first);
                    return fail("Invalid default BIND operands",site);
                }
                for (std::size_t i=first;i<default_writes_.size();++i)
                    if (default_writes_[i].target_who && default_writes_[i].offset==member.offset) {
                        default_writes_.resize(first);
                        return fail("Duplicate default BIND destination",site);
                    }
                default_writes_.push_back({0,member.offset,0,0,who,site});
                continue;
            }
            if (initializer.copy_from) {
                const auto from=*initializer.copy_from;
                if (!scalar || !abi.size || abi.size>8 || from>=member_range.count ||
                    members_[member_range.begin+from].type!=member.type) {
                    default_writes_.resize(first);
                    return fail("Invalid default COPY operands",site);
                }
                default_writes_.push_back({members_[member_range.begin+from].offset,member.offset,0,
                    static_cast<std::uint8_t>(abi.size)});
                continue;
            }
            const auto value=initializer.value;
            using cw::server::construction_kind;
            if (!scalar || !abi.size || abi.size>8 || !valid_construction(value) ||
                (value.kind!=construction_kind::zero && value.kind!=construction_kind::signed_integer &&
                 value.kind!=construction_kind::unsigned_integer && value.kind!=construction_kind::real)) {
                default_writes_.resize(first);
                return fail("Unsupported literal default initializer",site);
            }
            default_writes_.push_back({value.bits(),member.offset,
                static_cast<std::uint8_t>((1u<<abi.size)-1)});
        }
        program.writes={static_cast<index>(first),static_cast<index>(initializers.size())};
        program.registered=true;
        return true;
    }

    // Freeze only the construction dependencies reachable from this type.
    bool prepare_initialization(type_ref type,source_ref at={}) {
        if (exhausted_) return false;
        if (!layout_of(type).size) return fail("Incomplete construction TYPE",at);
        return prepare_operations(type);
    }

    // A declaration supplies identity and type before storage exists.
    index declare_object(index who,type_ref type,source_ref at={}) {
        if (exhausted_) return 0;
        if (!contains_type(type) || type==intrinsic(intrinsic_type::void_type)) {
            fail("Invalid OBJECT type",at);
            return 0;
        }
        if (const auto existing=object_where(who)) {
            if (objects_[existing].type==type) return existing;
            fail("Conflicting OBJECT declaration",at);
            return 0;
        }
        if (!pool_fits(objects_,1) || !pool_fits(object_offsets_,1) ||
            !pool_fits(object_parents_,1) || !prepare_identity(who,at)) return 0;
        const auto object=static_cast<index>(objects_.size());
        ensure_capacity(objects_,objects_.size()+1);
        ensure_capacity(object_offsets_,object_offsets_.size()+1);
        ensure_capacity(object_parents_,object_parents_.size()+1);
        objects_.push_back({type,0});
        object_offsets_.push_back(0);
        object_parents_.push_back(0);
        locations_[who]=object;
        tree_ready_=false;
        return object;
    }

    index add_object(index who,type_ref type,source_ref at={},index parent=0,
                     std::span<const explicit_write> writes={},
                     std::span<const explicit_binding> bindings={}) {
        if (exhausted_) return 0;
        if (parent>=objects_.size() || (parent && !objects_[parent].live())) {
            fail("Invalid parent OBJECT",at);
            return 0;
        }
        const auto abi=layout_of(type);
        if (!abi.size) { fail("Incomplete OBJECT ABI",at); return 0; }
        for (const auto& write:writes) {
            const auto destination=resolve_type_endpoint(type,0,write.path);
            if (!destination || !scalar_storage_type(destination->type)) {
                fail("Explicit WRITE requires a scalar destination",write.source.source ? write.source : at);
                return 0;
            }
            const auto size=layout_of(destination->type).size;
            if (write.offset>size || write.bytes.size()>size-write.offset) {
                fail("Explicit initializer exceeds destination extent",write.source.source ? write.source : at);
                return 0;
            }
        }
        struct binding_override {
            std::uint64_t offset;
            index target_who;
            source_ref source;
            bool applied{};
        };
        std::vector<binding_override> overrides;
        overrides.reserve(bindings.size());
        for (const auto& binding:bindings) {
            const auto destination=resolve_type_endpoint(type,0,binding.destination);
            const auto target=object_where(binding.target_who);
            if (!destination || !target ||
                !binding_compatible(*destination,{objects_[target].type,0})) {
                fail("Invalid explicit BIND operands",binding.source.source ? binding.source : at);
                return 0;
            }
            overrides.push_back({destination->offset,binding.target_who,binding.source});
        }
        std::stable_sort(overrides.begin(),overrides.end(),[](const auto& a,const auto& b) {
            return a.offset<b.offset;
        });
        auto unique=overrides.begin();
        for (auto item=overrides.begin();item!=overrides.end();++item) {
            if (unique!=overrides.begin() && (unique-1)->offset==item->offset)
                *(unique-1)=*item;
            else *unique++=*item;
        }
        overrides.erase(unique,overrides.end());
        const auto* program=construction_for(type);
        if (program && !program->prepared) {
            fail("OBJECT initialization has not been prepared",at);
            return 0;
        }
        const auto mask=std::uint64_t(abi.alignment-1);
        if (mask>shm_.max_size()-shm_.size()) { capacity_error(); return 0; }
        const auto start=(shm_.size()+mask)&~mask;
        if (abi.size>shm_.max_size()-start) { capacity_error(); return 0; }
        const auto count=program ? program->binding_count : 0;
        if (overrides.size()>UINT32_MAX-count) { capacity_error(); return 0; }
        const auto capacity=count+overrides.size();
        if (!pool_fits(connections_,capacity) || !pool_fits(connection_origins_,capacity) ||
            !pool_fits(deferred_bindings_,capacity)) return 0;
        const auto object=declare_object(who,type,at);
        if (!object) return 0;
        if (objects_[object].live()) { fail("Redefinition of OBJECT",at); return 0; }

        const auto first_connection=static_cast<index>(connections_.size());
        auto connection=first_connection;
        ensure_capacity(connections_,connections_.size()+capacity);
        ensure_capacity(connection_origins_,connection_origins_.size()+capacity);
        ensure_capacity(deferred_bindings_,deferred_bindings_.size()+capacity);
        shm_.resize(static_cast<std::size_t>(start+abi.size));
        connections_.resize(connections_.size()+count);
        connection_origins_.resize(connection_origins_.size()+count);
        if (program) initialize(program->operations,start,connection);
        assert(connection==connections_.size());
        for (auto slot=first_connection;slot<connection && !overrides.empty();++slot) {
            const auto offset=connections_[slot].destination-start;
            auto override=std::ranges::lower_bound(overrides,offset,{},&binding_override::offset);
            if (override==overrides.end() || override->offset!=offset) continue;
            apply_binding(slot,start+offset,override->target_who,override->source);
            override->applied=true;
        }
        for (const auto& override:overrides) {
            if (override.applied) continue;
            const auto slot=static_cast<index>(connections_.size());
            connections_.push_back({});
            connection_origins_.push_back({});
            apply_binding(slot,start+override.offset,override.target_who,override.source);
        }
        for (const auto& write:writes) {
            const auto destination=resolve_type_endpoint(type,0,write.path);
            std::ranges::copy(write.bytes,shm_.begin()+
                static_cast<std::ptrdiff_t>(start+destination->offset+write.offset));
        }
        object_offsets_[object]=start;
        objects_[object].state=object_record::live_bit;
        object_parents_[object]=parent;
        tree_ready_=false;
        return object;
    }

    bool resolve_deferred_bindings() {
        if (exhausted_) return false;
        for (auto pending:deferred_bindings_) {
            if (connection_origins_[pending.slot].deferred_target!=pending.target_who) continue;
            const auto object=object_where(pending.target_who);
            if (!object || !objects_[object].live())
                return fail("BIND target OBJECT has no definition",connection_origins_[pending.slot].source);
        }
        for (auto pending:deferred_bindings_) {
            if (connection_origins_[pending.slot].deferred_target!=pending.target_who) continue;
            const auto object=object_where(pending.target_who);
            store_connection(pending.slot,connections_[pending.slot].destination,object_offsets_[object]);
            connection_origins_[pending.slot].deferred_target=0;
        }
        deferred_bindings_.clear();
        return true;
    }

    index bind_object(index owner,index local,index target,source_ref at={}) {
        const endpoint_step field{endpoint_step_kind::member,local};
        return bind_paths(owner,{&field,1},target,{},at);
    }

    // Resolve source-language paths during BUILD. Runtime reads the resulting offsets.
    index bind_paths(index owner,std::span<const endpoint_step> destination_path,
                     index target,std::span<const endpoint_step> source_path,source_ref at={},
                     index connection_who=0,std::optional<binding_order> order={}) {
        if (exhausted_) return 0;
        const auto destination_endpoint=resolve_endpoint(owner,destination_path);
        const auto source_endpoint=resolve_endpoint(target,source_path);
        if (!destination_endpoint || !source_endpoint) {
            fail("Invalid static BIND path",at);
            return 0;
        }
        if (!binding_compatible(*destination_endpoint,*source_endpoint)) {
            fail("Incompatible BIND target",at);
            return 0;
        }
        const auto destination=destination_endpoint->offset;
        const auto source=source_endpoint->offset;
        index slot=connection_who<locations_.size() ? locations_[connection_who] : 0;
        if (slot) {
            if (connection_who>=connection_identities_.size() || !connection_identities_[connection_who] ||
                connections_[slot].destination!=destination) {
                fail("Conflicting CONNECTION WHO",at);
                return 0;
            }
        } else {
            index_connection_suffix();
            const auto current=connection_slots_.find(destination);
            if (current!=connection_slots_.end()) slot=current->second;
        }
        if (slot && connection_who && connection_origins_[slot].who &&
            connection_origins_[slot].who!=connection_who) {
            fail("Destination already has a different CONNECTION WHO",at);
            return 0;
        }
        if (connection_who) {
            if (connection_who>=locations_.max_size()) { capacity_error(); return 0; }
            if (connection_who>=locations_.size()) locations_.resize(std::size_t(connection_who)+1);
            if (connection_who>=connection_identities_.size())
                connection_identities_.resize(std::size_t(connection_who)+1);
        }
        const auto incoming=order.value_or(binding_order{});
        bool replace=true;
        if (slot) {
            const auto& prior=connection_origins_[slot];
            if (order && prior.ordered && incoming==prior.order) {
                fail("Duplicate CONNECTION assignment order",at,prior.source,"Other assignment is here");
                return 0;
            }
            replace=!prior.ordered || (order && incoming>prior.order);
            const auto winner=replace ? at : prior.source;
            const auto loser=replace ? prior.source : at;
            auto warning=cw::server::diagnostic(cw::server::diagnostics::project_duplicate_initialization,operation_);
            warning.location(locate(winner)).message("Connection destination is assigned more than once");
            if (loser.source) warning.related(locate(loser),"Overridden assignment is here");
            diagnostics_.emit(std::move(warning).build());
        } else {
            if (!pool_fits(connections_,1) || !pool_fits(connection_origins_,1)) return 0;
            slot=static_cast<index>(connections_.size());
            ensure_capacity(connections_,connections_.size()+1);
            ensure_capacity(connection_origins_,connection_origins_.size()+1);
            connection_slots_.emplace(destination,slot);
            connections_.push_back({});
            connection_origins_.push_back({});
            ++indexed_connections_;
        }
        auto& origin=connection_origins_[slot];
        if (connection_who) {
            locations_[connection_who]=slot;
            connection_identities_[connection_who]=true;
            origin.who=connection_who;
        }
        if (!replace) return slot;
        origin.source=at;
        origin.order=incoming;
        origin.ordered=order.has_value();
        store_connection(slot,destination,source);
        origin.deferred_target=0;
        return slot;
    }

    // Finalize child ranges in OBJECT order. Parent zero is the project root.
    bool finish_object_tree() {
        if (exhausted_) return false;
        if (tree_ready_) return true;
        if (objects_.size()>child_ranges_.max_size() || objects_.size()-1>children_.max_size())
            return capacity_error();
        child_ranges_.assign(objects_.size(),{});
        for (std::size_t object=1;object<objects_.size();++object)
            if (objects_[object].live()) ++child_ranges_[object_parents_[object]].count;
        index total=0;
        for (auto& entries:child_ranges_) {
            entries.begin=total;
            total+=entries.count;
        }
        children_.resize(total);
        // Reuse the count as the fill cursor.
        for (auto& entries:child_ranges_) entries.count=0;
        for (std::size_t object=1;object<objects_.size();++object) {
            if (!objects_[object].live()) continue;
            auto& entries=child_ranges_[object_parents_[object]];
            children_[entries.begin+entries.count++]=static_cast<index>(object);
        }
        tree_ready_=true;
        return true;
    }

    // The caller owns step storage and keeps it alive with the prepared endpoint.
    [[nodiscard]] std::optional<prepared_endpoint> prepare_endpoint(
        index object,std::span<const endpoint_step> path,std::vector<dynamic_step>& steps) const {
        steps.clear();
        const auto resolved=resolve_endpoint(object,path,&steps);
        if (resolved) {
            const auto abi=layout_of(resolved->type);
            if (abi.size) return prepared_endpoint{resolved->offset,abi.size,steps};
        }
        steps.clear();
        return std::nullopt;
    }

    // Borrow after construction. Mutating this owner can invalidate the view.
    [[nodiscard]] graph_view view() const noexcept {
        return {locations_, objects_, member_ranges_, members_, object_offsets_, connections_,
                tree_ready_ ? std::span<const range>(child_ranges_) : std::span<const range>{},
                tree_ready_ ? std::span<const index>(children_) : std::span<const index>{}, shm_,
                layouts_, derived_, base_ranges_, bases_};
    }

private:
    bool contains_type(type_ref type) const noexcept {
        if (!type.valid()) return false;
        switch (type.kind()) {
        case type_ref_kind::intrinsic:
            return type.payload()<=static_cast<index>(intrinsic_type::nullptr_type);
        case type_ref_kind::named:
            return named_slot(type)!=0;
        case type_ref_kind::derived:
            return type.payload()<derived_.size();
        default:
            return false;
        }
    }

    struct record_request {
        type_ref type;
        std::span<const member_record> members;
        std::span<const type_ref> bases;
        index pack{8};
        bool polymorphic{};
        source_ref source;
        std::span<const source_ref> member_sites;
        std::span<const source_ref> base_sites;
    };

    struct record_job {
        named_type_record record;
        index member_begin;
        index base_begin;
        bool capacity{};
        std::string_view message="Record layout job did not complete";
        source_ref site{};
        source_ref previous{};
        std::string_view note;
        const cw::server::diagnostic_descriptor* descriptor=&cw::server::diagnostics::project_semantic_error;
    };

    // V4 Windows x64 layout over allocated MEMBER and BASE ranges.
    bool layout_record(const record_request& request,record_job& job) noexcept {
        auto& record=job.record;
        const auto member_begin=job.member_begin;
        const auto base_begin=job.base_begin;
        const auto declarations=request.members;
        const auto direct_bases=request.bases;
        const auto pack=request.pack;
        const auto polymorphic=request.polymorphic;
        const auto at=request.source;
        const auto member_sites=request.member_sites;
        const auto base_sites=request.base_sites;
        const bool is_union=record.kind==named_type_kind::union_type;
        const auto report=[&](std::string_view message,source_ref site,source_ref previous={},
                              std::string_view note={},
                              const cw::server::diagnostic_descriptor& descriptor=cw::server::diagnostics::project_semantic_error) {
            job.message=message;
            job.site=site;
            job.previous=previous;
            job.note=note;
            job.descriptor=&descriptor;
            return false;
        };
        const auto no_primary=direct_bases.size();
        auto primary=no_primary;
        index alignment=1;
        bool empty_bases=true;
        for (std::size_t i=0;i<direct_bases.size();++i) {
            const auto type=direct_bases[i];
            const auto& base=layouts_[named_slot(type)];
            if (!base.abi.size || base.kind==named_type_kind::union_type ||
                base.kind==named_type_kind::enumeration)
                return report("Invalid BASE",base_sites.empty() ? at : base_sites[i]);
            const auto prefix_end=direct_bases.begin()+i;
            const auto previous=std::find(direct_bases.begin(),prefix_end,type);
            if (previous!=prefix_end)
                return report("Duplicate base class",base_sites.empty() ? at : base_sites[i],
                    base_sites.empty() ? source_ref{} : base_sites[previous-direct_bases.begin()],
                    "Previous base is here",cw::server::diagnostics::project_duplicate_base);
            if (base.polymorphic && primary==no_primary) primary=i;
            alignment=(std::max)(alignment,(std::min)(base.abi.alignment,pack));
            empty_bases=empty_bases && base.empty;
        }
        if (primary!=no_primary && !polymorphic)
            return report("Missing inherited polymorphism",at);
        const bool own_vfptr=polymorphic && primary==no_primary;
        for (std::size_t i=0;own_vfptr && i<declarations.size();++i) {
            const auto abi=layout_of(declarations[i].type);
            if (!abi.size) return report("Incomplete MEMBER ABI",member_sites.empty() ? at : member_sites[i],{},"",
                                       cw::server::diagnostics::project_incomplete_member);
            alignment=(std::max)(alignment,(std::min)(abi.alignment,pack));
        }

        if (own_vfptr) alignment=(std::max)(alignment,(std::min)(index{8},pack));
        std::uint64_t extent=own_vfptr ? align_record(8,alignment) : 0;
        bool previous_empty=false;
        std::uint64_t previous_empty_end=0;

        auto place_base=[&](std::size_t local) {
            const auto type=direct_bases[local];
            const auto& base=layouts_[named_slot(type)];
            auto offset=align_record(extent,(std::min)(base.abi.alignment,pack));
            if (base.empty && previous_empty && offset<=previous_empty_end)
                offset=previous_empty_end+1;
            extent=extend_record(offset,base.empty ? base.nonvirtual_size : base.abi.size);
            previous_empty=base.empty;
            if (base.empty) previous_empty_end=extent;
            bases_[base_begin+local]={type,static_cast<index>(offset)};
        };
        if (primary!=no_primary) {
            const auto type=direct_bases[primary];
            bases_[base_begin+primary]={type,0};
            extent=layout_of(type).size;
            for (std::size_t i=0;i<direct_bases.size();++i)
                if (i!=primary && layouts_[named_slot(direct_bases[i])].polymorphic) place_base(i);
        }
        for (std::size_t i=0;i<direct_bases.size();++i)
            if (primary==no_primary || !layouts_[named_slot(direct_bases[i])].polymorphic) place_base(i);

        for (std::size_t i=0;i<declarations.size();++i) {
            auto member=declarations[i];
            const auto abi=layout_of(member.type);
            if (!abi.size) {
                return report("Incomplete MEMBER ABI",member_sites.empty() ? at : member_sites[i],{},"",
                            cw::server::diagnostics::project_incomplete_member);
            }
            alignment=(std::max)(alignment,(std::min)(abi.alignment,pack));
            if (is_union) {
                member.offset=0;
                extent=(std::max)(extent,abi.size);
            } else {
                const auto offset=align_record(extent,(std::min)(abi.alignment,pack));
                extent=extend_record(offset,abi.size);
                member.offset=static_cast<index>(offset);
            }
            members_[member_begin+i]=member;
        }
        const auto size=align_record((std::max)(extent,std::uint64_t{1}),alignment);
        if (size>UINT32_MAX) {
            job.capacity=true;
            return false;
        }
        record.abi={size,alignment};
        record.nonvirtual_size=static_cast<index>(extent);
        record.polymorphic=polymorphic;
        record.empty=!is_union && !polymorphic && empty_bases && declarations.empty();
        return true;
    }
    index object_where(index who) const noexcept {
        if (!who || who>=locations_.size() ||
            (who<type_identities_.size() && type_identities_[who]) ||
            (who<connection_identities_.size() && connection_identities_[who])) return 0;
        return locations_[who];
    }

    static constexpr unsigned const_bit=1;
    static constexpr unsigned volatile_bit=2;

    std::pair<type_ref,unsigned> qualifiers(type_ref type) const noexcept {
        unsigned flags=0;
        while (type.kind()==type_ref_kind::derived) {
            const auto& derived=derived_[type.payload()];
            if (derived.kind==derived_type_kind::const_qualified) flags|=const_bit;
            else if (derived.kind==derived_type_kind::volatile_qualified) flags|=volatile_bit;
            else break;
            type=derived.child;
        }
        return {type,flags};
    }

    struct resolved_endpoint {
        type_ref type;
        std::uint64_t offset;
        unsigned qualifiers{};
    };

    bool binding_compatible(resolved_endpoint destination,resolved_endpoint source) const noexcept {
        const auto [target_type,target_cv]=qualifiers(binding_target_type(destination.type));
        const auto [source_type,source_cv]=qualifiers(source.type);
        return !((destination.qualifiers | qualifiers(destination.type).second) & const_bit) && target_type && target_type==source_type &&
               !((source.qualifiers | source_cv) & ~target_cv);
    }

    void index_connection_suffix() {
        while (indexed_connections_<connections_.size()) {
            connection_slots_.emplace(connections_[indexed_connections_].destination,
                                      static_cast<index>(indexed_connections_));
            ++indexed_connections_;
        }
    }

    std::optional<resolved_endpoint> resolve_endpoint(index object,std::span<const endpoint_step> path,
                                                       std::vector<dynamic_step>* dynamic=nullptr) const {
        if (!object || object>=objects_.size() || !objects_[object].live()) return std::nullopt;
        return resolve_type_endpoint(objects_[object].type,object_offsets_[object],path,dynamic);
    }

    std::optional<resolved_endpoint> resolve_type_endpoint(type_ref root,std::uint64_t offset,
            std::span<const endpoint_step> path,std::vector<dynamic_step>* dynamic=nullptr) const {
        resolved_endpoint endpoint{root,offset};
        auto add_offset=[&](std::uint64_t value) {
            auto& offset=dynamic && !dynamic->empty() ? dynamic->back().constant_offset : endpoint.offset;
            if (value>UINT64_MAX-offset) return false;
            offset+=value;
            return true;
        };
        for (const auto& step:path) {
            const auto [type,flags]=qualifiers(endpoint.type);
            endpoint.qualifiers|=flags;
            switch (step.kind) {
            case endpoint_step_kind::dereference:
                if (!dynamic) return std::nullopt;
                endpoint.type=binding_target_type(type);
                if (!endpoint.type) return std::nullopt;
                endpoint.qualifiers=0; // A pointer's qualifiers do not qualify its pointee.
                dynamic->push_back({dynamic_step_kind::reference});
                break;
            case endpoint_step_kind::array_element:
            case endpoint_step_kind::dynamic_index: {
                if (type.kind()!=type_ref_kind::derived) return std::nullopt;
                const auto& array=derived_[type.payload()];
                if (array.kind!=derived_type_kind::bounded_array || !layout_of(type).size)
                    return std::nullopt;
                const auto stride=layout_of(array.child).size;
                if (step.kind==endpoint_step_kind::array_element) {
                    if (step.local>=array.payload || !add_offset(step.local*stride)) return std::nullopt;
                } else {
                    if (!dynamic) return std::nullopt;
                    const auto position=resolve_endpoint(step.index_object,step.index_path);
                    if (!position) return std::nullopt;
                    const auto integer=index_storage_type(position->type);
                    if (!integer) return std::nullopt;
                    dynamic->push_back({dynamic_step_kind::array_index,0,position->offset,
                                        stride,array.payload,step.origin,integer->first,integer->second});
                }
                endpoint.type=array.child;
                break;
            }
            case endpoint_step_kind::base:
            case endpoint_step_kind::member: {
                const auto slot=named_slot(type);
                if (!slot) return std::nullopt;
                if (step.kind==endpoint_step_kind::base) {
                    const auto entries=base_ranges_[slot];
                    if (step.local>=entries.count) return std::nullopt;
                    const auto& base=bases_[entries.begin+step.local];
                    if (!add_offset(base.offset)) return std::nullopt;
                    endpoint.type=base.type;
                } else {
                    const auto entries=member_ranges_[slot];
                    if (step.local>=entries.count || layouts_[slot].kind==named_type_kind::union_type)
                        return std::nullopt;
                    const auto& member=members_[entries.begin+step.local];
                    if (!add_offset(member.offset)) return std::nullopt;
                    endpoint.type=member.type;
                }
                break;
            }
            }
        }
        endpoint.qualifiers|=qualifiers(endpoint.type).second;
        return endpoint;
    }

    std::optional<std::pair<std::uint8_t,bool>> index_storage_type(type_ref type) const {
        type=qualifiers(type).first;
        if (type.kind()==type_ref_kind::named) {
            const auto slot=named_slot(type);
            if (!slot || layouts_[slot].kind!=named_type_kind::enumeration) return std::nullopt;
            type=layouts_[slot].underlying;
        }
        if (type.kind()!=type_ref_kind::intrinsic) return std::nullopt;
        const auto code=static_cast<intrinsic_type>(type.payload());
        if (code<intrinsic_type::char_type || code>intrinsic_type::unsigned_long_long)
            return std::nullopt;
        const bool signed_index=code==intrinsic_type::char_type || code==intrinsic_type::signed_char ||
            code==intrinsic_type::signed_short || code==intrinsic_type::signed_int ||
            code==intrinsic_type::signed_long || code==intrinsic_type::signed_long_long;
        return std::pair{static_cast<std::uint8_t>(layout_of(type).size),signed_index};
    }

    [[nodiscard]] type_ref binding_target_type(type_ref type) const noexcept {
        while (type.kind()==type_ref_kind::derived) {
            const auto& entry=derived_[type.payload()];
            switch (entry.kind) {
            case derived_type_kind::const_qualified:
            case derived_type_kind::volatile_qualified:
                type=entry.child;
                continue;
            case derived_type_kind::pointer:
            case derived_type_kind::lvalue_reference:
            case derived_type_kind::rvalue_reference:
                return entry.child;
            default:
                return {};
            }
        }
        return {};
    }

    bool scalar_storage_type(type_ref type) const noexcept {
        while (type.kind()==type_ref_kind::derived) {
            const auto& record=derived_[type.payload()];
            if (record.kind!=derived_type_kind::const_qualified &&
                record.kind!=derived_type_kind::volatile_qualified) return false;
            type=record.child;
        }
        return type.kind()==type_ref_kind::intrinsic ||
               (type.kind()==type_ref_kind::named &&
                layouts_[named_slot(type)].kind==named_type_kind::enumeration);
    }

    construction_record* construction_for(type_ref type) noexcept {
        if (type.kind()==type_ref_kind::named) return &construction_[named_slot(type)];
        if (type.kind()==type_ref_kind::derived) return &derived_construction_[type.payload()];
        return nullptr;
    }

    bool prepare_operations(type_ref type) {
        auto* program=construction_for(type);
        if (!program || program->prepared) return true;

        std::vector<initialization_operation> operations;
        std::size_t binding_count=0;
        const auto add_child=[&](type_ref child,std::uint64_t offset,std::uint64_t stride,std::uint64_t count) {
            if (!prepare_operations(child)) return false;
            const auto* prepared=construction_for(child);
            if (prepared && prepared->operations.count) {
                if (prepared->binding_count && count>(UINT32_MAX-binding_count)/prepared->binding_count)
                    return capacity_error();
                binding_count+=count*prepared->binding_count;
                operations.push_back({offset,stride,count,prepared->operations,0});
            }
            return true;
        };
        if (type.kind()==type_ref_kind::derived) {
            const auto& record=derived_[type.payload()];
            if (record.kind==derived_type_kind::const_qualified ||
                record.kind==derived_type_kind::volatile_qualified) {
                if (!prepare_operations(record.child)) return false;
                if (const auto* child=construction_for(record.child)) {
                    program->operations=child->operations;
                    program->binding_count=child->binding_count;
                }
                program->prepared=true;
                return true;
            }
            if (record.kind==derived_type_kind::bounded_array &&
                !add_child(record.child,0,layout_of(record.child).size,record.payload)) return false;
        } else {
            const auto slot=named_slot(type);
            for (auto base:bases_of(type))
                if (!add_child(base.type,base.offset,0,1)) return false;
            const auto members=member_ranges_[slot];
            if (layouts_[slot].kind!=named_type_kind::union_type)
                for (index i=0;i<members.count;++i) {
                    const auto member=members_[members.begin+i];
                    if (!add_child(member.type,member.offset,0,1)) return false;
                }
            for (index i=0;i<program->writes.count;++i) {
                const auto& write=default_writes_[program->writes.begin+i];
                if (write.target_who && binding_count++==UINT32_MAX) return capacity_error();
                operations.push_back({write.offset,write.bits,0,{0,write.copy_size},write.byte_mask,write.target_who,write.source});
            }
        }

        if (!pool_fits(initialization_operations_,operations.size())) return false;
        const auto first=static_cast<index>(initialization_operations_.size());
        ensure_capacity(initialization_operations_,initialization_operations_.size()+operations.size());
        initialization_operations_.insert(initialization_operations_.end(),operations.begin(),operations.end());
        program->operations={first,static_cast<index>(operations.size())};
        program->binding_count=binding_count;
        program->prepared=true;
        return true;
    }

    void store_connection(index slot,std::uint64_t destination,std::uint64_t source) noexcept {
        connections_[slot]={destination,source};
        const auto encoded=source+1;
        for (unsigned byte=0;byte<8;++byte)
            shm_[destination+byte]=static_cast<std::byte>(encoded>>(byte*8));
    }

    void apply_binding(index slot,std::uint64_t destination,index target_who,source_ref source) noexcept {
        const auto object=object_where(target_who);
        auto& origin=connection_origins_[slot];
        origin.source=source;
        origin.deferred_target=0;
        if (objects_[object].live()) {
            store_connection(slot,destination,object_offsets_[object]);
        } else {
            connections_[slot]={destination,0};
            origin.deferred_target=target_who;
            for (unsigned byte=0;byte<8;++byte) shm_[destination+byte]=std::byte{};
            deferred_bindings_.push_back({slot,target_who});
        }
    }

    void initialize(range operations,std::uint64_t offset,index& next_connection) noexcept {
        for (index i=0;i<operations.count;++i) {
            const auto& operation=initialization_operations_[operations.begin+i];
            const auto destination=offset+operation.offset;
            if (operation.repeat) {
                for (std::uint64_t item=0;item<operation.repeat;++item)
                    initialize(operation.child,destination+item*operation.stride_or_bits,next_connection);
            } else if (operation.target_who) {
                const auto slot=next_connection++;
                apply_binding(slot,destination,operation.target_who,operation.source);
            } else if (operation.child.count) {
                std::memmove(shm_.data()+destination,shm_.data()+offset+operation.stride_or_bits,
                             operation.child.count);
            } else {
                for (unsigned byte=0;operation.byte_mask>>byte;++byte)
                    shm_[destination+byte]=static_cast<std::byte>(operation.stride_or_bits>>(byte*8));
            }
        }
    }

    static std::uint64_t extend_record(std::uint64_t offset,std::uint64_t size) {
        if (offset>=UINT32_MAX || size>UINT32_MAX-offset) return UINT64_MAX/2;
        return offset+size;
    }

    static std::uint64_t align_record(std::uint64_t size,index alignment) {
        const auto mask=std::uint64_t(alignment-1);
        if (size>UINT32_MAX-mask) return UINT64_MAX/2;
        return (size+mask)&~mask;
    }

    template<class T>
    static void ensure_capacity(std::vector<T>& table, std::size_t size) {
        if (size <= table.capacity()) return;
        const auto growth = (std::min)(table.capacity(), table.max_size() - table.capacity());
        table.reserve((std::max)(size, table.capacity() + growth));
    }
};

} // namespace se7::runtime
