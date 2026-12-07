#include "van_emde_boas.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check_order(const VanEmdeBoas& tree, const std::vector<std::uint32_t>& expected) {
    std::vector<std::uint32_t> actual;
    tree.for_each([&](std::uint32_t key) { actual.push_back(key); });
    assert(actual == expected);
}

void check_overflow(VanEmdeBoas& tree, std::uint32_t key) {
    bool rejected = false;
    try {
        tree.insert(key);
    } catch (const std::overflow_error&) {
        rejected = true;
    }
    assert(rejected);
}

std::vector<std::uint32_t> find_keys_with_slot(const SimpleTabulation& hash,
                                               std::size_t capacity,
                                               std::size_t target_slot,
                                               std::size_t count) {
    const std::size_t mask = capacity - 1;
    std::vector<std::uint32_t> found;
    for (std::uint32_t key = 0; found.size() < count; ++key) {
        if ((static_cast<std::size_t>(hash(key)) & mask) == target_slot) {
            found.push_back(key);
        }
    }
    return found;
}

void check_collisions_and_growth(const SimpleTabulation& hash) {
    ClusterTable<int> table(hash);
    assert(table.capacity() == 0 && !table.find(0) && !table.erase(0));

    // As quatro primeiras entradas começam no slot 7 e ocupam 7, 0, 1 e 2.
    const auto colliders = find_keys_with_slot(hash, 8, 7, 6);

    std::vector<const int*> addresses;
    for (int i = 0; i < 5; ++i) {
        auto child = std::make_unique<int>(i);
        addresses.push_back(child.get());
        table.insert(colliders[i], std::move(child));
        assert(table.size() == addresses.size());
        assert(table.capacity() == (i < 4 ? 8u : 16u));

        const auto& view = table;
        for (int j = 0; j <= i; ++j) {
            const int* found = view.find(colliders[j]);
            assert(found == addresses[j] && *found == j);
        }
        assert(!view.find(colliders[i + 1]));
    }
}

