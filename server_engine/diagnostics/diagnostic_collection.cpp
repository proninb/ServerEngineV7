/*
 * diagnostic_collection implementation.
 */
#include "diagnostic_collection.hpp"

#include <algorithm>
#include <string_view>
#include <tuple>
#include <utility>
#include <stdexcept>

namespace cw::server {

void diagnostic_collection::clear() noexcept {
    decltype(records_storage){}.swap(records_storage);
    source_storage = {};
}

void diagnostic_collection::reserve(
    std::size_t count) {

    records_storage.reserve(count);
}

void diagnostic_collection::emit(
    diagnostic_record record) {

    records_storage.push_back(
        std::move(record));
}

diagnostic_file_id diagnostic_collection::add_source(
    std::filesystem::path path,
    std::string text) {

    return source_storage.add(
        std::move(path),
        std::move(text));
}

diagnostic_location diagnostic_collection::locate(
    diagnostic_file_id file,
    std::size_t offset,
    std::size_t length) const {

    return source_storage.locate(
        file,
        offset,
        length);
}

bool diagnostic_collection::empty() const noexcept {
    return records_storage.empty();
}

bool diagnostic_collection::has_errors() const noexcept {
    return std::ranges::any_of(
        records_storage,
        [](const diagnostic_record& record) {
            return record.severity == diagnostic_severity::error ||
                   record.severity == diagnostic_severity::fatal;
        });
}

std::span<const diagnostic_record>
diagnostic_collection::records() const noexcept {
    return records_storage;
}

const diagnostic_source_cache&
diagnostic_collection::sources() const noexcept {
    return source_storage;
}

void diagnostic_collection::merge(const diagnostic_collection& worker) {
    if (&worker == this) throw std::invalid_argument("self merge");
    // Stage records before publishing; shared snapshots are never copied.
    std::vector<diagnostic_record> batch(worker.records().begin(), worker.records().end());
    auto remap = [&](diagnostic_location& loc) {
        if (loc.file_id == invalid_diagnostic_file_id) return;
        const auto* f = worker.sources().find(loc.file_id);
        if (!f) throw std::invalid_argument("unknown worker file ID");
        loc.file_id = add_snapshot(f->path, f->text);
    };
    for (auto& r : batch) {
        remap(r.location);
        for (auto& related : r.related) remap(related.location);
    }
    records_storage.reserve(records_storage.size() + batch.size());
    for (auto& r : batch) records_storage.push_back(std::move(r));
}

void diagnostic_collection::sort_deterministic() {
    auto location_key = [](const diagnostic_location& l) {
        return std::tuple{l.source, l.file.generic_string(), l.offset, l.length, l.line, l.column};
    };
    auto related_key = [&](const diagnostic_related& r) {
        return std::tuple{location_key(r.location), std::string_view(r.message)};
    };
    std::ranges::sort(records_storage, [&](const auto& a, const auto& b) {
        auto key = [&](const auto& r) {
            return std::tuple{location_key(r.location), r.id.value(), r.severity,
                r.operation.value(), std::string_view(r.message), std::string_view(r.detail)};
        };
        if (key(a) != key(b)) return key(a) < key(b);
        return std::lexicographical_compare(a.related.begin(), a.related.end(), b.related.begin(), b.related.end(),
            [&](const auto& x, const auto& y) { return related_key(x) < related_key(y); });
    });
}

}
