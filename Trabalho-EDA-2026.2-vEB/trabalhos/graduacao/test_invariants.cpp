#include "van_emde_boas.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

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
        std::vector<std::uint32_t> out;
        for (const auto& [key, count] : counts_) {
            out.insert(out.end(), static_cast<std::size_t>(count), key);
        }
        return out;
    }

    bool empty() const noexcept { return counts_.empty(); }

private:
    std::map<std::uint32_t, std::uint64_t> counts_;
};

struct TreeStats {
    std::size_t nodes = 0;
    std::size_t data_nodes = 0;
    std::size_t summary_nodes = 0;
    std::size_t direct_summaries = 0;
    std::size_t table_entries = 0;
    std::size_t table_capacity = 0;
    std::size_t vector_capacity = 0;
    std::size_t distinct_keys = 0;
    std::uint64_t total_occurrences = 0;
    std::size_t max_depth = 0;
    std::array<std::size_t, 8> entries_per_depth{};

    bool same_layout(const TreeStats& other) const noexcept {
        return nodes == other.nodes && data_nodes == other.data_nodes &&
               summary_nodes == other.summary_nodes &&
               direct_summaries == other.direct_summaries &&
               table_entries == other.table_entries &&
               table_capacity == other.table_capacity && vector_capacity == other.vector_capacity &&
               max_depth == other.max_depth && entries_per_depth == other.entries_per_depth;
    }
};

bool is_power_of_two(std::size_t value) noexcept {
    return value != 0 && (value & (value - 1)) == 0;
}

std::vector<std::uint32_t> collect_expanded(const VanEmdeBoas& tree) {
    std::vector<std::uint32_t> out;
    tree.for_each([&](std::uint32_t key) { out.push_back(key); });
    return out;
}

}  // namespace