void check_backward_shift_and_halving(const SimpleTabulation& hash) {
    const auto slot6 = find_keys_with_slot(hash, 8, 6, 4);
    const auto slot7 = find_keys_with_slot(hash, 8, 7, 2);

    // Caso pedido na #16: origens 6, 6, 7 em capacidade 8 ocupam 6, 7, 0.
    // Apagar a entrada em 6 desloca 7 -> 6 e 0 -> 7.
    {
        ClusterTable<int> table(hash);
        auto a = std::make_unique<int>(10);
        auto b = std::make_unique<int>(20);
        auto c = std::make_unique<int>(30);
        const int* pb = b.get();
        const int* pc = c.get();
        table.insert(slot6[0], std::move(a));
        table.insert(slot6[1], std::move(b));
        table.insert(slot7[0], std::move(c));
        assert(table.size() == 3 && table.capacity() == 8);

        assert(table.erase(slot6[0]));
        assert(!table.erase(slot6[0]));
        assert(table.size() == 2 && table.capacity() == 8);
        assert(!table.find(slot6[0]));
        assert(!table.find(slot6[2]));
        assert(table.find(slot6[1]) == pb && *table.find(slot6[1]) == 20);
        assert(table.find(slot7[0]) == pc && *table.find(slot7[0]) == 30);
    }

    // Caso complementar: origens 6, 7, 6 em 6, 7, 0. Ao apagar 6, a entrada em 7 fica parada e a de 0 vai para 6.
    {
        ClusterTable<int> table(hash);
        auto a = std::make_unique<int>(1);
        auto b = std::make_unique<int>(2);
        auto c = std::make_unique<int>(3);
        const int* pb = b.get();
        const int* pc = c.get();
        table.insert(slot6[0], std::move(a));
        table.insert(slot7[0], std::move(b));
        table.insert(slot6[1], std::move(c));

        assert(table.erase(slot6[0]));
        assert(table.size() == 2 && table.capacity() == 8);
        assert(!table.find(slot6[0]) && !table.find(slot6[3]));
        assert(table.find(slot7[0]) == pb && *table.find(slot7[0]) == 2);
        assert(table.find(slot6[1]) == pc && *table.find(slot6[1]) == 3);
    }

    // Ciclo de dobra, redução pela metade abaixo de 1/8 (piso 8), liberação total e reinserção.
    {
        ClusterTable<int> table(hash);
        std::vector<const int*> addresses;
        for (std::uint32_t key = 0; key < 9; ++key) {
            auto child = std::make_unique<int>(static_cast<int>(key * 10));
            addresses.push_back(child.get());
            table.insert(key, std::move(child));
        }
        assert(table.size() == 9 && table.capacity() == 32);

        for (std::uint32_t key = 8; key >= 4; --key) {
            assert(table.erase(key));
        }
        assert(table.size() == 4 && table.capacity() == 32);

        // 3 < 32 / 8: reduz para 16 preservando os ponteiros proprietários.
        assert(table.erase(3));
        assert(table.size() == 3 && table.capacity() == 16);
        for (std::uint32_t key = 0; key < 3; ++key) {
            assert(table.find(key) == addresses[key] && *table.find(key) == static_cast<int>(key * 10));
        }

        assert(table.erase(2));
        assert(table.size() == 2 && table.capacity() == 16);

        // 1 < 16 / 8: reduz para o piso 8.
        assert(table.erase(1));
        assert(table.size() == 1 && table.capacity() == 8);
        assert(table.find(0) == addresses[0] && *table.find(0) == 0);

        // Última remoção devolve o armazenamento.
        assert(table.erase(0));
        assert(table.size() == 0 && table.capacity() == 0 && !table.find(0));

        // Reinserção após esvaziar.
        auto fresh = std::make_unique<int>(99);
        const int* fresh_ptr = fresh.get();
        table.insert(42, std::move(fresh));
        assert(table.size() == 1 && table.capacity() == 8);
        assert(table.find(42) == fresh_ptr && *table.find(42) == 99);
    }
}

class MultisetOracle {
public:
    void insert(std::uint32_t key) { ++counts_[key]; }

    void remove(std::uint32_t key) {
        const auto it = counts_.find(key);
        if (it == counts_.end()) return;
        if (it->second == 1) {
            counts_.erase(it);
        } else {
            --it->second;
        }
    }

    std::optional<std::uint32_t> successor(std::uint32_t key) const {
        const auto next = counts_.upper_bound(key);
        if (next == counts_.end()) return std::nullopt;
        return next->first;
    }

    std::optional<std::uint32_t> predecessor(std::uint32_t key) const {
        const auto next = counts_.lower_bound(key);
        if (next == counts_.begin()) return std::nullopt;
        return std::prev(next)->first;
    }

    std::vector<std::uint32_t> expanded() const {
        std::vector<std::uint32_t> result;
        for (const auto& [key, count] : counts_) {
            result.insert(result.end(), static_cast<std::size_t>(count), key);
        }
        return result;
    }

    std::vector<std::uint32_t> distinct_keys() const {
        std::vector<std::uint32_t> keys;
        keys.reserve(counts_.size());
        for (const auto& [key, count] : counts_) {
            (void)count;
            keys.push_back(key);
        }
        return keys;
    }

    bool empty() const noexcept { return counts_.empty(); }

private:
    std::map<std::uint32_t, std::uint64_t> counts_;
};

std::vector<std::uint32_t> query_points(const MultisetOracle& oracle, std::uint64_t universe) {
    std::vector<std::uint32_t> points;
    if (universe <= 256) {
        for (std::uint64_t key = 0; key < universe; ++key) points.push_back(static_cast<std::uint32_t>(key));
        return points;
    }
    points = {0, 1, 65535, 65536, 2147483648u, static_cast<std::uint32_t>(universe - 1)};
    for (const auto key : oracle.distinct_keys()) {
        points.push_back(key);
        if (key != 0) points.push_back(key - 1);
        if (key != universe - 1) points.push_back(key + 1);
    }
    return points;
}

