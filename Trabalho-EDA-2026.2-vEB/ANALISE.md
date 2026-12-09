# Análise de Invariantes, Espaço Linear e Custos — van Emde Boas (Graduação)

Este documento registra a análise estrutural e assintótica da implementação em [`trabalhos/graduacao/`](trabalhos/graduacao/), considerando a política real de alocação, redimensionamento e multiplicidades adotada no trabalho para chaves sem sinal de $w = 32$ bits ($U = 2^{32}$).

Notação:
- $n$: número de chaves **distintas** atualmente presentes na estrutura;
- $m$: número total de **ocorrências** (soma das frequências das $n$ chaves distintas);
- $b$: largura em bits de um nó vEB ($1 \le b \le 32$), dividida em $l = \lfloor b/2 \rfloor$ bits baixos e $h = b - l = \lceil b/2 \rceil$ bits altos.

---

## 1. Invariantes estruturais

Os invariantes abaixo são preservados por todas as operações públicas (`insert`, `remove`, `successor`, `predecessor`, `for_each`) e verificados recursivamente em [`test_invariants.cpp`](trabalhos/graduacao/test_invariants.cpp):

1. **Mínimo externo e máximo em cache (nó interno, $b > 1$):**
   - Um nó vazio possui `minimum_ = std::nullopt`, `maximum_ = 0`, `summary_ = nullptr` e `clusters_` sem alocação (`size() == 0`, `capacity() == 0` e `slots_.capacity() == 0`).
   - Um nó unitário possui `minimum_ = Record{x, count}` com `count >= 1`, `maximum_ = x`, `summary_ = nullptr` e `clusters_` sem alocação.
   - Em um nó com duas ou mais chaves distintas, `minimum_` fica **fora dos clusters**, toda chave $y > \text{minimum}\_\text{->key}$ reside no cluster de índice $y \gg l$ com resíduo $y \bmod 2^l$, e `maximum_` é uma cópia em cache da maior chave (que também reside no cluster de maior índice).
2. **Base de 1 bit ($b = 1$):**
   - Não usa `minimum_`, `summary_` nem `clusters_`. Presença e multiplicidade de `0` e `1` são armazenadas diretamente em `base_counts_[2]`, de onde `empty()`, `min_record()`, `min_key()` e `max_key()` derivam em $O(1)$.
3. **Bijeção entre resumo e tabela de clusters:**
   - Um nó interno possui `summary_ != nullptr` se e somente se `clusters_.size() > 0`.
   - O conjunto de índices armazenados em `summary_` (sempre com frequência `1`) coincide exatamente com o conjunto de chaves ocupadas em `clusters_`. Todo filho apontado por `clusters_` é não vazio e tem largura $l$; `summary_` é não vazio e tem largura $h$.
   - Quando um cluster esvazia, sua entrada é removida de `clusters_` e seu índice é removido de `summary_`. Quando `summary_` esvazia, é liberado imediatamente (`summary_.reset()`).
4. **Tabela de dispersão (`ClusterTable`) e tabulação compartilhada:**
   - Todos os nós (raiz, clusters e resumos) compartilham por referência a mesma instância de `SimpleTabulation` (`4 × 256` palavras aleatórias de 64 bits).
   - A capacidade $c$ é `0` quando `size_ == 0`, ou uma potência de dois $c \ge 8$ quando `size_ > 0`, sempre com `slots_.capacity() == slots_.size()`.
   - Fator de carga: `size_ <= c / 2` sempre; acima do piso ($c > 8$), `size_ >= c / 8`.
   - Remoção usa deslocamento para trás circular sem *tombstones*, mantendo intactas todas as sequências de sondagem linear.
5. **Consultas puras:**
   - `successor`, `predecessor` e `for_each` são métodos `const` que usam apenas `ClusterTable::find`, jamais alocando nós, resumos ou slots.

---

## 2. Tempo esperado amortizado: $O(\log w)$

### 2.1 Uma única descida recursiva substancial por nível

Cada operação em um nó de largura $b > 1$ executa no máximo **uma** chamada recursiva que continua descendo a árvore:

- **`INC x` (`insert`):**
  - Se o nó é vazio ou `x == minimum_->key`, termina em $O(1)$.
  - Caso contrário, após eventual troca com `minimum_` (movendo o `Record` inteiro com sua frequência), consulta `clusters_.find(index)`:
    - se o cluster destino **já existe**, desce apenas nele (`cluster->insert(routed)`) sem alterar `summary_`;
    - se o cluster destino **não existe**, cria um nó unitário com `routed` em $O(1)$ fora da tabela (nó unitário não cria filhos nem resumo), reserva capacidade na tabela, insere `index` em `summary_` (única descida recursiva) e registra o filho na tabela.