struct VanEmdeBoasTest {
    static std::optional<std::string> validate_node(const VanEmdeBoas& node,
                                                    const SimpleTabulation& expected_hash,
                                                    bool is_summary,
                                                    std::size_t depth,
                                                    TreeStats& stats,
                                                    std::vector<std::uint32_t>* out_keys) {
        if (&node.hash_ != &expected_hash) return "referência de SimpleTabulation não compartilhada";
        if (node.bits_ < 1 || node.bits_ > 32) return "largura de bits inválida";
        if (depth >= stats.entries_per_depth.size()) return "profundidade excedeu o esperado";

        ++stats.nodes;
        if (is_summary) {
            ++stats.summary_nodes;
        } else {
            ++stats.data_nodes;
        }
        if (depth > stats.max_depth) stats.max_depth = depth;

        const auto& table = node.clusters_;
        const std::size_t vec_cap = table.slots_.capacity();
        const std::size_t slot_count = table.slots_.size();
        if (vec_cap != slot_count) return "capacidade oculta retida em std::vector da tabela";

        if (node.bits_ == 1) {
            if (node.minimum_.has_value()) return "folha de 1 bit não deve usar minimum_";
            if (node.summary_ != nullptr) return "folha de 1 bit não deve alocar summary_";
            if (table.size_ != 0 || slot_count != 0 || vec_cap != 0) {
                return "folha de 1 bit reteve armazenamento na tabela";
            }
            if (is_summary && (node.base_counts_[0] > 1 || node.base_counts_[1] > 1)) {
                return "folha de resumo acumulou multiplicidade > 1";
            }
            const bool has0 = node.base_counts_[0] != 0;
            const bool has1 = node.base_counts_[1] != 0;
            if (has0 || has1) {
                if (node.min_key() != (has0 ? 0u : 1u)) return "min_key() inconsistente na folha";
                if (node.max_key() != (has1 ? 1u : 0u)) return "max_key() inconsistente na folha";
            }
            for (std::uint32_t k = 0; k < 2; ++k) {
                if (node.base_counts_[k] != 0) {
                    if (out_keys) out_keys->push_back(k);
                    if (!is_summary) {
                        ++stats.distinct_keys;
                        stats.total_occurrences += node.base_counts_[k];
                    }
                }
            }
            return std::nullopt;
        }

        // Nó interno vazio.
        if (!node.minimum_) {
            if (node.maximum_ != 0) return "nó vazio manteve maximum_ != 0";
            if (node.summary_ != nullptr) return "nó vazio reteve summary_";
            if (table.size_ != 0 || slot_count != 0 || vec_cap != 0) {
                return "nó vazio reteve tabela de clusters";
            }
            return std::nullopt;
        }

        const auto min_rec = *node.minimum_;
        if (min_rec.count == 0) return "frequência canônica zero em minimum_";
        if (is_summary && min_rec.count != 1) return "resumo acumulou frequência != 1 em minimum_";
        if (node.bits_ < 32 && ((min_rec.key >> node.bits_) != 0 || (node.maximum_ >> node.bits_) != 0)) {
            return "extremo fora do domínio de bits_";
        }
        if (min_rec.key > node.maximum_) return "minimum_->key > maximum_";

        if (out_keys) out_keys->push_back(min_rec.key);
        if (!is_summary) {
            ++stats.distinct_keys;
            stats.total_occurrences += min_rec.count;
        }

        // Nó interno unitário.
        if (!node.summary_) {
            if (node.maximum_ != min_rec.key) return "nó unitário com maximum_ != minimum_->key";
            if (table.size_ != 0 || slot_count != 0 || vec_cap != 0) {
                return "nó unitário reteve tabela de clusters";
            }
            return std::nullopt;
        }

        // Nó interno com clusters ativos.
        const unsigned low_bits = node.bits_ / 2;
        const unsigned high_bits = node.bits_ - low_bits;
        if (node.summary_->bits_ != high_bits) return "largura de bits do summary_ incorreta";
        if (node.summary_->empty()) return "summary_ vazio não foi liberado";
        if (min_rec.key >= node.maximum_) return "nó com clusters exige minimum_->key < maximum_";

        if (slot_count < 8 || !is_power_of_two(slot_count)) {
            return "capacidade da tabela não vazia deve ser potência de 2 >= 8";
        }
        if (table.size_ == 0) return "tabela alocada com size_ == 0";
        if (table.size_ > slot_count / 2) return "fator de carga excedeu 1/2";
        if (slot_count > 8 && table.size_ < slot_count / 8) {
            return "tabela acima do piso 8 com ocupação abaixo de 1/8";
        }

        stats.table_entries += table.size_;
        stats.table_capacity += slot_count;
        stats.vector_capacity += vec_cap;
        stats.entries_per_depth[depth] += table.size_;
        ++stats.direct_summaries;

        std::vector<std::uint32_t> summary_keys;
        if (auto err = validate_node(*node.summary_, expected_hash, true, depth + 1, stats, &summary_keys)) {
            return err;
        }
        const std::set<std::uint32_t> summary_set(summary_keys.begin(), summary_keys.end());
        if (summary_set.size() != summary_keys.size()) return "resumo possui índices duplicados";

        std::set<std::uint32_t> table_indices;
        std::size_t occupied = 0;
        std::uint32_t observed_max = 0;
        bool has_cluster_key = false;

        for (const auto& slot : table.slots_) {
            if (!slot.child) continue;
            ++occupied;
            if (high_bits < 32 && (slot.index >> high_bits) != 0) {
                return "índice de cluster fora do domínio high_bits";
            }
            if (table.find(slot.index) != slot.child.get()) {
                return "cadeia de sondagem linear quebrada para entrada ocupada";
            }
            if (!table_indices.insert(slot.index).second) {
                return "índice duplicado na tabela de clusters";
            }
            if (slot.child->bits_ != low_bits) return "filho com largura de bits incorreta";
            if (slot.child->empty()) return "cluster vazio retido na tabela";

            std::vector<std::uint32_t> child_keys;
            if (auto err = validate_node(*slot.child, expected_hash, is_summary, depth + 1, stats, &child_keys)) {
                return err;
            }
            if (child_keys.empty()) return "cluster sem chaves retido na tabela";

            const std::uint32_t prefix = slot.index << low_bits;
            for (const auto low_key : child_keys) {
                const std::uint32_t full_key = prefix | low_key;
                if (full_key <= min_rec.key) {
                    return "mínimo externo vazou ou chave <= minimum_ presente em cluster";
                }
                if (!has_cluster_key || full_key > observed_max) {
                    observed_max = full_key;
                    has_cluster_key = true;
                }
                if (out_keys) out_keys->push_back(full_key);
            }
        }

        if (occupied != table.size_) return "contagem de slots ocupados diverge de size_";
        if (table_indices != summary_set) return "conjunto de índices de summary_ diverge da tabela";
        if (!has_cluster_key || observed_max != node.maximum_) {
            return "maximum_ em cache diverge da maior chave armazenada nos clusters";
        }

        const std::uint32_t last_index = node.summary_->max_key();
        const auto* last_cluster = table.find(last_index);
        if (!last_cluster) return "summary_->max_key() sem filho correspondente na tabela";
        if (((last_index << low_bits) | last_cluster->max_key()) != node.maximum_) {
            return "maximum_ diverge da recomposição via summary_->max_key()";
        }

        return std::nullopt;
    }