void fail_differential(std::uint64_t seed,
                       unsigned bits,
                       int step,
                       const char* op,
                       std::uint32_t key,
                       const char* detail) {
    std::cerr << "Divergência diferencial: seed=" << seed << " bits=" << bits
              << " step=" << step << " op=" << op << " key=" << key
              << " (" << detail << ")\n";
    std::exit(1);
}

void check_state_against_oracle(const VanEmdeBoas& tree,
                                const MultisetOracle& oracle,
                                std::uint64_t universe,
                                std::uint64_t seed,
                                unsigned bits,
                                int step,
                                const char* op,
                                std::uint32_t op_key) {
    std::vector<std::uint32_t> actual;
    tree.for_each([&](std::uint32_t key) { actual.push_back(key); });
    if (actual != oracle.expanded()) {
        fail_differential(seed, bits, step, op, op_key, "IMP");
    }
    for (const auto key : query_points(oracle, universe)) {
        if (tree.successor(key) != oracle.successor(key)) {
            fail_differential(seed, bits, step, op, key, "SUC");
        }
        if (tree.predecessor(key) != oracle.predecessor(key)) {
            fail_differential(seed, bits, step, op, key, "PRE");
        }
    }
}

void check_against_multiset_oracle(const SimpleTabulation& hash,
                                   unsigned bits,
                                   std::uint32_t key_mask,
                                   std::uint64_t seed,
                                   int rounds) {
    const std::uint64_t universe = std::uint64_t{1} << bits;
    std::mt19937_64 random(seed);
    VanEmdeBoas tree(hash, bits);
    MultisetOracle oracle;
    check_state_against_oracle(tree, oracle, universe, seed, bits, 0, "INIT", 0);

    for (int step = 1; step <= rounds; ++step) {
        const auto existing = oracle.distinct_keys();
        const unsigned action = static_cast<unsigned>(random() % 100);
        // A cada bloco de passos, força uma drenagem para exercitar redução e retorno ao vazio.
        const bool draining = (step > (rounds * 3) / 4 && step <= (rounds * 7) / 8);

        if ((draining && !existing.empty()) || (!draining && action < 45)) {
            std::uint32_t key = 0;
            if (!existing.empty() && (draining || (random() % 100) < 75)) {
                key = existing[random() % existing.size()];
            } else {
                key = static_cast<std::uint32_t>(random()) & key_mask;
            }
            tree.remove(key);
            oracle.remove(key);
            check_state_against_oracle(tree, oracle, universe, seed, bits, step, "REM", key);
        } else {
            std::uint32_t key = 0;
            if (!existing.empty() && (random() % 100) < 35) {
                key = existing[random() % existing.size()];
            } else {
                key = static_cast<std::uint32_t>(random()) & key_mask;
            }
            tree.insert(key);
            oracle.insert(key);
            check_state_against_oracle(tree, oracle, universe, seed, bits, step, "INC", key);
        }
    }

    // Drena completamente e confirma retorno limpo ao estado vazio.
    int drain_step = rounds;
    while (!oracle.empty()) {
        const auto existing = oracle.distinct_keys();
        const std::uint32_t key = existing[random() % existing.size()];
        tree.remove(key);
        oracle.remove(key);
        check_state_against_oracle(tree, oracle, universe, seed, bits, ++drain_step, "DRAIN", key);
    }
}