- **`REM x` (`remove`):**
  - Se o nó é vazio, `x < min`, `x > max`, ou `clusters_.find(index) == nullptr`, termina em $O(1)$ esperado.
  - Se `x == minimum_->key` (ou na base de 1 bit) e `count > 1`, apenas decrementa a frequência no nó atual em $O(1)$ sem tocar clusters nem `summary_`.
  - Para `x > minimum_->key` (inclusive quando a chave nos clusters possui `count > 1`), desce recursivamente apenas em `cluster` sem tocar `summary_` enquanto `cluster` permanecer não vazio; o decremento ocorre ao alcançar o nó que armazena a chave como `minimum_` ou na base de 1 bit.
  - Na remoção estrutural da última ocorrência:
    - se o filho atualizado (`first_cluster` na promoção do mínimo, ou `cluster` para $x > \text{min}$) **permanece não vazio**, `summary_` não é tocado — única descida no filho;
    - se o filho **fica vazio**, ele possuía apenas uma chave distinta (ou era base de 1 bit), logo sua remoção interna terminou em $O(1)$ sem recursão adicional; somente nesse caso ocorre a chamada recursiva `summary_->remove(index, RemoveMode::All)` — única descida no resumo.
  - A atualização de `maximum_` usa `summary_->max_key()` e `cluster->max_key()` em $O(1)$ esperado (um acesso à tabela).
- **`SUC x` e `PRE x` (`successor` / `predecessor`):**
  - Fronteiras (`vazio`, `x >= max`, `x < min` em `SUC`; `vazio`, `x <= min`, `x > max` em `PRE`) e base de 1 bit resolvem em $O(1)$.
  - Nos demais casos, um único acesso `clusters_.find(index)` e a comparação com `cluster->max_key()` (ou `cluster->min_key()`) decidem **antes** entre descer no cluster atual ou consultar `summary_` e recompor com `min_key()`/`max_key()` do cluster vizinho em $O(1)$ esperado.

### 2.2 Separação entre sondagem esperada e amortização da reconstrução

O custo local por nível em `ClusterTable` decompõe-se em dois argumentos distintos:

1. **Sondagem linear esperada com *simple tabulation hashing*:**
   - Com fator de carga estritamente limitado por $\alpha \le 1/2$ (há sempre ao menos metade dos slots livres), o teorema de Pătrașcu e Thorup (*The Power of Simple Tabulation Hashing*, § 5) garante que o comprimento esperado da sequência de sondagem linear sob tabulação simples de 4 bytes é $O(1)$ por busca, inserção (sem reconstrução) ou remoção por deslocamento para trás.
   - Compartilhar a mesma instância `SimpleTabulation` entre todas as tabelas da árvore não invalida o limite esperado por operação: para qualquer sequência de entradas fixada independentemente das tabelas aleatórias, a linearidade da esperança permite somar os tempos esperados dos acessos realizados em níveis distintos sem exigir independência entre eles.
2. **Amortização de *table doubling* e *table halving*:**
   - A capacidade começa em $8$ na primeira entrada. A tabela **dobra** ($c \to 2c$) antes de uma inserção com `size_ == c / 2` (ocupação resultante $1/4$) e **reduz pela metade** ($c \to c / 2$) após uma remoção com $c > 8$ e `size_ < c / 8` (ocupação resultante próxima de $1/4$). Ao atingir `size_ == 0`, o vetor é liberado via `swap` com vetor vazio.
   - Como os limiares de crescimento ($1/2$) e redução ($< 1/8$) são separados por pelo menos $\Omega(c_{\text{nova}})$ inserções ou remoções a partir do estado pós-reconstrução ($\approx 1/4$), o custo esperado $O(c_{\text{nova}})$ de reinserir as entradas vivas em `rehash` amortiza-se em $O(1)$ esperado por atualização da tabela, sem risco de oscilações em atualizações consecutivas.

### 2.3 Recorrência

Combinando a descida única por nível com o custo local $O(1)$ esperado amortizado:

$$T(b) \le T(\lceil b/2 \rceil) + O(1), \qquad T(1) = O(1)$$

Para palavras de largura $w = 32$ bits ($U = 2^{32}$), a profundidade máxima de recursão é $5$ ($32 \to 16 \to 8 \to 4 \to 2 \to 1$), resultando em **$O(\log w) = O(\log \log U)$ esperado amortizado** para `INC`, `REM`, `SUC` e `PRE`.

---

## 3. Espaço linear: $O(1 + n)$ incluindo resumos

Seja $n$ o número de chaves distintas presentes na raiz ($b = 32$).