    static std::optional<std::string> validate_invariants(const VanEmdeBoas& root,
                                                          const SimpleTabulation& expected_hash,
                                                          TreeStats& stats) {
        stats = TreeStats{};
        if (auto err = validate_node(root, expected_hash, false, 0, stats, nullptr)) {
            return err;
        }
        if (root.bits_ == 32) {
            const std::size_t n = stats.distinct_keys;
            if (n == 0) {
                if (stats.nodes != 1 || stats.summary_nodes != 0 || stats.direct_summaries != 0 ||
                    stats.table_entries != 0 || stats.table_capacity != 0 || stats.vector_capacity != 0) {
                    return "árvore de 32 bits vazia reteve nós ou capacidade";
                }
            } else {
                const std::size_t weight_limit = n - 1;
                for (std::size_t depth = 0; depth < 5; ++depth) {
                    if (stats.entries_per_depth[depth] > weight_limit) {
                        return "soma de entradas no nível excedeu n - 1";
                    }
                }
                if (stats.entries_per_depth[5] != 0) {
                    return "nível base (1 bit) não pode conter entradas de tabela";
                }
                if (stats.nodes != 1 + stats.table_entries + stats.direct_summaries) {
                    return "identidade nodes == 1 + table_entries + direct_summaries violada";
                }
                if (stats.direct_summaries > stats.table_entries) {
                    return "direct_summaries excedeu table_entries";
                }
                if (stats.table_entries > 5 * weight_limit) {
                    return "total de entradas de tabela excedeu 5 * (n - 1)";
                }
                if (stats.table_capacity > 8 * stats.table_entries) {
                    return "capacidade total das tabelas excedeu 8 * entradas";
                }
                if (stats.nodes > 1 + 2 * stats.table_entries) {
                    return "número de nós alocados excedeu 1 + 2 * entradas";
                }
            }
        }
        return std::nullopt;
    }

    static TreeStats assert_valid(const VanEmdeBoas& root,
                                  const SimpleTabulation& expected_hash,
                                  const char* context) {
        TreeStats stats;
        if (const auto err = validate_invariants(root, expected_hash, stats)) {
            std::cerr << "Violação de invariante em [" << context << "]: " << *err << '\n';
            std::exit(1);
        }
        return stats;
    }