int generate_cli_case(std::uint64_t seed, int ops, const std::string& in_path, const std::string& out_path) {
    std::ofstream in(in_path);
    std::ofstream out(out_path);
    if (!in || !out) {
        std::cerr << "não foi possível criar os arquivos do teste diferencial\n";
        return 2;
    }

    constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
    const std::vector<std::uint32_t> boundaries = {
        0u, 1u, 2u, 65534u, 65535u, 65536u, 65537u, 131072u, 2147483647u, 2147483648u, largest - 1, largest
    };

    std::mt19937_64 random(seed);
    MultisetOracle oracle;

    auto pick_key = [&](bool prefer_existing) -> std::uint32_t {
        const auto existing = oracle.distinct_keys();
        const unsigned mode = static_cast<unsigned>(random() % 100);
        if (prefer_existing && !existing.empty() && mode < 70) {
            return existing[random() % existing.size()];
        }
        if (mode < 25) {
            return boundaries[random() % boundaries.size()];
        }
        if (mode < 65) {
            return static_cast<std::uint32_t>(random()) & 0xc003c00fu;
        }
        return static_cast<std::uint32_t>(random());
    };

    auto emit_imp = [&]() {
        in << "IMP\n";
        out << "IMP\n";
        bool first = true;
        for (const auto key : oracle.expanded()) {
            if (!first) out << ", ";
            out << key;
            first = false;
        }
        out << '\n';
    };

    auto emit_suc = [&](std::uint32_t key) {
        in << "SUC " << key << '\n';
        out << "SUC " << key << '\n';
        if (const auto next = oracle.successor(key)) {
            out << *next << '\n';
        } else {
            out << "inf\n";
        }
    };

    auto emit_pre = [&](std::uint32_t key) {
        in << "PRE " << key << '\n';
        out << "PRE " << key << '\n';
        if (const auto prev = oracle.predecessor(key)) {
            out << *prev << '\n';
        } else {
            out << "-inf\n";
        }
    };

    // Começa exercitando estado vazio.
    emit_imp();
    emit_suc(0);
    emit_pre(largest);

    for (int step = 0; step < ops; ++step) {
        const bool drain_phase = (step >= (ops * 2) / 3 && step < (ops * 5) / 6);
        if (drain_phase && !oracle.empty()) {
            const auto existing = oracle.distinct_keys();
            const std::uint32_t key = existing[random() % existing.size()];
            in << "REM " << key << '\n';
            oracle.remove(key);
            if (step % 15 == 0 || oracle.empty()) {
                emit_imp();
                emit_suc(key);
                emit_pre(key);
            }
            continue;
        }

        const unsigned op = static_cast<unsigned>(random() % 100);
        if (op < 34) {
            const std::uint32_t key = pick_key(false);
            in << "INC " << key << '\n';
            oracle.insert(key);
        } else if (op < 60) {
            const std::uint32_t key = pick_key(true);
            in << "REM " << key << '\n';
            oracle.remove(key);
        } else if (op < 78) {
            emit_suc(pick_key(false));
        } else if (op < 96) {
            emit_pre(pick_key(false));
        } else {
            emit_imp();
        }
    }

    emit_imp();
    emit_suc(0);
    emit_suc(largest);
    emit_pre(0);
    emit_pre(largest);
    return (in && out) ? 0 : 2;
}

void check_successor(const SimpleTabulation& hash) {
    constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
    VanEmdeBoas tree(hash);
    assert(!tree.successor(0) && !tree.successor(largest));

    for (const auto key : {0u, 65534u, 65535u, 65536u, 65536u, 65538u, 131072u, largest}) tree.insert(key);
    assert(tree.successor(0) == 65534u);
    assert(tree.successor(65534) == 65535u);
    assert(tree.successor(65535) == 65536u);
    assert(tree.successor(65536) == 65538u);
    assert(tree.successor(65537) == 65538u);
    assert(tree.successor(65538) == 131072u);
    assert(tree.successor(131072) == largest);
    assert(!tree.successor(largest));
}

