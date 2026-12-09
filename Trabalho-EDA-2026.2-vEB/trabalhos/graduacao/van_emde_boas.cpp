#include "van_emde_boas.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

static void add_occurrences(std::uint64_t &count, std::uint64_t added) {
  if (added > std::numeric_limits<std::uint64_t>::max() - count) {
    throw std::overflow_error("limite de ocorrências excedido");
  }
  count += added;
}

VanEmdeBoas::VanEmdeBoas(const SimpleTabulation &hash, unsigned bits)
    : hash_(hash), bits_(bits), clusters_(hash) {}

void VanEmdeBoas::insert(std::uint32_t key) {
  insert(Record{key, 1});
}

void VanEmdeBoas::insert(Record record) {
  if (bits_ == 1) {
    add_occurrences(base_counts_[record.key], record.count);
    return;
  }

  if (!minimum_.has_value()) {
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

  VanEmdeBoas *cluster = clusters_.find(index);
  if (cluster != nullptr) {
    cluster->insert(routed);
  } else {
    auto new_cluster = std::make_unique<VanEmdeBoas>(hash_, low_bits);
    new_cluster->insert(routed);
    std::unique_ptr<VanEmdeBoas> new_summary;
    if (summary_ == nullptr) {
      new_summary = std::make_unique<VanEmdeBoas>(hash_, bits_ - low_bits);
    }

    clusters_.reserve_for_insert();
    VanEmdeBoas *target_summary =
        summary_ != nullptr ? summary_.get() : new_summary.get();
    target_summary->insert(index);
    clusters_.insert(index, std::move(new_cluster));
    if (new_summary != nullptr) {
      summary_ = std::move(new_summary);
    }
  }

  if (replaces_minimum) {
    minimum_ = record;
  }
  if (record.key > maximum_) {
    maximum_ = record.key;
  }
}

void VanEmdeBoas::remove(std::uint32_t key) {
  remove(key, RemoveMode::Single);
}

void VanEmdeBoas::remove(std::uint32_t key, RemoveMode mode) {
  if (bits_ == 1) {
    if (base_counts_[key] == 0) {
      return;
    }
    if (mode == RemoveMode::All || base_counts_[key] == 1) {
      base_counts_[key] = 0;
    } else {
      --base_counts_[key];
    }
    return;
  }

  if (!minimum_.has_value() || key < minimum_->key || key > maximum_) {
    return;
  }

  if (key == minimum_->key) {
    if (mode == RemoveMode::Single && minimum_->count > 1) {
      --minimum_->count;
      return;
    }
    if (summary_ == nullptr) {
      minimum_.reset();
      maximum_ = 0;
      return;
    }

    const unsigned low_bits = bits_ / 2;
    const std::uint32_t first_index = summary_->min_key();
    VanEmdeBoas *first_cluster = clusters_.find(first_index);
    const Record promoted = first_cluster->min_record();
    minimum_ = Record{(first_index << low_bits) | promoted.key, promoted.count};

    first_cluster->remove(promoted.key, RemoveMode::All);
    if (first_cluster->empty()) {
      release_empty_cluster(first_index);
    }
    return;
  }

  const unsigned low_bits = bits_ / 2;
  const std::uint32_t index = key >> low_bits;
  const std::uint32_t low = key & ((std::uint32_t{1} << low_bits) - 1);
  VanEmdeBoas *cluster = clusters_.find(index);
  if (cluster == nullptr) {
    return;
  }

  cluster->remove(low, mode);
  if (cluster->empty()) {
    release_empty_cluster(index);
    if (summary_ != nullptr && key == maximum_) {
      const std::uint32_t last_index = summary_->max_key();
      const VanEmdeBoas *last_cluster = clusters_.find(last_index);
      maximum_ = (last_index << low_bits) | last_cluster->max_key();
    }
  } else if (key == maximum_) {
    maximum_ = (index << low_bits) | cluster->max_key();
  }
}

void VanEmdeBoas::release_empty_cluster(std::uint32_t index) {
  clusters_.erase(index);
  summary_->remove(index, RemoveMode::All);
  if (summary_->empty()) {
    summary_.reset();
    maximum_ = minimum_->key;
  }
}

void VanEmdeBoas::for_each(const std::function<void(std::uint32_t)> &visit) const {
  for_each_record([&](Record record) {
    for (std::uint64_t i = 0; i < record.count; ++i) {
      visit(record.key);
    }
  });
}

void VanEmdeBoas::for_each_record(const std::function<void(Record)> &visit) const {
  if (bits_ == 1) {
    for (std::uint32_t key = 0; key < base_counts_.size(); ++key) {
      if (base_counts_[key] != 0) {
        visit(Record{key, base_counts_[key]});
      }
    }
    return;
  }
  if (!minimum_.has_value()) {
    return;
  }
  visit(*minimum_);
  if (summary_ == nullptr) {
    return;
  }

  const unsigned low_bits = bits_ / 2;
  summary_->for_each_record([&](Record index) {
    const VanEmdeBoas *cluster = clusters_.find(index.key);
    const std::uint32_t prefix = index.key << low_bits;
    cluster->for_each_record([&](Record record) {
      record.key |= prefix;
      visit(record);
    });
  });
}

std::optional<std::uint32_t> VanEmdeBoas::successor(std::uint32_t key) const {
  if (bits_ == 1) {
    if (key == 0 && base_counts_[1] != 0) {
      return 1;
    }
    return std::nullopt;
  }
  if (!minimum_.has_value() || key >= maximum_) {
    return std::nullopt;
  }
  if (key < minimum_->key) {
    return minimum_->key;
  }

  const unsigned low_bits = bits_ / 2;
  const std::uint32_t index = key >> low_bits;
  const std::uint32_t low = key & ((std::uint32_t{1} << low_bits) - 1);
  const VanEmdeBoas *cluster = clusters_.find(index);
  if (cluster != nullptr && low < cluster->max_key()) {
    return (index << low_bits) | *cluster->successor(low);
  }
  const std::optional<std::uint32_t> next = summary_->successor(index);
  const VanEmdeBoas *next_cluster = clusters_.find(*next);
  return (*next << low_bits) | next_cluster->min_key();
}

std::optional<std::uint32_t> VanEmdeBoas::predecessor(std::uint32_t key) const {
  if (bits_ == 1) {
    if (key == 1 && base_counts_[0] != 0) {
      return 0;
    }
    return std::nullopt;
  }
  if (!minimum_.has_value() || key <= minimum_->key) {
    return std::nullopt;
  }
  if (key > maximum_) {
    return maximum_;
  }

  const unsigned low_bits = bits_ / 2;
  const std::uint32_t index = key >> low_bits;
  const std::uint32_t low = key & ((std::uint32_t{1} << low_bits) - 1);
  const VanEmdeBoas *cluster = clusters_.find(index);
  if (cluster != nullptr && low > cluster->min_key()) {
    return (index << low_bits) | *cluster->predecessor(low);
  }
  const std::optional<std::uint32_t> previous = summary_->predecessor(index);
  if (!previous.has_value()) {
    return minimum_->key;
  }
  const VanEmdeBoas *previous_cluster = clusters_.find(*previous);
  return (*previous << low_bits) | previous_cluster->max_key();
}

bool VanEmdeBoas::empty() const noexcept {
  if (bits_ == 1) {
    return base_counts_[0] == 0 && base_counts_[1] == 0;
  }
  return !minimum_.has_value();
}

VanEmdeBoas::Record VanEmdeBoas::min_record() const noexcept {
  if (bits_ == 1) {
    if (base_counts_[0] != 0) {
      return Record{0, base_counts_[0]};
    }
    return Record{1, base_counts_[1]};
  }
  return *minimum_;
}

std::uint32_t VanEmdeBoas::min_key() const noexcept {
  return min_record().key;
}

std::uint32_t VanEmdeBoas::max_key() const noexcept {
  if (bits_ == 1) {
    return base_counts_[1] != 0 ? 1 : 0;
  }
  return maximum_;
}