    static void check_exhaustive_3bit_universe(const SimpleTabulation& hash) {
        for (unsigned mask = 0; mask < 256; ++mask) {
            for (const bool descending : {false, true}) {
                VanEmdeBoas tree(hash, 3);
                MultisetOracle oracle;
                assert_valid(tree, hash, "3bit-init");

                for (int i = 0; i < 8; ++i) {
                    const std::uint32_t key = descending ? static_cast<std::uint32_t>(7 - i)
                                                         : static_cast<std::uint32_t>(i);
                    if ((mask & (1u << key)) == 0) continue;
                    tree.insert(key);
                    oracle.insert(key);
                    // Insere duplicata nos bits pares para exercitar multiplicidade na troca de mínimo.
                    if ((key & 1u) == 0) {
                        tree.insert(key);
                        oracle.insert(key);
                    }
                    assert_valid(tree, hash, "3bit-insert");
                }

                assert(collect_expanded(tree) == oracle.expanded());
                for (std::uint32_t q = 0; q < 8; ++q) {
                    assert(tree.successor(q) == oracle.successor(q));
                    assert(tree.predecessor(q) == oracle.predecessor(q));
                }

                // Remoção de ausentes e drenagem completa validando invariantes a cada passo.
                for (std::uint32_t k = 0; k < 8; ++k) {
                    if ((mask & (1u << k)) == 0) {
                        tree.remove(k);
                        assert_valid(tree, hash, "3bit-remove-absent");
                    }
                }
                for (int i = 0; i < 8; ++i) {
                    const std::uint32_t key = descending ? static_cast<std::uint32_t>(i)
                                                         : static_cast<std::uint32_t>(7 - i);
                    while (true) {
                        const auto before = oracle.expanded();
                        tree.remove(key);
                        oracle.remove(key);
                        assert_valid(tree, hash, "3bit-remove");
                        const auto after = oracle.expanded();
                        assert(collect_expanded(tree) == after);
                        for (std::uint32_t q = 0; q < 8; ++q) {
                            assert(tree.successor(q) == oracle.successor(q));
                            assert(tree.predecessor(q) == oracle.predecessor(q));
                        }
                        if (before.size() == after.size()) break;
                    }
                }

                const TreeStats empty_stats = assert_valid(tree, hash, "3bit-empty");
                assert(empty_stats.nodes == 1 && empty_stats.summary_nodes == 0 &&
                       empty_stats.table_entries == 0 && empty_stats.table_capacity == 0 &&
                       empty_stats.vector_capacity == 0);
            }
        }
    }

    static void check_multiplicity_and_streaming_imp(const SimpleTabulation& hash) {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        std::vector<std::uint32_t> keys = {0u, 1u, 65535u, 65536u, 2147483648u, largest};
        for (std::uint32_t i = 1; i <= 94; ++i) {
            keys.push_back((i * 257u) << 16 | (i * 13u));
        }

        VanEmdeBoas low_mult(hash);
        VanEmdeBoas high_mult(hash);
        for (const auto key : keys) {
            low_mult.insert(key);
            for (int r = 0; r < 500; ++r) high_mult.insert(key);
        }

        const TreeStats s_low = assert_valid(low_mult, hash, "mult-low");
        const TreeStats s_high = assert_valid(high_mult, hash, "mult-high");
        assert(s_low.distinct_keys == 100 && s_high.distinct_keys == 100);
        assert(s_low.total_occurrences == 100 && s_high.total_occurrences == 50000);
        assert(s_low.same_layout(s_high));

        // Emissão em fluxo de 100.000 ocorrências de uma única chave sem buffer proporcional a m.
        VanEmdeBoas single_key(hash);
        constexpr std::uint64_t repetitions = 100000;
        for (std::uint64_t i = 0; i < repetitions; ++i) single_key.insert(424242u);
        const TreeStats before = assert_valid(single_key, hash, "stream-before");
        assert(before.nodes == 1 && before.table_capacity == 0 && before.total_occurrences == repetitions);

        std::uint64_t emitted = 0;
        single_key.for_each([&](std::uint32_t key) {
            assert(key == 424242u);
            ++emitted;
        });
        assert(emitted == repetitions);
        const TreeStats after = assert_valid(single_key, hash, "stream-after");
        assert(before.same_layout(after));
    }