void check_predecessor(const SimpleTabulation& hash) {
    constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
    VanEmdeBoas tree(hash);
    assert(!tree.predecessor(0) && !tree.predecessor(largest));

    for (const auto key : {0u, 65535u, 65536u, 65536u, 65538u, largest}) tree.insert(key);
    assert(!tree.predecessor(0));
    assert(tree.predecessor(1) == 0u);
    assert(tree.predecessor(65536) == 65535u);
    assert(tree.predecessor(65537) == 65536u);
    assert(tree.predecessor(65538) == 65536u);
    assert(tree.predecessor(largest) == 65538u);

    VanEmdeBoas without_largest(hash);
    for (const auto key : {7u, 65536u, 65536u}) without_largest.insert(key);
    assert(!without_largest.predecessor(7));
    assert(without_largest.predecessor(8) == 7u);
    assert(without_largest.predecessor(largest) == 65536u);
}

}  // namespace

struct VanEmdeBoasTest {
    static void check_layout(const SimpleTabulation& hash) {
        VanEmdeBoas tree(hash);
        assert(!tree.minimum_ && !tree.summary_ && tree.clusters_.capacity() == 0);
        check_order(tree, {});

        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        tree.insert(largest);
        assert(tree.minimum_ && tree.minimum_->key == largest && tree.maximum_ == largest);
        assert(!tree.summary_ && tree.clusters_.capacity() == 0);
        check_order(tree, {largest});

        for (const auto key : {65536u, 65535u, 0u, 2147483648u}) tree.insert(key);
        check_order(tree, {0, 65535, 65536, 2147483648u, largest});
        assert(tree.minimum_ && tree.minimum_->key == 0 && tree.maximum_ == largest);
        assert(tree.clusters_.size() == 4);
        assert(tree.summary_ && &tree.summary_->hash_ == &hash);
        check_order(*tree.summary_, {0, 1, 32768, 65535});
        for (const auto index : {0u, 1u, 32768u, 65535u}) {
            const auto* child = tree.clusters_.find(index);
            assert(child && child->minimum_ && &child->hash_ == &hash);
            assert(!child->summary_ && child->clusters_.capacity() == 0);
        }
        assert(!tree.clusters_.find(2));
        check_order(*tree.clusters_.find(0), {65535});
    }

    static void check_multiplicities(const SimpleTabulation& hash) {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        VanEmdeBoas tree(hash);
        for (int i = 0; i < 10000; ++i) tree.insert(9);
        assert(tree.minimum_->count == 10000 && tree.maximum_ == 9);
        assert(!tree.summary_ && tree.clusters_.capacity() == 0);
        check_order(tree, std::vector<std::uint32_t>(10000, 9));

        for (const auto key : {1u, 65536u, 131072u, largest}) tree.insert(key);
        const auto* summary = tree.summary_.get();
        const auto* cluster = tree.clusters_.find(0);
        assert(cluster && cluster->minimum_->count == 10000);
        const auto capacity = tree.clusters_.capacity();
        assert(tree.clusters_.size() == 4 && capacity == 8);

        tree.insert(1);
        tree.insert(9);
        tree.insert(largest);
        assert(tree.clusters_.size() == 4 && tree.clusters_.capacity() == capacity);
        assert(tree.summary_.get() == summary && tree.clusters_.find(0) == cluster);
        assert(!cluster->summary_ && cluster->clusters_.capacity() == 0);
        check_order(*summary, {0, 1, 2, 65535});
        assert(tree.maximum_ == largest);

        std::vector<std::uint32_t> expected{1, 1};
        expected.insert(expected.end(), 10001, 9);
        expected.insert(expected.end(), {65536, 131072, largest, largest});
        check_order(tree, expected);
    }

