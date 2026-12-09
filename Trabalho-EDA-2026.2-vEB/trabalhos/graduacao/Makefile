CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
INPUT ?= entrada.in
export INPUT

# Suprime os avisos de diretório nas chamadas ao Make que herdam MAKEFLAGS.
MAKEFLAGS += --no-print-directory

.PHONY: build run test test-invariants test-sanitizers clean

build: programa
	@:

programa: main.cpp van_emde_boas.cpp van_emde_boas.hpp cluster_table.hpp
	@$(CXX) -std=c++17 $(CPPFLAGS) $(CXXFLAGS) main.cpp van_emde_boas.cpp $(LDFLAGS) $(LDLIBS) -o $@

run: build
	@./programa "$$INPUT"

test_veb: test_veb.cpp van_emde_boas.cpp van_emde_boas.hpp cluster_table.hpp
	@$(CXX) -std=c++17 $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG test_veb.cpp van_emde_boas.cpp $(LDFLAGS) $(LDLIBS) -o $@

test_invariants: test_invariants.cpp van_emde_boas.cpp van_emde_boas.hpp cluster_table.hpp
	@$(CXX) -std=c++17 $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG test_invariants.cpp van_emde_boas.cpp $(LDFLAGS) $(LDLIBS) -o $@

test-invariants: test_invariants
	@./test_invariants

test: build test_veb test_invariants
	@sh test_cli.sh
	@./test_veb
	@./test_invariants

test-sanitizers: main.cpp van_emde_boas.cpp van_emde_boas.hpp cluster_table.hpp test_veb.cpp test_invariants.cpp
	@set -eu; \
	san_dir=$$(mktemp -d ./.test-san.XXXXXX); \
	trap 'rm -rf "$$san_dir"' 0; \
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wpedantic -UNDEBUG test_invariants.cpp van_emde_boas.cpp -o "$$san_dir/test_invariants"; \
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wpedantic -UNDEBUG test_veb.cpp van_emde_boas.cpp -o "$$san_dir/test_veb"; \
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wpedantic -UNDEBUG main.cpp van_emde_boas.cpp -o "$$san_dir/programa"; \
	"$$san_dir/test_invariants"; \
	"$$san_dir/test_veb"; \
	for caso in teste01 teste02 teste03 teste04 teste05 teste06 teste07 teste08; do \
		"$$san_dir/programa" "../../testes/$$caso.in" > "$$san_dir/obtido"; \
		cmp -s "../../testes/$$caso.out" "$$san_dir/obtido"; \
	done; \
	printf 'Sanitizers (ASan/UBSan) verificados\n'

clean:
	@rm -f programa test_veb test_invariants