    static void check_queries_zero_allocation(const SimpleTabulation& hash) {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        auto exercise_queries = [&](const VanEmdeBoas& tree, const char* label) {
            const TreeStats before = assert_valid(tree, hash, label);
            for (const auto q : {0u, 1u, 65535u, 65536u, 131072u, 2147483648u, largest - 1, largest}) {
                (void)tree.successor(q);
                (void)tree.predecessor(q);
            }
            for (std::uint32_t i = 0; i < 64; ++i) {
                (void)tree.successor(i << 16);
                (void)tree.predecessor((i << 16) | 123u);
            }
            std::size_t visited = 0;
            tree.for_each([&](std::uint32_t) { ++visited; });
            assert(visited == before.total_occurrences);
            const TreeStats after = assert_valid(tree, hash, label);
            assert(before.same_layout(after));
        };

        VanEmdeBoas empty_tree(hash);
        exercise_queries(empty_tree, "queries-empty");

        VanEmdeBoas singleton(hash);
        singleton.insert(65536u);
        exercise_queries(singleton, "queries-singleton");

        VanEmdeBoas sparse(hash);
        for (std::uint32_t i = 0; i < 40; ++i) sparse.insert((i * 1009u) << 16 | (i * 17u));
        sparse.insert(largest);
        exercise_queries(sparse, "queries-sparse");
    }

    static void check_32bit_space_cycles(const SimpleTabulation& hash) {
        // 1. Muitos clusters distintos na raiz (i << 16).
        {
            VanEmdeBoas tree(hash);
            tree.insert(0);
            for (std::uint32_t i = 1; i <= 1000; ++i) tree.insert(i << 16);
            const TreeStats peak = assert_valid(tree, hash, "32bit-many-clusters-peak");
            assert(peak.distinct_keys == 1001);
            assert(tree.clusters_.size() == 1000 && tree.clusters_.capacity() == 2048);

            // Apaga quase todos (restam 5 clusters + mínimo 0): 5 >= 32/8, então capacidade fica em 32.
            for (std::uint32_t i = 1000; i >= 6; --i) tree.remove(i << 16);
            const TreeStats shrunk5 = assert_valid(tree, hash, "32bit-many-clusters-shrunk-5");
            assert(shrunk5.distinct_keys == 6);
            assert(tree.clusters_.size() == 5 && tree.clusters_.capacity() == 32);
            assert(shrunk5.table_capacity < peak.table_capacity / 10);

            // Remover mais 2 deixa 3 < 32/8: reduz exatamente para 16.
            tree.remove(5u << 16);
            tree.remove(4u << 16);
            const TreeStats shrunk3 = assert_valid(tree, hash, "32bit-many-clusters-shrunk-3");
            assert(shrunk3.distinct_keys == 4);
            assert(tree.clusters_.size() == 3 && tree.clusters_.capacity() == 16);

            // Repõe 300 novas chaves em outros índices altos.
            for (std::uint32_t i = 2000; i < 2300; ++i) tree.insert((i << 16) | 7u);
            const TreeStats refilled = assert_valid(tree, hash, "32bit-many-clusters-refilled");
            assert(refilled.distinct_keys == 304);

            // Esvazia completamente.
            for (std::uint32_t i = 2000; i < 2300; ++i) tree.remove((i << 16) | 7u);
            for (std::uint32_t i = 1; i <= 3; ++i) tree.remove(i << 16);
            tree.remove(0);
            const TreeStats empty = assert_valid(tree, hash, "32bit-many-clusters-empty");
            assert(empty.nodes == 1 && empty.table_entries == 0 && empty.table_capacity == 0 &&
                   empty.vector_capacity == 0);
        }

        // 2. Muitos resíduos dentro do mesmo cluster ((42 << 16) | j).
        {
            VanEmdeBoas tree(hash);
            tree.insert(0);
            constexpr std::uint32_t prefix = 42u << 16;
            for (std::uint32_t j = 1; j <= 1000; ++j) tree.insert(prefix | j);
            const TreeStats peak = assert_valid(tree, hash, "32bit-same-cluster-peak");
            assert(peak.distinct_keys == 1001);
            assert(tree.clusters_.size() == 1 && tree.clusters_.capacity() == 8);

            for (std::uint32_t j = 1000; j >= 6; --j) tree.remove(prefix | j);
            const TreeStats shrunk = assert_valid(tree, hash, "32bit-same-cluster-shrunk");
            assert(shrunk.distinct_keys == 6);
            assert(shrunk.table_capacity < peak.table_capacity / 10);

            for (std::uint32_t j = 2000; j < 2300; ++j) tree.insert(prefix | j);
            assert_valid(tree, hash, "32bit-same-cluster-refilled");

            for (std::uint32_t j = 2000; j < 2300; ++j) tree.remove(prefix | j);
            for (std::uint32_t j = 1; j <= 5; ++j) tree.remove(prefix | j);
            tree.remove(0);
            const TreeStats empty = assert_valid(tree, hash, "32bit-same-cluster-empty");
            assert(empty.nodes == 1 && empty.table_entries == 0 && empty.table_capacity == 0 &&
                   empty.vector_capacity == 0);
        }
    }