    static void check_count_limits(const SimpleTabulation& hash) {
        constexpr auto limit = std::numeric_limits<std::uint64_t>::max();
        VanEmdeBoas tree(hash);
        tree.insert(9);
        tree.minimum_->count = limit - 1;
        tree.insert(9);
        check_overflow(tree, 9);
        assert(tree.minimum_->count == limit && !tree.summary_);

        tree.insert(1);
        const auto* cluster = tree.clusters_.find(0);
        assert(cluster && cluster->minimum_->count == limit);
        check_overflow(tree, 9);
        assert(cluster->minimum_->count == limit && tree.minimum_->count == 1);
        check_order(*tree.summary_, {0});

        VanEmdeBoas leaf(hash, 1);
        leaf.insert(0);
        leaf.insert(1);
        leaf.base_counts_[1] = limit - 1;
        leaf.insert(1);
        check_overflow(leaf, 1);
        assert(leaf.base_counts_[0] == 1 && leaf.base_counts_[1] == limit);
    }

    static void check_external_minimum(const SimpleTabulation& hash) {
        // O mínimo fica fora dos clusters, então o resumo não tem índice anterior a oferecer.
        VanEmdeBoas tree(hash);
        for (const auto key : {5u, 65536u, 65536u}) tree.insert(key);
        check_order(*tree.summary_, {1});
        assert(tree.predecessor(65536) == 5u);
        assert(tree.predecessor(65537) == 65536u);
        assert(!tree.predecessor(5));

        VanEmdeBoas same_index(hash);
        for (const auto key : {3u, 9u}) same_index.insert(key);
        check_order(*same_index.summary_, {0});
        assert(same_index.predecessor(9) == 3u);
        assert(same_index.predecessor(10) == 9u);
        assert(same_index.successor(3) == 9u);
    }

    static void check_queries_keep_layout(const SimpleTabulation& hash) {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        VanEmdeBoas tree(hash);
        for (const auto key : {0u, 65536u, largest}) tree.insert(key);
        const auto* summary = tree.summary_.get();
        const auto size = tree.clusters_.size();
        const auto capacity = tree.clusters_.capacity();

        // Os índices 2 e 32768 não têm cluster. Consultá-los não pode criar filhos.
        assert(tree.successor(131072) == largest);
        assert(tree.predecessor(131072) == 65536u);
        assert(tree.successor(2147483648u) == largest);
        assert(tree.predecessor(2147483648u) == 65536u);

        assert(tree.summary_.get() == summary);
        assert(tree.clusters_.size() == size && tree.clusters_.capacity() == capacity);
        assert(!tree.clusters_.find(2) && !tree.clusters_.find(32768));
        check_order(*summary, {1, 65535});
    }

    static void check_remove_and_promotion(const SimpleTabulation& hash) {
        // Caso da #16: promoção de registro repetido que esvazia o único cluster.
        VanEmdeBoas tree(hash);
        tree.insert(9);
        tree.insert(9);
        tree.insert(1);
        check_order(tree, {1, 9, 9});
        assert(tree.summary_ && tree.clusters_.size() == 1);

        tree.remove(1);
        assert(tree.minimum_ && tree.minimum_->key == 9 && tree.minimum_->count == 2);
        assert(tree.maximum_ == 9 && !tree.summary_ && tree.clusters_.capacity() == 0);
        check_order(tree, {9, 9});

        tree.remove(9);
        assert(tree.minimum_ && tree.minimum_->key == 9 && tree.minimum_->count == 1);
        assert(tree.maximum_ == 9 && !tree.summary_ && tree.clusters_.capacity() == 0);
        check_order(tree, {9});

        tree.remove(9);
        assert(!tree.minimum_ && tree.maximum_ == 0 && !tree.summary_ && tree.clusters_.capacity() == 0);
        check_order(tree, {});

        // Remoção em vazio não aloca nem altera estado.
        tree.remove(9);
        assert(!tree.minimum_ && !tree.summary_ && tree.clusters_.capacity() == 0);

        // Promoção de mínimo com multiplicidade quando o primeiro cluster permanece ocupado.
        for (const auto key : {1u, 5u, 5u, 5u, 9u, 9u, 65536u}) tree.insert(key);
        tree.remove(1);
        assert(tree.minimum_ && tree.minimum_->key == 5 && tree.minimum_->count == 3);
        assert(tree.maximum_ == 65536 && tree.summary_ && tree.clusters_.size() == 2);
        check_order(*tree.summary_, {0, 1});
        check_order(tree, {5, 5, 5, 9, 9, 65536});
    }

