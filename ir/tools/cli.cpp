// o2i-ir IR.json [width]: one UTF-8 line per text on stdin, its IPA per line on stdout.
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "o2i/ir.hpp"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: o2i-ir IR.json [width] < lines\n";
    return 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::cerr << "o2i-ir: cannot read " << argv[1] << "\n";
    return 2;
  }
  std::stringstream doc;
  doc << in.rdbuf();
  try {
    int width = argc > 2 ? std::stoi(argv[2]) : 1;
    if (width < 1) throw std::invalid_argument("the width must be 1 or more");
    o2i::ir::Interpreter it(doc.str());
    std::string line;
    while (std::getline(std::cin, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      std::cout << it.transcribe(line, width) << "\n";
    }
  } catch (const std::exception& e) {
    std::cerr << "o2i-ir: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
