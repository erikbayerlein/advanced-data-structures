# JEMA — Estruturas de Dados Avançadas, Trabalho 02 (Graduação)

Estrutura **van Emde Boas (vEB) esparsa com espaço linear** para multiconjunto de inteiros não negativos de 32 bits (`0` a `4294967295`), com tabela de dispersão própria por nó usando endereçamento aberto, tentativa linear, *table doubling/halving* e *simple tabulation hashing* compartilhado.

## Equipe

- Marcelo Marques (matrícula 536927)
- Julia Naomi (matrícula 538606)
- Erik Bayerlein (matrícula 537606)

## Linguagem e ambiente

- **Linguagem:** C++17 (`-std=c++17`), apenas biblioteca padrão.
- **Testado em:** Linux Alpine 3.20 (GCC 13.2.1, GNU Make 4.4.1) e Debian 12 (GCC 12.2.0, GNU Make 4.3). Qualquer compilador C++17 serve (`make build CXX=clang++`).

## Compilar e executar

Nesta pasta (`Trabalho-EDA-2026.2-vEB/trabalhos/graduacao/`):

```sh
make build
make run INPUT=../../testes/teste01.in
```

- `build` compila `main.cpp` e `van_emde_boas.cpp` no executável `programa`, sem imprimir nada.
- `run` compila se necessário e passa `INPUT` como **caminho** do arquivo de comandos. O caminho pode ser relativo, absoluto ou conter espaços, e a extensão não importa.
- O `stdout` contém somente as respostas (`SUC`, `PRE` e `IMP`). `INC` e `REM` são silenciosos. Erros (arquivo ausente, linha inválida, estouro de contador) vão para o `stderr`, com código de saída 2.
- `make -C trabalhos/graduacao run INPUT=...` não acrescenta linhas no GNU Make 4.4+ (`MAKEFLAGS += --no-print-directory`); em versões anteriores como o GNU Make 4.3, use `make --no-print-directory -C trabalhos/graduacao run INPUT=...` ou execute de dentro da pasta.

## Arquivos, estruturas e funções

### `cluster_table.hpp`: tabulação simples e tabela de clusters

- **`SimpleTabulation`**: gerador de dispersão por *simple tabulation hashing* compartilhado por referência entre todas as tabelas de clusters da árvore (raiz, filhos e resumos).
  - `tables_` (`std::array<std::array<std::uint64_t, 256>, 4>`): quatro tabelas de 256 valores aleatórios de 64 bits.
  - `SimpleTabulation(seed)`: preenche as quatro tabelas com `std::mt19937_64`.
  - `operator()(key)`: separa a chave de 32 bits em quatro bytes de 8 bits e combina por XOR as quatro entradas correspondentes.
- **`ClusterTable<Child>`**: tabela de dispersão com endereçamento aberto e tentativa linear circular, alocada sob demanda.
  - `Entry`: par `(index, child)` com o índice do cluster (`std::uint32_t`) e a posse do filho (`std::unique_ptr<Child>`). Um ponteiro nulo indica slot livre.
  - `hash_`: referência para a instância compartilhada de `SimpleTabulation`.
  - `slots_` (`std::vector<Entry>`): vetor de posições (capacidade `0` quando vazia; potência de dois `≥ 8` quando ocupada).
  - `size_`: número de entradas vivas.
  - `ClusterTable(hash)`: cria uma tabela vazia sem alocar vetor.
  - `find(index)` (versões `const` e não-`const`): percorre a sequência de sondagem linear circular e devolve o ponteiro para o filho ou `nullptr`, sem alocar.
  - `reserve_for_insert()`: dobra a capacidade (ou inicializa em `8`) quando `size_ == slots_.size() / 2`.
  - `insert(index, child)`: garante folga por `reserve_for_insert()` e grava `(index, child)` na primeira posição livre da sondagem.
  - `erase(index)`: remove `index` se existir. Ao chegar a `size_ == 0`, devolve integralmente o armazenamento com `std::vector<Entry>().swap(slots_)`. Caso contrário, fecha a lacuna por deslocamento para trás circular até o primeiro slot livre e reduz pela metade quando `slots_.size() > 8` e `size_ < slots_.size() / 8`.
  - `size()` e `capacity()`: quantidade de entradas vivas e capacidade atual do vetor.
  - `find_slot(slots, index)` e `rehash(new_capacity)`: auxiliares privados de sondagem circular e reconstrução preservando os ponteiros proprietários dos filhos.