    static void check_remove_absent_and_extremes(const SimpleTabulation& hash) {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        VanEmdeBoas tree(hash);
        for (const auto key : {10u, 20u, 30u, 65536u, 131072u, largest, largest}) tree.insert(key);
        const auto* summary = tree.summary_.get();
        const auto size = tree.clusters_.size();
        const auto capacity = tree.clusters_.capacity();

        // Remoção ausente: menor que min, cluster ausente e dentro de cluster existente.
        for (const auto absent : {0u, 9u, 15u, 25u, 196608u, largest - 1}) {
            tree.remove(absent);
        }
        assert(tree.summary_.get() == summary && tree.clusters_.size() == size && tree.clusters_.capacity() == capacity);
        check_order(tree, {10, 20, 30, 65536, 131072, largest, largest});

        // Remove primeira ocorrência do máximo: mantém máximo e estrutura.
        tree.remove(largest);
        assert(tree.maximum_ == largest && tree.clusters_.size() == 4);
        check_order(tree, {10, 20, 30, 65536, 131072, largest});

        // Remove última ocorrência do máximo, esvaziando o último cluster.
        tree.remove(largest);
        assert(tree.maximum_ == 131072 && tree.clusters_.size() == 3);
        check_order(*tree.summary_, {0, 1, 2});
        assert(tree.predecessor(largest) == 131072u && !tree.successor(131072));

        // Remove cluster intermediário (índice 1).
        tree.remove(65536);
        assert(tree.clusters_.size() == 2 && !tree.clusters_.find(1));
        check_order(*tree.summary_, {0, 2});
        assert(tree.successor(30) == 131072u && tree.predecessor(131072) == 30u);

        // Remove último cluster restante; máximo passa para o cluster 0 (30).
        tree.remove(131072);
        assert(tree.maximum_ == 30 && tree.clusters_.size() == 1);
        check_order(*tree.summary_, {0});

        // Remove máximo dentro do cluster 0 com irmão 20 restante.
        tree.remove(30);
        assert(tree.maximum_ == 20 && tree.clusters_.size() == 1);

        // Remove 20 -> sobra só o mínimo 10; libera resumo e tabela.
        tree.remove(20);
        assert(tree.minimum_ && tree.minimum_->key == 10 && tree.maximum_ == 10);
        assert(!tree.summary_ && tree.clusters_.capacity() == 0);

        // Base de 1 bit: verifica max_key() e empty() após remover 1 mantendo 0.
        VanEmdeBoas leaf(hash, 1);
        leaf.insert(0);
        leaf.insert(0);
        leaf.insert(1);
        leaf.insert(1);
        leaf.remove(1);
        assert(leaf.max_key() == 1 && leaf.min_key() == 0 && leaf.successor(0) == 1u);
        leaf.remove(1);
        assert(leaf.max_key() == 0 && leaf.min_key() == 0 && !leaf.successor(0) && leaf.predecessor(1) == 0u);
        leaf.remove(0);
        assert(!leaf.empty() && leaf.min_key() == 0 && leaf.max_key() == 0);
        leaf.remove(0);
        assert(leaf.empty());
        leaf.remove(0);
        assert(leaf.empty());
    }

