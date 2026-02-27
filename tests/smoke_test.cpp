#include "tradingengine/version.hpp"

#include <iostream>
#include <string>

int main() {
  const std::string v = tradingengine::version();
  if (v.empty()) {
    std::cerr << "Version string must not be empty\n";
    return 1;
  }
  std::cout << "smoke_test passed: version=" << v << '\n';
  return 0;
}

