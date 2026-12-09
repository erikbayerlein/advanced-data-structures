# Repasse de implementação do trabalho de Graduação de van Emde Boas

**Estado em 09/12/2026.** Todas as etapas (`01` a `09`) foram concluídas e validadas em Linux. O executável lê `INPUT` e executa `INC`, `REM`, `SUC`, `PRE` e `IMP` para um multiconjunto de chaves de 32 bits, com suíte automatizada (`make test` e `make test-sanitizers`), documentação completa em [`trabalhos/graduacao/README.md`](trabalhos/graduacao/README.md) e pacote limpo de entrega em [`entrega/jema/`](entrega/jema/) (`entrega/jema.zip`).

- [GitHub Project advanced-data-structures](https://github.com/users/erikbayerlein/projects/6) e [repositório das issues](https://github.com/erikbayerlein/advanced-data-structures/issues)
- [Enunciado](TRABALHO.md), [regras de entrega](README.md) e [pares de teste oficiais](testes/)
- [Guia de estudo](../outputs/guia-estudo-trabalho-veb-graduacao.md) e [videoaula de Victor Campos](https://www.youtube.com/watch?v=q5QBydFU3GU)
- [Revisão do repositório do professor usada no planejamento](https://github.com/victoitor/Trabalho-EDA-2026.2-vEB/commit/2d018722c2acb8a372583c27a80424adbadd9cb9)

## O que já foi feito

1. Revisão do enunciado, do README, dos modelos da equipe, dos oito pares oficiais e das fontes de apoio. O guia registra a especificação dos comandos, os custos, as alternativas e as referências por seção.
2. Segunda revisão da aula de Victor Campos com legendas automáticas em português e quadros dos algoritmos. A representação proposta abaixo segue os campos, as transições e a decomposição do professor. As adaptações para multiplicidade e para a tabela específica do trabalho foram decididas com base no enunciado.
3. Conferência dos oito `.out` originais com um oráculo de multiconjunto. O oráculo reproduziu os arquivos byte a byte, inclusive linhas em branco, `inf` e `-inf`. A execução dos oito testes com a solução será feita na etapa 07.
4. Publicação das nove issues de [#11](https://github.com/erikbayerlein/advanced-data-structures/issues/11) a [#19](https://github.com/erikbayerlein/advanced-data-structures/issues/19) no quadro, ordenadas pelos prefixos `[vEB 01/09]` a `[vEB 09/09]` e com dependências nativas no GitHub. Cada issue tem critérios de aceite, exemplos de teste e referências acessíveis pelo GitHub.

A implementação está em [`trabalhos/graduacao/`](trabalhos/graduacao/). A pasta [`trabalhos/nome-equipe/`](trabalhos/nome-equipe/) contém o modelo de entrega do professor. Os números das issues pertencem ao repositório `erikbayerlein/advanced-data-structures`.

## Decisões para levar à implementação

| Tema | Escolha e motivo | Evidência |
| --- | --- | --- |
| Representação | Guarde apenas `min` fora dos clusters e use `max` como cópia da maior chave. Em cada nó, um resumo vEB guarda os índices de clusters ocupados. Use os bits altos para selecionar o cluster e os baixos como chave local. | [Aula, 30:40](https://www.youtube.com/watch?v=q5QBydFU3GU&t=1840s) |
| Transições dos filhos | Materialize filho, tabela de posições e resumo à medida que aparecem entradas. Na inclusão de um filho unitário, acrescente um índice ao resumo. Na remoção que o esvazia, retire o índice e libere as estruturas vazias. A primeira inclusão ou última remoção de um filho termina imediatamente fora da tabela, deixando no máximo uma descida que continua em cada nível. | [Inclusão, 1:01:20](https://www.youtube.com/watch?v=q5QBydFU3GU&t=3680s) · [Remoção, 1:09:00](https://www.youtube.com/watch?v=q5QBydFU3GU&t=4140s) · [Espaço, 1:39:40](https://www.youtube.com/watch?v=q5QBydFU3GU&t=5980s) |
| `SUC` e `PRE` | Use extremos locais para escolher uma descida, no cluster ou no resumo. `PRE` segue a lógica simétrica, com uma exceção da variante da aula: o próprio mínimo pode ser a resposta quando falta cluster anterior. Use um resultado opcional para preservar todo o domínio de chaves. | [Definição de vizinhos, 23:00](https://www.youtube.com/watch?v=q5QBydFU3GU&t=1380s) · [Sucessor, 53:40](https://www.youtube.com/watch?v=q5QBydFU3GU&t=3220s) |
| Duplicatas | Guarde a frequência no registro canônico da chave. Com isso, a troca ou promoção de mínimo descrita pelo professor move um registro inteiro. O `max` continua uma cópia da chave sem frequência própria, e os índices dos resumos são distintos. Essa adaptação preserva o desenho da aula e evita um segundo índice de dados. | [Aula, 1:01:20 e troca do mínimo](https://www.youtube.com/watch?v=q5QBydFU3GU&t=3680s) · [Enunciado, linhas 8–10](TRABALHO.md#L8) |
| Hash dos clusters | Implemente sondagem linear circular e tabulação simples com quatro conjuntos compartilhados de 256 palavras aleatórias. Use capacidade inicial 8, dobra quando a próxima inserção ultrapassaria `1/2`, metade abaixo de `1/8` e liberação quando vazia. Apague com deslocamento para trás para preservar as sequências de sondagem e evitar o acúmulo de marcas. A aula propõe uma tabela esparsa por nó, o enunciado fixa a família de hash e a sondagem, e os limiares e a técnica de remoção são escolhas locais. | [Aula, 1:39:40](https://www.youtube.com/watch?v=q5QBydFU3GU&t=5980s) · [Enunciado, linhas 12–28](TRABALHO.md#L12) |
| Base, tipos e propriedade | Use largura de 32 bits na raiz e dois contadores na base de 1 bit. Proposta inicial em C++17 com `std::uint32_t` para chaves, `std::uint64_t` para frequências, presença explícita e propriedade RAII dos nós. Resolva 0 e 1 diretamente no caso base. Detecte estouro do contador como política local. A largura da chave decorre do domínio, e C++17 segue o exemplo de compilação do README. | [Enunciado, linhas 1–10](TRABALHO.md#L1) · [README, exemplo de Makefile](README.md#L27) · [Notas MIT 6.046J, p. 6](resources/c02af0a02710642161276560ab21510d_MIT6_046JS12_lec15.pdf#page=6) |
| `IMP` e entrada | Para `IMP`, emita o mínimo seguido dos clusters na ordem de seus índices no resumo, repetindo conforme a frequência. A travessia usa a ordem já mantida pela vEB e funciona sem buffer proporcional às ocorrências. Preserve no eco o corpo da linha do comando. Para arquivo inválido, proposta de diagnóstico em `stderr` e código de erro, com `stdout` reservado para as respostas previstas. | [Enunciado, operações e formatação](TRABALHO.md#L30) · [Aula, resumo e clusters aos 30:40](https://www.youtube.com/watch?v=q5QBydFU3GU&t=1840s) |

A aula descreve a tabela esparsa com acesso constante com alta probabilidade na análise. Para a tabela exigida no trabalho, explique a garantia em termos de **custo esperado da sondagem** e **amortização** da reconstrução. A redução pela metade limita espaço em função das chaves **atuais**. `IMP` deve contabilizar também as ocorrências emitidas. [Enunciado, linhas 12–28](TRABALHO.md#L12) · [Pătrașcu e Thorup, § 5](https://people.csail.mit.edu/mip/papers/charhash/charhash.pdf#page=24)

## Etapas concluídas

### 01. [#11 — Preparar execução Linux, parser e `IMP` vazio](https://github.com/erikbayerlein/advanced-data-structures/issues/11)

**Feito.** O executável em `main.cpp` lê o arquivo indicado por `make run INPUT=...`, valida a chave decimal sem sinal e preserva o texto de `IMP`. O `Makefile` mantém o `stdout` reservado à saída do programa.

**Como verificar.** Execute `make test` em `trabalhos/graduacao/`. O teste de interface cobre caminho com espaços, CRLF, `IMP` vazio, eco do comando, falta de arquivo e entrada inválida.

### 02. [#12 — Implementar `INC` e `IMP` com a vEB esparsa](https://github.com/erikbayerlein/advanced-data-structures/issues/12)

**Feito.** `van_emde_boas.cpp` implementa o mínimo externo, o máximo em cache, o caso base e o percurso ordenado do resumo usado em `IMP`. `cluster_table.hpp` implementa tabulação compartilhada, tentativa linear circular e crescimento por dobra.

**Como verificar.** `make test` compara `teste01` e `teste02` byte a byte e exercita chaves-limite, inserção decrescente, colisões, volta circular, crescimento e nós unitários sem alocação de filhos. A suíte passou em macOS e em Alpine Linux com GNU Make e g++.

### 03. [#13 — Aplicar multiplicidades a `INC` e `IMP`](https://github.com/erikbayerlein/advanced-data-structures/issues/13)

**Feito.** Cada registro de dados guarda chave e frequência de 64 bits. Na troca do mínimo, o registro anterior desce inteiro ao cluster de destino. Na base de 1 bit, os dois contadores indicam presença e multiplicidade de `0` e `1`. O `max` continua sendo a cópia de uma chave, e o resumo recebe um único índice por cluster ocupado. `IMP` repete cada chave em fluxo, na ordem da vEB. Ultrapassar o limite de um contador produz diagnóstico em `stderr` e código de saída `2`.

**Como verificar.** `make test` compara `9, 9` antes da troca de mínimo e `1, 9, 9, 9` depois. A suíte também verifica duplicatas em `0` e `4294967295`, os dois contadores da base, o limite de `uint64_t` e as invariantes de alocação. Uma chave repetida 10 mil vezes permanece num nó sem filhos nem resumo. Repetir chaves com a tabela na metade da capacidade mantém seus quatro clusters e seus oito slots.

### 04. [#14 — Implementar sucessor estrito](https://github.com/erikbayerlein/advanced-data-structures/issues/14)

**Feito.** `van_emde_boas.cpp` implementa `successor` como método `const` retornando `std::optional<std::uint32_t>`, sem aritmética `N + 1` e sem materializar clusters ausentes (usando apenas `ClusterTable::find`). Na base de 1 bit consulta `base_counts_`; nos nós internos resolve vazio, `N >= max` e `N < min` em `O(1)` e desce no máximo uma vez por nível (no cluster atual ou no resumo, compondo com `min_key()`/`max_key()`). `main.cpp` ecoa a linha original e imprime o sucessor ou `inf` via `print_neighbor`.

**Como verificar.** `make test` compara `teste03` a `teste07` byte a byte, executa o cenário `fronteiras-clusters-espacos` (`{0, 65534, 65535, 65536, 65536, 65538, 131072, 4294967295}`, inclusive chave ausente `65537` e limite `4294967295`), consultas em árvore vazia, verificação de que consultas preservam o layout (`check_queries_keep_layout`) e comparação com o oráculo `MultisetOracle` (`std::map`) em larguras 1, 2, 3, 5, 8 e 32. `test_veb` também passou sob ASan e UBSan com `-Wall -Wextra -Wpedantic`.

### 05. [#15 — Implementar predecessor estrito](https://github.com/erikbayerlein/advanced-data-structures/issues/15)

**Feito.** `van_emde_boas.cpp` implementa `predecessor` como método `const` retornando `std::optional<std::uint32_t>`, sem subtrair `1` da chave e sem materializar filhos. Trata a base de 1 bit, vazio, `N <= min`, `N > max`, descida no cluster atual, salto ao cluster anterior via resumo e retorno do mínimo externo (`minimum_->key`) quando o resumo não possui índice anterior. `main.cpp` ecoa a linha original e imprime o predecessor ou `-inf`.

**Como verificar.** `make test` valida `teste08` integralmente byte a byte, exercita `fronteiras-clusters-espacos` (`{0, 65534, 65535, 65536, 65536, 65538, 131072, 4294967295}`), consulta acima do máximo sem `4294967295`, retorno explícito do mínimo externo (`check_external_minimum`), preservação de layout e o oráculo `MultisetOracle` (`std::map`).

### 06. [#16 — Implementar `REM`, liberação e redução de tabelas](https://github.com/erikbayerlein/advanced-data-structures/issues/16)

**Feito.** `cluster_table.hpp` implementa `erase` com deslocamento para trás circular, redução pela metade (*table halving*) quando a ocupação fica abaixo de `1/8` (piso `8`) e liberação integral do armazenamento via troca com vetor vazio quando `size_ == 0`. `van_emde_boas.cpp` implementa `remove` com decremento de multiplicidade, promoção integral do registro mínimo do primeiro cluster (`min_record`), atualização de `max` (com `max_key()` derivado de `base_counts_` na folha de 1 bit) e liberação de clusters e resumos vazios. `main.cpp` executa `REM` de forma silenciosa.

**Como verificar.** `make test` valida `teste04` a `teste08` byte a byte, promoção de mínimo repetido (`9, 9`, `9`, linha vazia), remoção ausente sem mutação, origens `6, 6, 7` e `6, 7, 6` em capacidade `8`, e ciclos de crescimento até `128`, redução até `8`, liberação para `0` e reinserção.

### 07. [#17 — Automatizar a regressão funcional](https://github.com/erikbayerlein/advanced-data-structures/issues/17)

**Feito.** `make test` executa em comando único `test_cli.sh` e `test_veb`: os oito pares oficiais (`teste01` a `teste08`) comparados byte a byte via `cmp -s` e `diff -u` com reporte do primeiro caso com falha, cenários próprios cobrindo os cinco comandos, limites `0` e `4294967295`, silêncio de `INC`/`REM` e caminhos com espaços, além de regressão diferencial com oráculo de multiconjunto (`std::map`, restrito a `test_veb`) reprodutível por semente em memória e ponta a ponta via `make run INPUT=...`.

**Como verificar.** Rode `make clean && make test` em macOS e em container Alpine Linux (`g++` + GNU Make), além de ASan/UBSan com `-Wall -Wextra -Wpedantic -Werror`. Os arquivos oficiais em `testes/` permanecem intactos e o binário `programa` não contém código do oráculo.

### 08. [#18 — Verificar invariantes e custos](https://github.com/erikbayerlein/advanced-data-structures/issues/18)

**Feito.** `test_invariants.cpp` implementa o verificador recursivo `validate_invariants` e os contadores `TreeStats` (acessando `ClusterTable` via `friend struct VanEmdeBoasTest;`), validando referência compartilhada de `SimpleTabulation`, mínimo estritamente externo, `max` em cache, base de 1 bit, bijeção `summary_ ↔ clusters_`, integridade da sondagem linear, fator de carga `1/8 <= load <= 1/2` (piso `8`), `slots_.capacity() == slots_.size()` e os limites exatos da prova de pesos (`entries_per_depth[d] <= n - 1`, `nodes == 1 + table_entries + direct_summaries`, `table_entries <= 5 * (n - 1)`, `table_capacity <= 8 * table_entries`, `nodes <= 1 + 2 * table_entries`). `ANALISE.md` documenta as provas de tempo (`O(log w)` esperado amortizado), espaço (`O(1 + n)` incluindo resumos) e `IMP` em fluxo (`O(1 + n + m)` esperado). `Makefile` expõe `make test-invariants` (integrado a `make test`) e `make test-sanitizers`.

**Como verificar.** Execute `make clean && make test` em macOS ou Alpine Linux e `make test-sanitizers` em macOS ou Debian Linux (`ASan` + `LeakSanitizer` + `UBSan`). A suíte exercita todos os `256` subconjuntos de 3 bits, trocas/promoções de mínimo em 32 bits, multiplicidade (`n = 100`, `m = 100` vs. `50.000`) e `IMP` em fluxo (`m = 100.000`), consultas sem alocação, ciclos de `1000` clusters e `1000` resíduos no mesmo cluster até esvaziar, independência sob `5` sementes de tabulação e autotestes negativos de retenção indevida.

### 09. [#19 — Documentar e verificar a entrega em Linux](https://github.com/erikbayerlein/advanced-data-structures/issues/19)

**Feito.** Criado [`trabalhos/graduacao/README.md`](trabalhos/graduacao/README.md) e o pacote limpo de entrega em [`entrega/jema/`](entrega/jema/) (`cluster_table.hpp`, `van_emde_boas.hpp`, `van_emde_boas.cpp`, `main.cpp` idênticos byte a byte aos fontes validados, `Makefile` enxuto com `build`/`run` e `README.md` autossuficiente no padrão JEMA) mais `entrega/jema.zip` gerado com `zip -r -X` (sem binários, `.DS_Store` ou `__MACOSX`). Documentados linguagem/versão (`C++17`), equipe de 3 integrantes da Graduação, todas as estruturas e funções com arquivos correspondentes, decisões locais defensivas, invariantes e custos.

**Como verificar.** Validado em checkout limpo em **Alpine Linux 3.20** (`GCC 13.2.1`, `GNU Make 4.4.1`) e **Debian Linux 12** (`GCC 12.2.0`, `GNU Make 4.3`): extração de `entrega/jema.zip`, `make build` silencioso, `make run INPUT=...` nos oito testes oficiais (caminhos relativos, com espaços, sem extensão e `make --no-print-directory -C ...`) comparados com `cmp -s` e `diff -u`, além de `make clean && make test` e `make test-sanitizers` (ASan + LeakSanitizer + UBSan) em `trabalhos/graduacao/`.

## O que falta fazer, em ordem

Nenhuma etapa pendente no plano de implementação (`01/09` a `09/09` concluídas).

## Como comparar os oito pares oficiais

A partir da raiz desta pasta do trabalho, execute o exemplo abaixo depois que as operações estiverem prontas e a pasta proposta `trabalhos/graduacao/` existir. Ajuste o primeiro caminho caso a equipe escolha outro nome.

```sh
(
    set -eu
    cd trabalhos/graduacao
    make build
    resultados=$(mktemp -d)
    trap 'rm -rf "$resultados"' EXIT
    for caso in ../../testes/teste*.in; do
        nome=$(basename "$caso" .in)
        make run INPUT="$caso" > "$resultados/$nome.out"
        diff -u "${caso%.in}.out" "$resultados/$nome.out"
        printf '%s OK\n' "$nome"
    done
)
```

A suíte da etapa 07 deve oferecer um comando equivalente. Durante a implementação, use os subconjuntos de testes indicados em cada issue. Com `diff -u`, uma execução sem diferenças emite somente as confirmações do laço acima.

## Pontos em aberto no enunciado

- O nome definitivo da pasta da equipe, prazo e canal de envio dependem de orientação do professor. O README local apresenta um modelo e lista os arquivos obrigatórios.
- O trabalho não fixa comportamento para comandos inválidos, linhas vazias, espaços adicionais ou multiplicidade além da largura escolhida para o contador. As decisões defensivas ficam fora dos requisitos de avaliação publicados.
- A comparação exata e as metas assintóticas estão documentadas. Pesos da nota e limites de tempo ou memória do ambiente de avaliação ainda não foram informados nesses documentos.

## Skills sugeridas para continuar

- `implement` para executar a primeira issue pendente e seguir as dependências.
- `diagnosing-bugs` para investigar divergência de saída ou violação de invariantes.
- `code-review` para revisar a solução final contra o enunciado e os testes.
