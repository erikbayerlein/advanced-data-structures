#!/bin/sh
set -eu

cd "$(dirname "$0")"
test_dir=$(mktemp -d ./.test-programa.XXXXXX)
trap 'rm -rf "$test_dir"' 0

check_output() {
    case_name=$1
    input_file=$2
    expected_file=$3
    if ! make --no-print-directory run INPUT="$input_file" > "$test_dir/obtido" 2> "$test_dir/erro"; then
        printf 'Falha na execução do caso: %s\n' "$case_name" >&2
        cat "$test_dir/erro" >&2
        return 1
    fi
    if [ -s "$test_dir/erro" ]; then
        printf 'Saída inesperada em stderr no caso: %s\n' "$case_name" >&2
        cat "$test_dir/erro" >&2
        return 1
    fi
    if ! cmp -s "$expected_file" "$test_dir/obtido"; then
        printf 'Divergência byte a byte no caso: %s\n' "$case_name" >&2
        diff -u "$expected_file" "$test_dir/obtido" >&2 || true
        return 1
    fi
}

check_error() {
    if ./programa "$1" > "$test_dir/obtido" 2> "$test_dir/erro"; then
        printf 'A entrada %s deveria falhar\n' "$1" >&2
        return 1
    fi
    test ! -s "$test_dir/obtido"
    grep -F "$2" "$test_dir/erro" > /dev/null
}

# 1. Os oito pares oficiais byte a byte (arquivos originais permanecem intactos).
for case_name in teste01 teste02 teste03 teste04 teste05 teste06 teste07 teste08; do
    check_output "$case_name" "../../testes/$case_name.in" "../../testes/$case_name.out"
done

# 2. Contrato de linha de comando, espaços no caminho, CRLF, eco e erros de parser.
printf 'IMP\r\nIMP\r\n' > "$test_dir/entrada vazia.in"
printf 'IMP\n\nIMP\n\n' > "$test_dir/esperado"
check_output "entrada-vazia-crlf-espacos" "$test_dir/entrada vazia.in" "$test_dir/esperado"

printf '  IMP \t\n' > "$test_dir/eco.in"
printf '  IMP \t\n\n' > "$test_dir/esperado"
check_output "eco-imp" "$test_dir/eco.in" "$test_dir/esperado"

: > "$test_dir/vazio.in"
check_output "arquivo-vazio" "$test_dir/vazio.in" "$test_dir/vazio.in"
check_error "$test_dir/ausente.in" 'abrir o arquivo de entrada'

for command in \
    'INC -1' 'INC 4294967296' 'INC 20x' 'INC 1 2' 'INC' \
    'REM -1' 'REM 4294967296' 'REM' 'REM 1 2' \
    'SUC -1' 'SUC 4294967296' 'SUC' 'SUC 1 2' \
    'PRE -1' 'PRE 4294967296' 'PRE' 'PRE 1 2' \
    'IMP 1' 'XYZ 0' ''; do
    printf '%s\n' "$command" > "$test_dir/invalido.in"
    check_error "$test_dir/invalido.in" 'comando inválido'
done

# 3. Silêncio absoluto de INC e REM (presentes e ausentes).
printf 'REM 0\nINC 10\nINC 10\nREM 99\nREM 10\nREM 10\nREM 10\n' > "$test_dir/silencioso.in"
: > "$test_dir/esperado"
check_output "silencio-inc-rem" "$test_dir/silencioso.in" "$test_dir/esperado"

# 4. Vazio, unitário e limites de 32 bits (0 e 4294967295).
printf 'IMP\nSUC 0\nPRE 4294967295\nSUC 4294967295\nPRE 0\n \tPRE 1 \n' > "$test_dir/consultas-vazias.in"
printf 'IMP\n\nSUC 0\ninf\nPRE 4294967295\n-inf\nSUC 4294967295\ninf\nPRE 0\n-inf\n \tPRE 1 \n-inf\n' > "$test_dir/esperado"
check_output "consultas-vazias" "$test_dir/consultas-vazias.in" "$test_dir/esperado"

