CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
INPUT ?= entrada.in

export INPUT

MAKEFLAGS += --no-print-directory

.PHONY: build run

build: programa
	@:

programa: main.cpp van_emde_boas.cpp van_emde_boas.hpp cluster_table.hpp
	@$(CXX) $(CXXFLAGS) main.cpp van_emde_boas.cpp -o $@

run: build
	@./programa "$$INPUT"