    static void check_32bit_min_swap_and_promotion(const SimpleTabulation& hash) {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        VanEmdeBoas tree(hash);
        MultisetOracle oracle;
        assert_valid(tree, hash, "32bit-minswap-empty");

        // Inserção em ordem decrescente com duplicatas força trocas sucessivas de mínimo em 32 bits.
        for (const auto key : {largest, largest, 2147483648u, 65536u, 65536u, 65535u, 10u, 10u, 10u, 0u}) {
            tree.insert(key);
            oracle.insert(key);
            assert_valid(tree, hash, "32bit-minswap-insert");
            assert(collect_expanded(tree) == oracle.expanded());
        }

        // Remoção sucessiva do mínimo (promovendo registros com multiplicidade, tanto mantendo quanto esvaziando clusters).
        for (const auto key : {0u, 10u, 10u, 10u, 65535u, 65536u, 65536u, 2147483648u, largest, largest}) {
            tree.remove(key);
            oracle.remove(key);
            assert_valid(tree, hash, "32bit-minswap-remove");
            assert(collect_expanded(tree) == oracle.expanded());
            for (const auto q : {0u, 10u, 65535u, 65536u, 2147483648u, largest}) {
                assert(tree.successor(q) == oracle.successor(q));
                assert(tree.predecessor(q) == oracle.predecessor(q));
            }
        }
        const TreeStats end_stats = assert_valid(tree, hash, "32bit-minswap-end");
        assert(oracle.empty() && end_stats.nodes == 1 && end_stats.table_capacity == 0);
    }

