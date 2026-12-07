#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "cluster_table.hpp"

class VanEmdeBoas {
public:
    explicit VanEmdeBoas(const SimpleTabulation& hash, unsigned bits = 32);

    void insert(std::uint32_t key);
    void remove(std::uint32_t key);
    void for_each(const std::function<void(std::uint32_t)>& visit) const;
    std::optional<std::uint32_t> successor(std::uint32_t key) const;
    std::optional<std::uint32_t> predecessor(std::uint32_t key) const;

private:
    friend struct VanEmdeBoasTest;

    struct Record {
        std::uint32_t key;
        std::uint64_t count;
    };

    enum class RemoveMode { Single, All };

    void insert(Record record);
    void remove(std::uint32_t key, RemoveMode mode);
    void release_empty_cluster(std::uint32_t index);
    void for_each_record(const std::function<void(Record)>& visit) const;
    bool empty() const noexcept;
    Record min_record() const noexcept;
    std::uint32_t min_key() const noexcept;
    std::uint32_t max_key() const noexcept;

    const SimpleTabulation& hash_;
    unsigned bits_;
    std::optional<Record> minimum_;
    std::uint32_t maximum_ = 0;
    std::array<std::uint64_t, 2> base_counts_{};
    std::unique_ptr<VanEmdeBoas> summary_;
    ClusterTable<VanEmdeBoas> clusters_;
};
