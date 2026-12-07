#!/bin/sh
set -eu

cd "$(dirname "$0")"
test_dir=$(mktemp -d ./.test-programa.XXXXXX)
trap 'rm -rf "$test_dir"' 0

check_output() {
    if ! make --no-print-directory run INPUT="$1" > "$test_dir/obtido" 2> "$test_dir/erro"; then
        cat "$test_dir/erro" >&2
        return 1
    fi
    diff -u "$2" "$test_dir/obtido"
    test ! -s "$test_dir/erro"
}

check_error() {
    if ./programa "$1" > "$test_dir/obtido" 2> "$test_dir/erro"; then
        printf 'A entrada %s deveria falhar\n' "$1" >&2
        return 1
    fi
    test ! -s "$test_dir/obtido"
    grep -F "$2" "$test_dir/erro" > /dev/null
}

printf 'IMP\r\nIMP\r\n' > "$test_dir/entrada vazia.in"
printf 'IMP\n\nIMP\n\n' > "$test_dir/esperado"
check_output "$test_dir/entrada vazia.in" "$test_dir/esperado"

printf '  IMP \t\n' > "$test_dir/eco.in"
printf '  IMP \t\n\n' > "$test_dir/esperado"
check_output "$test_dir/eco.in" "$test_dir/esperado"

: > "$test_dir/vazio.in"
check_output "$test_dir/vazio.in" "$test_dir/vazio.in"
check_error "$test_dir/ausente.in" 'abrir o arquivo de entrada'

for command in 'INC -1' 'INC 4294967296' 'INC 20x' 'INC 1 2' 'INC' 'IMP 1' 'XYZ 0' '' 'SUC -1' 'PRE 4294967296' 'SUC' 'PRE 1 2'; do
    printf '%s\n' "$command" > "$test_dir/invalido.in"
    check_error "$test_dir/invalido.in" 'comando inválido'
done

printf 'REM 0\n' > "$test_dir/indisponivel.in"
check_error "$test_dir/indisponivel.in" 'operação ainda indisponível'

for case_name in teste01 teste02 teste03; do
    check_output "../../testes/$case_name.in" "../../testes/$case_name.out"
done

printf 'INC 4294967295\nINC 2147483648\nINC 65536\nINC 65535\nINC 3\nINC 2\nINC 1\nINC 0\nIMP' > "$test_dir/decrescente.in"
printf 'IMP\n0, 1, 2, 3, 65535, 65536, 2147483648, 4294967295\n' > "$test_dir/esperado"
check_output "$PWD/$test_dir/decrescente.in" "$test_dir/esperado"

printf 'INC 9\nINC 9\nIMP\nINC 1\nINC 9\nIMP\n' > "$test_dir/multiplicidades.in"
printf 'IMP\n9, 9\nIMP\n1, 9, 9, 9\n' > "$test_dir/esperado"
check_output "$test_dir/multiplicidades.in" "$test_dir/esperado"

printf 'INC 4294967295\nINC 0\nINC 4294967295\nINC 65536\nINC 65535\nINC 0\nIMP\n' > "$test_dir/extremos-repetidos.in"
printf 'IMP\n0, 0, 65535, 65536, 4294967295, 4294967295\n' > "$test_dir/esperado"
check_output "$test_dir/extremos-repetidos.in" "$test_dir/esperado"

printf 'SUC 0\nPRE 4294967295\nSUC 4294967295\nPRE 0\n \tPRE 1 \n' > "$test_dir/consultas-vazias.in"
printf 'SUC 0\ninf\nPRE 4294967295\n-inf\nSUC 4294967295\ninf\nPRE 0\n-inf\n \tPRE 1 \n-inf\n' > "$test_dir/esperado"
check_output "$test_dir/consultas-vazias.in" "$test_dir/esperado"

printf 'INC 0\nINC 65534\nINC 65535\nINC 65536\nINC 65536\nINC 65538\nINC 131072\nINC 4294967295\n' > "$test_dir/sucessor.in"
printf 'SUC 65534\nSUC 65535\nSUC 65536\nSUC 65537\nSUC 65538\nSUC 4294967295\n' >> "$test_dir/sucessor.in"
printf 'SUC 65534\n65535\nSUC 65535\n65536\nSUC 65536\n65538\nSUC 65537\n65538\nSUC 65538\n131072\nSUC 4294967295\ninf\n' > "$test_dir/esperado"
check_output "$test_dir/sucessor.in" "$test_dir/esperado"

printf 'INC 0\nINC 65535\nINC 65536\nINC 65536\nINC 65538\nINC 4294967295\n' > "$test_dir/predecessor.in"
printf 'PRE 0\nPRE 1\nPRE 65536\nPRE 65537\nPRE 65538\nPRE 4294967295\n' >> "$test_dir/predecessor.in"
printf 'PRE 0\n-inf\nPRE 1\n0\nPRE 65536\n65535\nPRE 65537\n65536\nPRE 65538\n65536\nPRE 4294967295\n65538\n' > "$test_dir/esperado"
check_output "$test_dir/predecessor.in" "$test_dir/esperado"

printf 'Interface de linha de comando verificada\n'