### `van_emde_boas.hpp` / `van_emde_boas.cpp`: van Emde Boas esparsa

- `add_occurrences(count, added)` (auxiliar `static` em `van_emde_boas.cpp`): soma ocorrências verificando estouro de `std::uint64_t` e lançando `std::overflow_error`.
- **`VanEmdeBoas`**: nó recursivo parametrizado pela largura `bits_` (`1 ≤ bits_ ≤ 32`, padrão `32` na raiz).
  - `Record`: par `(key, count)` com a chave local (`std::uint32_t`) e sua multiplicidade (`std::uint64_t`).
  - `RemoveMode`: `Single` (remove uma ocorrência) ou `All` (remove o registro inteiro, usado na promoção do mínimo e nos resumos).
  - `hash_`: referência para a `SimpleTabulation` compartilhada.
  - `bits_`: largura do universo local (`2^bits_`), particionada em `low_bits = bits_ / 2` e `bits_ - low_bits`.
  - `minimum_` (`std::optional<Record>`): registro canônico do menor valor em nós internos (`bits_ > 1`), armazenado **fora** dos clusters; ausente quando o nó está vazio.
  - `maximum_` (`std::uint32_t`): cópia em cache da maior chave em nós internos não vazios.
  - `base_counts_` (`std::array<std::uint64_t, 2>`): contadores de ocorrências de `0` e `1` no caso base (`bits_ == 1`).
  - `summary_` (`std::unique_ptr<VanEmdeBoas>`): resumo vEB dos índices de clusters ocupados, alocado sob demanda e liberado quando esvazia.
  - `clusters_` (`ClusterTable<VanEmdeBoas>`): tabela de clusters materializados.
- **Funções públicas:**
  - `VanEmdeBoas(hash, bits)`: cria um nó vazio de largura `bits` sem alocar filhos nem resumo.
  - `insert(key)` (`INC`): inclui uma ocorrência de `key`, delegando para `insert(Record{key, 1})`.
  - `remove(key)` (`REM`): remove uma ocorrência de `key` (ou não altera nada se ausente), delegando para `remove(key, RemoveMode::Single)`.
  - `for_each(visit)` (`IMP`): percorre as chaves em ordem crescente repetindo cada valor em fluxo conforme sua multiplicidade.
  - `successor(key)` (`SUC`): devolve a menor chave presente estritamente maior que `key`, ou `std::nullopt` (impresso como `inf`), sem alterar a estrutura.
  - `predecessor(key)` (`PRE`): devolve a maior chave presente estritamente menor que `key`, ou `std::nullopt` (impresso como `-inf`), sem alterar a estrutura.
- **Auxiliares privados:**
  - `insert(record)`: trata base de 1 bit, nó vazio, incremento do mínimo e troca de mínimo (movendo o registro antigo com toda a sua frequência para o cluster destino). Quando cria um cluster unitário novo, reserva a tabela, atualiza `summary_` e registra o filho.
  - `remove(key, mode)`: trata base de 1 bit, ausência, decremento de frequência, promoção do registro mínimo completo do primeiro cluster ao remover `minimum_` e atualização de `maximum_`.
  - `release_empty_cluster(index)`: apaga o cluster vazio de `clusters_`, remove seu índice de `summary_` e libera `summary_` quando vazio (ajustando `maximum_ = minimum_->key`).
  - `for_each_record(visit)`: emite `minimum_` e depois percorre os índices de `summary_` em ordem crescente visitando cada cluster na tabela.
  - `empty()`, `min_record()`, `min_key()` e `max_key()`: consultas em `O(1)` sobre presença e extremos locais (na base de 1 bit, derivadas de `base_counts_`).

### `main.cpp`: leitura e saída