    static void check_cluster_growth_halving_and_empty(const SimpleTabulation& hash) {
        // Caso da #16: 0 como mínimo e muitos valores i << 16 na raiz.
        VanEmdeBoas tree(hash);
        tree.insert(0);
        for (std::uint32_t i = 1; i <= 40; ++i) tree.insert(i << 16);
        assert(tree.clusters_.size() == 40 && tree.clusters_.capacity() == 128);
        assert(tree.summary_ && tree.maximum_ == (40u << 16));

        for (std::uint32_t i = 40; i >= 4; --i) tree.remove(i << 16);
        assert(tree.clusters_.size() == 3 && tree.clusters_.capacity() == 16);
        assert(tree.maximum_ == (3u << 16));
        check_order(*tree.summary_, {1, 2, 3});
        for (std::uint32_t i = 1; i <= 3; ++i) assert(tree.clusters_.find(i));
        assert(!tree.clusters_.find(4));

        tree.remove(3u << 16);
        tree.remove(2u << 16);
        assert(tree.clusters_.size() == 1 && tree.clusters_.capacity() == 8);
        assert(tree.maximum_ == (1u << 16));
        check_order(*tree.summary_, {1});

        tree.remove(1u << 16);
        assert(tree.clusters_.size() == 0 && tree.clusters_.capacity() == 0);
        assert(!tree.summary_ && tree.maximum_ == 0 && tree.minimum_ && tree.minimum_->key == 0);

        tree.remove(0);
        assert(tree.empty() && !tree.summary_ && tree.clusters_.capacity() == 0);

        // Reinserção após retorno ao vazio.
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        for (const auto key : {largest, 0u, 65536u}) tree.insert(key);
        check_order(tree, {0, 65536, largest});
        assert(tree.successor(0) == 65536u && tree.predecessor(largest) == 65536u);
    }
};

int main(int argc, char* argv[]) {
    if (argc == 6 && std::string(argv[1]) == "--generate-cli") {
        const std::uint64_t seed = std::stoull(argv[2]);
        const int ops = std::stoi(argv[3]);
        return generate_cli_case(seed, ops, argv[4], argv[5]);
    }

    const SimpleTabulation hash(42);
    check_collisions_and_growth(hash);
    check_backward_shift_and_halving(hash);
    VanEmdeBoasTest::check_layout(hash);
    VanEmdeBoasTest::check_multiplicities(hash);
    VanEmdeBoasTest::check_count_limits(hash);
    VanEmdeBoasTest::check_external_minimum(hash);
    VanEmdeBoasTest::check_queries_keep_layout(hash);
    VanEmdeBoasTest::check_remove_and_promotion(hash);
    VanEmdeBoasTest::check_remove_absent_and_extremes(hash);
    VanEmdeBoasTest::check_cluster_growth_halving_and_empty(hash);
    check_successor(hash);
    check_predecessor(hash);

    check_against_multiset_oracle(hash, 1, 0x1, 1001, 150);
    check_against_multiset_oracle(hash, 2, 0x3, 1002, 200);
    check_against_multiset_oracle(hash, 3, 0x7, 1003, 250);
    check_against_multiset_oracle(hash, 5, 0x1f, 1005, 300);
    check_against_multiset_oracle(hash, 8, 0xff, 1008, 350);
    check_against_multiset_oracle(hash, 32, 0xc003c00f, 1032, 400);
    check_against_multiset_oracle(SimpleTabulation(999), 32, 0xffffffffu, 2032, 400);

    VanEmdeBoas leaf(hash, 1);
    leaf.insert(1);
    check_order(leaf, {1});
    leaf.insert(0);
    leaf.insert(1);
    leaf.insert(0);
    leaf.insert(0);
    check_order(leaf, {0, 0, 0, 1, 1});

    VanEmdeBoas odd_width(hash, 3);
    for (const auto key : {7u, 4u, 2u, 5u, 1u, 0u, 6u, 3u}) odd_width.insert(key);
    check_order(odd_width, {0, 1, 2, 3, 4, 5, 6, 7});

    std::cout << "Tabela de clusters, representação vEB e regressão diferencial verificadas\n";
}
