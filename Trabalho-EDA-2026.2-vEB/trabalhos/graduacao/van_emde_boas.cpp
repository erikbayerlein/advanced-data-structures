#include "van_emde_boas.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {

void add_occurrences(std::uint64_t& count, std::uint64_t added) {
    if (added > std::numeric_limits<std::uint64_t>::max() - count) {
        throw std::overflow_error("limite de ocorrências excedido");
    }
    count += added;
}

}  // namespace

VanEmdeBoas::VanEmdeBoas(const SimpleTabulation& hash, unsigned bits)
    : hash_(hash), bits_(bits), clusters_(hash) {
    assert(bits_ >= 1 && bits_ <= 32);
}

void VanEmdeBoas::insert(std::uint32_t key) {
    insert(Record{key, 1});
}

void VanEmdeBoas::insert(Record record) {
    assert(bits_ == 32 || (record.key >> bits_) == 0);
    if (bits_ == 1) {
        add_occurrences(base_counts_[record.key], record.count);
        maximum_ = std::max(maximum_, record.key);
        return;
    }

    if (!minimum_) {
        minimum_ = record;
        maximum_ = record.key;
        return;
    }
    if (record.key == minimum_->key) {
        add_occurrences(minimum_->count, record.count);
        return;
    }

    const bool replaces_minimum = record.key < minimum_->key;
    Record routed = replaces_minimum ? *minimum_ : record;
    const unsigned low_bits = bits_ / 2;
    const std::uint32_t index = routed.key >> low_bits;
    routed.key &= (std::uint32_t{1} << low_bits) - 1;
    if (auto* cluster = clusters_.find(index)) {
        cluster->insert(routed);
    } else {
        auto new_cluster = std::make_unique<VanEmdeBoas>(hash_, low_bits);
        new_cluster->insert(routed);
        auto new_summary = summary_ ? nullptr : std::make_unique<VanEmdeBoas>(hash_, bits_ - low_bits);

        // Depois de atualizar o resumo, registrar o filho não pode exigir uma alocação.
        clusters_.reserve_for_insert();
        auto& summary = summary_ ? *summary_ : *new_summary;
        summary.insert(index);
        clusters_.insert(index, std::move(new_cluster));
        if (new_summary) summary_ = std::move(new_summary);
    }

    if (replaces_minimum) minimum_ = record;
    maximum_ = std::max(maximum_, record.key);
}

void VanEmdeBoas::for_each(const std::function<void(std::uint32_t)>& visit) const {
    for_each_record([&](Record record) {
        for (; record.count != 0; --record.count) visit(record.key);
    });
}

void VanEmdeBoas::for_each_record(const std::function<void(Record)>& visit) const {
    if (bits_ == 1) {
        for (std::uint32_t key = 0; key < base_counts_.size(); ++key) {
            if (base_counts_[key] != 0) visit(Record{key, base_counts_[key]});
        }
        return;
    }
    if (!minimum_) return;
    visit(*minimum_);
    if (!summary_) return;

    const unsigned low_bits = bits_ / 2;
    summary_->for_each_record([&](Record index) {
        assert(index.count == 1);
        const auto* cluster = clusters_.find(index.key);
        assert(cluster);
        const std::uint32_t prefix = index.key << low_bits;
        cluster->for_each_record([&](Record record) {
            record.key |= prefix;
            visit(record);
        });
    });
}

std::optional<std::uint32_t> VanEmdeBoas::successor(std::uint32_t key) const {
    if (bits_ == 1) {
        if (key == 0 && base_counts_[1] != 0) return 1;
        return std::nullopt;
    }
    if (!minimum_ || key >= maximum_) return std::nullopt;
    if (key < minimum_->key) return minimum_->key;

    // Com min <= key < max, o máximo está em um cluster, então o resumo existe e há resposta.
    assert(summary_);
    const unsigned low_bits = bits_ / 2;
    const std::uint32_t index = key >> low_bits;
    const std::uint32_t low = key & ((std::uint32_t{1} << low_bits) - 1);
    if (const auto* cluster = clusters_.find(index); cluster && low < cluster->max_key()) {
        return (index << low_bits) | *cluster->successor(low);
    }
    const auto next = summary_->successor(index);
    assert(next);
    const auto* next_cluster = clusters_.find(*next);
    assert(next_cluster);
    return (*next << low_bits) | next_cluster->min_key();
}

std::optional<std::uint32_t> VanEmdeBoas::predecessor(std::uint32_t key) const {
    if (bits_ == 1) {
        if (key == 1 && base_counts_[0] != 0) return 0;
        return std::nullopt;
    }
    if (!minimum_ || key <= minimum_->key) return std::nullopt;
    if (key > maximum_) return maximum_;

    assert(summary_);
    const unsigned low_bits = bits_ / 2;
    const std::uint32_t index = key >> low_bits;
    const std::uint32_t low = key & ((std::uint32_t{1} << low_bits) - 1);
    if (const auto* cluster = clusters_.find(index); cluster && low > cluster->min_key()) {
        return (index << low_bits) | *cluster->predecessor(low);
    }
    // O mínimo não fica em cluster algum, então o resumo pode não ter índice anterior a ele.
    const auto previous = summary_->predecessor(index);
    if (!previous) return minimum_->key;
    const auto* previous_cluster = clusters_.find(*previous);
    assert(previous_cluster);
    return (*previous << low_bits) | previous_cluster->max_key();
}

std::uint32_t VanEmdeBoas::min_key() const noexcept {
    // A folha não usa minimum_. Seu mínimo vem das contagens.
    if (bits_ == 1) return base_counts_[0] != 0 ? 0 : 1;
    assert(minimum_);
    return minimum_->key;
}

std::uint32_t VanEmdeBoas::max_key() const noexcept {
    return maximum_;
}