- `Operation` (`Include`, `Remove`, `Successor`, `Predecessor`, `Print`) e `Command` (`operation`, `key`): comando já validado.
- `parse_uint32(text, value)`: converte texto decimal para `std::uint32_t` via `std::from_chars`, rejeitando sinais, sobras e valores fora de `[0, 4294967295]`.
- `parse_command(line, command)`: reconhece `INC N`, `REM N`, `SUC N`, `PRE N` e `IMP` e recusa tokens extras ou comandos desconhecidos.
- `print_neighbor(line, neighbor, absent)`: ecoa a linha original e imprime o vizinho encontrado ou `inf`/`-inf`.
- `main(argc, argv)`: abre `argv[1]`, inicializa uma única `SimpleTabulation` com `std::random_device` e processa o arquivo linha a linha em fluxo até EOF (aceita `\r\n`).

### `Makefile`

Alvos `build`, `run` (com `INPUT`), `test` (suíte completa: `test_cli.sh`, `test_veb` e `test_invariants`), `test-invariants`, `test-sanitizers` (ASan/UBSan) e `clean`.

## Decisões locais

Escolhas da equipe para pontos que o enunciado deixa em aberto (não são exigências fixas do enunciado):

- **Variante com mínimo externo e `max` em cache:** apenas `minimum_` fica fora dos clusters (como na aula de referência); `maximum_` é mantido em cache e, para duas ou mais chaves, também reside em um cluster. Na consulta `PRE`, quando o resumo não indica cluster anterior, a resposta recai no mínimo externo.
- **Multiplicidades no registro canônico:** cada chave distinta guarda seu contador `std::uint64_t` junto ao registro (ou em `base_counts_` na base de 1 bit), evitando uma segunda tabela de frequências. Trocas e promoções de mínimo movem o `Record` inteiro. Estouro de `uint64_t` encerra com diagnóstico em `stderr` e código `2`.
- **Limiares e remoção na tabela de clusters:** capacidade inicial `8`, dobra ao atingir ocupação `1/2`, redução pela metade quando a ocupação cai abaixo de `1/8` (piso `8`) e liberação total do vetor quando vazia (`swap` com vetor vazio). Remoção usa deslocamento para trás circular, evitando *tombstones*.
- **Semente de tabulação:** inicializada com `std::random_device` no executável; nos testes unitários e diferenciais, usam-se sementes fixas para reprodutibilidade.
- **Política defensiva de entrada:** linhas vazias, comandos desconhecidos, argumentos faltantes/excedentes, chaves negativas ou `> 4294967295` e erro de abertura/leitura de arquivo geram mensagem em `stderr` e término com código `2`, sem escrever em `stdout`. Linhas com `\r\n` têm `\r` removido antes do eco.

## Invariantes

1. Em nó interno vazio: `!minimum_.has_value()`, `maximum_ == 0`, `summary_ == nullptr` e `clusters_` sem armazenamento (`capacity() == 0`). Em nó unitário: `maximum_ == minimum_->key`, `summary_ == nullptr` e `clusters_` sem armazenamento.
2. Em nó interno com clusters: `minimum_` está estritamente abaixo de toda chave armazenada nos clusters (nunca duplicado dentro deles), sua frequência é positiva (`≥ 1`), e `maximum_` coincide com a maior chave nos clusters.
3. Na base de 1 bit (`bits_ == 1`): `minimum_`, `summary_` e `clusters_` não são usados; presença, extremos e multiplicidades vêm de `base_counts_`.
4. `summary_` existe se e somente se `clusters_.size() > 0`, guarda exatamente o mesmo conjunto de índices vivos da tabela (cada índice com frequência `1`) e todo cluster na tabela é não vazio. Estruturas esvaziadas são liberadas imediatamente.
5. Toda `ClusterTable` não vazia tem capacidade potência de dois `≥ 8`, `size_ <= capacity / 2` e, para `capacity > 8`, `size_ >= capacity / 8`. Consultas (`SUC`, `PRE`, `IMP`) são `const` e não alocam memória.

## Custos

Seja $n$ a quantidade de chaves **distintas** presentes, $m$ o total de **ocorrências** e $w = 32$ a largura da chave ($U = 2^{32}$). A demonstração detalhada está em [`../../ANALISE.md`](../../ANALISE.md).

- **Uma descida recursiva substancial por nível (`INC`, `REM`, `SUC`, `PRE`):**
  - Em `INC`, se o cluster destino já existe, atualiza apenas esse filho; se não existe, cria um nó unitário em `O(1)` fora da tabela e recorre apenas em `summary_`.
  - Em `REM`, se o filho permanece não vazio, `summary_` não é tocado; se o filho esvazia, ele tinha apenas uma chave distinta (ou era base de 1 bit), logo sua remoção interna terminou em `O(1)` antes de recorrer em `summary_`.
  - Em `SUC` e `PRE`, os extremos locais (`min_key()`, `max_key()`) decidem antes entre descer no cluster atual ou consultar `summary_`.
