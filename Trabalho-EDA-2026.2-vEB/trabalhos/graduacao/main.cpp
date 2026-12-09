#include <charconv>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

#include "van_emde_boas.hpp"

enum class Operation { Include, Remove, Successor, Predecessor, Print };

struct Command {
  Operation operation;
  std::uint32_t key = 0;
};

bool parse_uint32(const std::string &text, std::uint32_t &value) {
  const char *begin = text.data();
  const char *end = begin + text.size();
  const auto result = std::from_chars(begin, end, value, 10);
  return result.ec == std::errc{} && result.ptr == end;
}

bool parse_command(const std::string &line, Command &command) {
  std::istringstream input(line);
  std::string name;
  std::string number;
  std::string extra;
  if (!(input >> name)) {
    return false;
  }

  if (name == "IMP") {
    if (input >> extra) {
      return false;
    }
    command.operation = Operation::Print;
    return true;
  }

  if (name == "INC") {
    command.operation = Operation::Include;
  } else if (name == "REM") {
    command.operation = Operation::Remove;
  } else if (name == "SUC") {
    command.operation = Operation::Successor;
  } else if (name == "PRE") {
    command.operation = Operation::Predecessor;
  } else {
    return false;
  }

  if (!(input >> number) || (input >> extra)) {
    return false;
  }
  return parse_uint32(number, command.key);
}

void print_neighbor(const std::string &line,
                    std::optional<std::uint32_t> neighbor,
                    const char *absent) {
  std::cout << line << '\n';
  if (neighbor.has_value()) {
    std::cout << *neighbor << '\n';
  } else {
    std::cout << absent << '\n';
  }
}

int main(int argc, char *argv[]) {
  if (argc != 2 || argv[1][0] == '\0') {
    std::cerr << "informe o caminho do arquivo de entrada\n";
    return 2;
  }

  std::ifstream input(argv[1]);
  if (!input) {
    std::cerr << "não foi possível abrir o arquivo de entrada " << argv[1]
              << '\n';
    return 2;
  }

  const SimpleTabulation hash(std::random_device{}());
  VanEmdeBoas tree(hash);
  std::string line;
  std::size_t line_number = 0;
  while (std::getline(input, line)) {
    ++line_number;
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }

    Command command{};
    if (!parse_command(line, command)) {
      std::cerr << "comando inválido na linha " << line_number << '\n';
      return 2;
    }

    switch (command.operation) {
      case Operation::Print: {
        std::cout << line << '\n';
        bool first = true;
        tree.for_each([&](std::uint32_t key) {
          if (!first) {
            std::cout << ", ";
          }
          std::cout << key;
          first = false;
        });
        std::cout << '\n';
        break;
      }
      case Operation::Include:
        try {
          tree.insert(command.key);
        } catch (const std::overflow_error &error) {
          std::cerr << error.what() << " na linha " << line_number << '\n';
          return 2;
        }
        break;
      case Operation::Successor:
        print_neighbor(line, tree.successor(command.key), "inf");
        break;
      case Operation::Predecessor:
        print_neighbor(line, tree.predecessor(command.key), "-inf");
        break;
      case Operation::Remove:
        tree.remove(command.key);
        break;
    }
  }

  if (input.bad() || !input.eof()) {
    std::cerr << "erro durante a leitura do arquivo de entrada\n";
    return 2;
  }
  return 0;
}