- **Caso $n = 0$:** apenas o nó raiz vazio e a tabela global de tabulação (`4 × 256` valores `uint64_t` = `8 KiB`) existem, em espaço fixo $O(1)$.
- **Caso $n \ge 1$:** atribua a cada nó não vazio $v$ (seja nó de dados ou nó de resumo) com $k \ge 1$ chaves distintas locais o peso $W(v) = k - 1$.
  - Se $v$ é folha ($b = 1$) ou unitário ($k = 1$), não possui clusters nem resumo.
  - Se $v$ possui $t > 0$ clusters com quantidades locais de chaves distintas $k_1, \dots, k_t \ge 1$:
    - como `minimum_` está fora dos clusters, $\sum_{i=1}^{t} k_i = k - 1$;
    - como cada cluster é não vazio, $t \le \sum_{i=1}^{t} k_i = k - 1 = W(v)$;
    - o resumo de $v$ guarda exatamente os $t$ índices distintos dos clusters ocupados, tendo peso $t - 1$.
    - Portanto, a soma dos pesos de todos os filhos imediatos de $v$ (os $t$ clusters mais o resumo) é:
      $$\sum_{i=1}^{t} (k_i - 1) + (t - 1) = (k - 1 - t) + (t - 1) = k - 2 < W(v).$$
  - Por indução na profundidade $d \ge 0$ (raiz em $d = 0$; filhos e resumo de um nó em $d$ ficam em $d + 1$), a soma dos pesos de todos os nós na profundidade $d$ é no máximo $n - 1$. Como cada nó $v$ contribui com $t(v) \le W(v)$ entradas em sua tabela de clusters, a soma de entradas em toda profundidade $d$ satisfaz:
    $$\sum_{v \text{ em prof. } d} \text{size}(v) \le n - 1.$$
  - Para $w = 32$, existem exatamente **cinco** profundidades capazes de ter clusters ($b \in \{32, 16, 8, 4, 2\}$, pois $b = 1$ é caso base sem tabela). Logo:
    1. **Total de entradas nas tabelas:** $\text{table\_entries} \le 5(n - 1)$.
    2. **Capacidade total das tabelas:** toda tabela vazia tem $c = 0$ (liberada por `swap`), e toda tabela não vazia tem `size >= 1` e respeita $c \le 8 \cdot \text{size}$ (inclusive no piso $c = 8$, pois $8 \le 8 \cdot 1$). Além disso, `rehash` e o esvaziamento mantêm `slots_.capacity() == slots_.size()`. Assim:
       $$\text{table\_capacity} = \text{vector\_capacity} \le 8 \cdot \text{table\_entries} \le 40(n - 1).$$
    3. **Total de nós alocados (dados + resumos):** todo nó além da raiz é unicamente ou o filho de uma entrada de tabela (exatamente `table_entries` nós — incluindo eventuais subclusters internos de um resumo) ou uma raiz direta apontada por `summary_` de algum nó com ao menos uma entrada na tabela (`direct_summaries <= table_entries`). Logo vale a identidade exata:
       $$\text{nodes} = 1 + \text{table\_entries} + \text{direct\_summaries} \le 1 + 2 \cdot \text{table\_entries} \le 1 + 10(n - 1).$$
    4. **Multiplicidades:** cada ocorrência extra incrementa um contador `uint64_t` existente no registro canônico, sem alocar nós ou slots adicionais.
    5. **Custo fixo global e pico transitório:** somando a tabulação compartilhada ($O(1)$) e o nó raiz, o espaço estacionário é **$O(1 + n)$**. Durante uma chamada a `rehash`, o novo vetor de capacidade $c_{\text{nova}}$ coexiste brevemente com o vetor antigo de capacidade $c_{\text{antiga}} = \Theta(c_{\text{nova}})$, acrescentando espaço transitório proporcional às entradas da tabela reconstruída, ainda dentro de $O(1 + n)$.

---

## 4. Impressão (`IMP`): $O(1 + n + m)$ esperado em fluxo

Em [`van_emde_boas.cpp`](trabalhos/graduacao/van_emde_boas.cpp), `for_each` chama `for_each_record`, que:
1. na base ($b = 1$), visita `0` e `1` com contagem positiva;
2. em nós internos, visita `minimum_` e, se `summary_` existe, percorre os índices de `summary_` em ordem crescente buscando cada filho em `clusters_.find(index)` ($O(1)$ esperado) e recompondo `(index << low_bits) | low`;
3. para cada `Record{key, count}` emitido na raiz, imprime `key` exatamente `count` vezes diretamente em `std::cout` via callback, **sem materializar vetor ou buffer proporcional a $m$** (pilha de recursão de profundidade fixa $\le 5$).

Cada nó e cada entrada materializada (inclusive nos resumos) são visitados uma única vez por `IMP`. Como há $O(1 + n)$ nós e entradas para $w = 32$ e cada ocorrência emitida custa $O(1)$, o custo total de `IMP` é **$O(1 + n + m)$ esperado** com memória auxiliar $O(1)$ para $w = 32$.

---

## 5. Verificação automatizada

Os invariantes e os limites exatos acima (`entries_per_depth[d] <= n - 1`, `nodes == 1 + table_entries + direct_summaries`, `direct_summaries <= table_entries`, `table_entries <= 5 * (n - 1)`, `table_capacity <= 8 * table_entries`, `nodes <= 1 + 2 * table_entries`, `vector_capacity == table_capacity`, retorno a `nodes == 1, table_capacity == 0` ao esvaziar, invariância sob multiplicidades e consultas, trocas/promoções de mínimo em 32 bits, universo exaustivo de 3 bits, independência de semente da tabulação e autotestes negativos de retenção indevida) são executados por:

```sh
cd Trabalho-EDA-2026.2-vEB/trabalhos/graduacao
make test-invariants
# toda a suíte (funcional + unitária + diferencial + invariantes):
make test
# validação de memória em Linux/macOS com AddressSanitizer (+ LeakSanitizer no Linux) e UBSan:
make test-sanitizers
```