- **Sondagem esperada e amortização:** com ocupação limitada a `≤ 1/2`, *simple tabulation hashing* compartilhado garante `O(1)` esperado na sondagem linear (Pătrașcu e Thorup, § 5; linearidade da esperança dispensa independência entre níveis). Como o crescimento ocorre em `1/2` e a redução apenas abaixo de `1/8` (deixando a ocupação em `≈ 1/4` após reconstrução), há `Ω(c)` atualizações entre reconstruções consecutivas, amortizando `rehash` em `O(1)` esperado por atualização.
- **Tempo de `INC`, `REM`, `SUC` e `PRE`:** a recorrência em bits é $T(b) \le T(\lceil b/2 \rceil) + O(1)$ esperado amortizado, com profundidade máxima de 5 níveis internos ($32 \to 16 \to 8 \to 4 \to 2 \to 1$), dando **$O(\log w) = O(\log \log U)$ esperado amortizado**.
- **Espaço ($O(1 + n)$ incluindo resumos):** dando peso $k - 1$ a cada nó não vazio com $k$ chaves distintas locais e $t > 0$ filhos ($k_1, \dots, k_t$), vale $\sum k_i = k - 1$, $t \le k - 1$ e soma dos pesos dos descendentes (clusters + resumo) igual a $\sum(k_i - 1) + (t - 1) = k - 2 < k - 1$. Assim, em cada um dos 5 níveis com clusters, a soma de entradas é no máximo $n - 1$: $\text{table\_entries} \le 5(n - 1)$, $\text{table\_capacity} \le 8 \cdot \text{table\_entries} \le 40(n - 1)$ e $\text{nodes} = 1 + \text{table\_entries} + \text{direct\_summaries} \le 1 + 10(n - 1)$. Somando a tabela fixa de tabulação (`4 × 256` palavras de 64 bits) e a raiz vazia, o espaço estacionário é **$O(1 + n)$** (com pico transitório proporcional ao tamanho da tabela reconstruída durante `rehash`, ainda em $O(1 + n)$). Multiplicidades não criam nós nem slots.
- **Impressão (`IMP`):** percorre em ordem cada nó e entrada materializados uma única vez e emite cada chave `count` vezes em fluxo diretamente no `stdout`, sem buffer proporcional a $m$, em **$O(1 + n + m)$ esperado**.

## Testes

```sh
make test               # 8 testes oficiais byte a byte, CLI, unitários, diferencial e invariantes
make test-invariants    # invariantes estruturais, universo de 3 bits, ciclos de espaço e sementes
make test-sanitizers    # ASan (+ LeakSanitizer no Linux) e UBSan em test_invariants, test_veb e teste01..08
```

- `test_cli.sh` executa os oito pares oficiais (`teste01`–`teste08`) via `make run INPUT=...`, compara byte a byte com `cmp -s` / `diff -u`, exercita casos de fronteira (`0`, `4294967295`, vazio, unitário, silêncio de `INC`/`REM`, caminho com espaços, CRLF e entradas inválidas) e roda sequências diferenciais com sementes fixas.
- `test_veb.cpp` valida colisões, deslocamento para trás circular, *doubling/halving*, liberação, promoção de mínimo com duplicatas, estouro de contador e regressão diferencial contra `MultisetOracle` (`std::map`).
- `test_invariants.cpp` verifica todos os invariantes recursivamente em todos os 256 subconjuntos do universo de 3 bits, trocas/promoções de mínimo em 32 bits, multiplicidades (`n = 100`, `m = 100` vs. `50.000`), `IMP` em fluxo (`m = 100.000`), consultas sem alocação, ciclos de 1000 clusters e 1000 resíduos até esvaziar, independência sob 5 sementes de tabulação e autotestes negativos de retenção indevida.
- O oráculo existe apenas nos binários de teste (`test_veb` e `test_invariants`) e não participa do executável `programa`. Nenhum alvo do `Makefile` depende de Python.