printf 'INC 0\nPRE 0\nSUC 0\nPRE 1\nREM 0\nIMP\nINC 4294967295\nPRE 4294967295\nSUC 4294967295\nSUC 4294967294\nREM 4294967295\nIMP\n' > "$test_dir/unitario-extremos.in"
printf 'PRE 0\n-inf\nSUC 0\ninf\nPRE 1\n0\nIMP\n\nPRE 4294967295\n-inf\nSUC 4294967295\ninf\nSUC 4294967294\n4294967295\nIMP\n\n' > "$test_dir/esperado"
check_output "unitario-extremos" "$test_dir/unitario-extremos.in" "$test_dir/esperado"

# 5. Inserção decrescente, duplicatas em extremos e promoção de mínimo repetido.
printf 'INC 4294967295\nINC 2147483648\nINC 65536\nINC 65535\nINC 3\nINC 2\nINC 1\nINC 0\nIMP' > "$test_dir/decrescente.in"
printf 'IMP\n0, 1, 2, 3, 65535, 65536, 2147483648, 4294967295\n' > "$test_dir/esperado"
check_output "decrescente-caminho-absoluto" "$PWD/$test_dir/decrescente.in" "$test_dir/esperado"

printf 'INC 9\nINC 9\nINC 1\nREM 1\nIMP\nREM 9\nIMP\nREM 9\nIMP\n' > "$test_dir/promocao-duplicata.in"
printf 'IMP\n9, 9\nIMP\n9\nIMP\n\n' > "$test_dir/esperado"
check_output "promocao-duplicata" "$test_dir/promocao-duplicata.in" "$test_dir/esperado"

printf 'INC 4294967295\nINC 0\nINC 4294967295\nINC 65536\nINC 65535\nINC 0\nIMP\nREM 0\nREM 4294967295\nIMP\nREM 0\nREM 4294967295\nIMP\n' > "$test_dir/extremos-repetidos.in"
printf 'IMP\n0, 0, 65535, 65536, 4294967295, 4294967295\nIMP\n0, 65535, 65536, 4294967295\nIMP\n65535, 65536\n' > "$test_dir/esperado"
check_output "extremos-repetidos" "$test_dir/extremos-repetidos.in" "$test_dir/esperado"

# 6. Vizinhos dentro e entre clusters, remoção do último filho e caminho com espaços.
printf 'INC 0\nINC 65534\nINC 65535\nINC 65536\nINC 65536\nINC 65538\nINC 131072\nINC 4294967295\n' > "$test_dir/caso com espacos.in"
printf 'SUC 65534\nSUC 65535\nSUC 65536\nSUC 65537\nSUC 65538\nSUC 4294967295\n' >> "$test_dir/caso com espacos.in"
printf 'PRE 0\nPRE 1\nPRE 65536\nPRE 65537\nPRE 65538\nPRE 4294967295\n' >> "$test_dir/caso com espacos.in"
printf 'REM 65536\nPRE 65537\nREM 65536\nPRE 65537\nSUC 65535\nREM 4294967295\nSUC 131072\nPRE 4294967295\nIMP\n' >> "$test_dir/caso com espacos.in"
printf 'SUC 65534\n65535\nSUC 65535\n65536\nSUC 65536\n65538\nSUC 65537\n65538\nSUC 65538\n131072\nSUC 4294967295\ninf\n' > "$test_dir/esperado"
printf 'PRE 0\n-inf\nPRE 1\n0\nPRE 65536\n65535\nPRE 65537\n65536\nPRE 65538\n65536\nPRE 4294967295\n131072\n' >> "$test_dir/esperado"
printf 'PRE 65537\n65536\nPRE 65537\n65535\nSUC 65535\n65538\nSUC 131072\ninf\nPRE 4294967295\n131072\nIMP\n0, 65534, 65535, 65538, 131072\n' >> "$test_dir/esperado"
check_output "fronteiras-clusters-espacos" "$test_dir/caso com espacos.in" "$test_dir/esperado"

# 7. Regressão diferencial ponta a ponta com sementes fixas e oráculo de multiconjunto.
for seed in 101 202 303; do
    ./test_veb --generate-cli "$seed" 600 "$test_dir/diff-$seed.in" "$test_dir/diff-$seed.out"
    check_output "diferencial-seed-$seed" "$test_dir/diff-$seed.in" "$test_dir/diff-$seed.out"
done

printf 'Interface de linha de comando e regressão completa verificadas\n'