    static void check_tabulation_seed_independence() {
        constexpr auto largest = std::numeric_limits<std::uint32_t>::max();
        struct Op {
            enum class Kind { Inc, Rem, Suc, Pre, Imp } kind;
            std::uint32_t key = 0;
        };

        std::mt19937_64 gen(20261207ULL);
        const std::vector<std::uint32_t> special = {0u, 1u, 65535u, 65536u, 2147483648u, largest};
        std::vector<Op> script;
        std::vector<std::uint32_t> pool = special;
        for (int i = 0; i < 60; ++i) pool.push_back(static_cast<std::uint32_t>(gen()) & 0xc003c00fu);

        for (int step = 0; step < 500; ++step) {
            const unsigned r = static_cast<unsigned>(gen() % 100);
            const std::uint32_t key = pool[gen() % pool.size()];
            if (r < 38) {
                script.push_back({Op::Kind::Inc, key});
            } else if (r < 68) {
                script.push_back({Op::Kind::Rem, key});
            } else if (r < 82) {
                script.push_back({Op::Kind::Suc, key});
            } else if (r < 96) {
                script.push_back({Op::Kind::Pre, key});
            } else {
                script.push_back({Op::Kind::Imp, 0});
            }
        }
        // Drena todas as chaves do pool ao final.
        for (const auto key : pool) {
            for (int rep = 0; rep < 15; ++rep) script.push_back({Op::Kind::Rem, key});
        }
        script.push_back({Op::Kind::Imp, 0});

        const std::array<std::uint64_t, 5> hash_seeds = {1ULL, 42ULL, 1337ULL, 2026ULL, 999999ULL};
        for (const auto seed : hash_seeds) {
            const SimpleTabulation hash(seed);
            VanEmdeBoas tree(hash);
            MultisetOracle oracle;
            std::size_t step_index = 0;
            for (const auto& op : script) {
                ++step_index;
                switch (op.kind) {
                    case Op::Kind::Inc:
                        tree.insert(op.key);
                        oracle.insert(op.key);
                        break;
                    case Op::Kind::Rem:
                        tree.remove(op.key);
                        oracle.remove(op.key);
                        break;
                    case Op::Kind::Suc:
                        assert(tree.successor(op.key) == oracle.successor(op.key));
                        break;
                    case Op::Kind::Pre:
                        assert(tree.predecessor(op.key) == oracle.predecessor(op.key));
                        break;
                    case Op::Kind::Imp:
                        assert(collect_expanded(tree) == oracle.expanded());
                        assert_valid(tree, hash, "seed-independence-imp");
                        break;
                }
                if (step_index % 50 == 0) {
                    assert_valid(tree, hash, "seed-independence-mid");
                }
            }
            const TreeStats end_stats = assert_valid(tree, hash, "seed-independence-end");
            assert(oracle.empty() && end_stats.nodes == 1 && end_stats.table_capacity == 0);
        }
    }

    static void check_detector_catches_violations(const SimpleTabulation& hash) {
        TreeStats stats;

        // 1. Capacidade oculta retida em std::vector de tabela vazia.
        {
            VanEmdeBoas bad(hash);
            bad.clusters_.slots_.reserve(16);
            assert(validate_invariants(bad, hash, stats).has_value());
        }

        // 2. Resumo vazio não liberado em nó unitário.
        {
            VanEmdeBoas bad(hash);
            bad.insert(10);
            bad.summary_ = std::make_unique<VanEmdeBoas>(hash, 16);
            assert(validate_invariants(bad, hash, stats).has_value());
        }

        // 3. Cache maximum_ dessincronizado.
        {
            VanEmdeBoas bad(hash);
            bad.insert(10);
            bad.insert(20);
            bad.maximum_ = 15;
            assert(validate_invariants(bad, hash, stats).has_value());
        }

        // 4. Entrada órfã na tabela de clusters ausente do resumo.
        {
            VanEmdeBoas bad(hash);
            bad.insert(10);
            bad.insert(65536);
            auto orphan = std::make_unique<VanEmdeBoas>(hash, 16);
            orphan->insert(5);
            bad.clusters_.insert(2, std::move(orphan));
            assert(validate_invariants(bad, hash, stats).has_value());
        }

        // 5. Mínimo externo duplicado dentro de um cluster.
        {
            VanEmdeBoas bad(hash);
            bad.insert(10);
            bad.insert(20);
            bad.clusters_.find(0)->insert(10);
            assert(validate_invariants(bad, hash, stats).has_value());
        }

        // 6. Frequência canônica zerada.
        {
            VanEmdeBoas bad(hash);
            bad.insert(10);
            bad.minimum_->count = 0;
            assert(validate_invariants(bad, hash, stats).has_value());
        }
    }
};

int main() {
    const SimpleTabulation hash(42);
    VanEmdeBoasTest::check_exhaustive_3bit_universe(hash);
    VanEmdeBoasTest::check_multiplicity_and_streaming_imp(hash);
    VanEmdeBoasTest::check_queries_zero_allocation(hash);
    VanEmdeBoasTest::check_32bit_space_cycles(hash);
    VanEmdeBoasTest::check_32bit_min_swap_and_promotion(hash);
    VanEmdeBoasTest::check_tabulation_seed_independence();
    VanEmdeBoasTest::check_detector_catches_violations(hash);

    std::cout << "Invariantes estruturais, espaço linear e independência de semente verificados\n";
}
