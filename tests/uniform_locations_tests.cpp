#include "uniform_locations.hpp"
#include <iostream>
#include <stdexcept>

using observatory::UniformLocations;
int main() {
  try {
    int queries = 0;
    auto resolve = [&](unsigned program, const char *name) {
      ++queries;
      return std::string_view(name) == "inactive" ? -1 : int(program + 11);
    };
    UniformLocations first;
    {
      std::string temporary = "camera";
      if (first.get(1, temporary, resolve) != 12)
        throw std::runtime_error("first program lookup");
      temporary.assign("overwritten");
    }
    for (int frame = 0; frame < 1000; ++frame)
      if (first.get(1, "camera", resolve) != 12)
        throw std::runtime_error("owned name survives caller storage");
    if (queries != 1)
      throw std::runtime_error("unchanged frame cannot query the driver again");
    if (first.get(2, "camera", resolve) != 13 || queries != 2)
      throw std::runtime_error("locations are scoped to their program");
    for (int frame = 0; frame < 10; ++frame)
      if (first.get(1, "inactive", resolve) != -1)
        throw std::runtime_error("inactive uniforms retain GL no-op semantics");
    if (queries != 3)
      throw std::runtime_error("inactive uniforms are also cached");
    UniformLocations replacement;
    if (replacement.get(1, "camera", resolve) != 12 || queries != 4)
      throw std::runtime_error("replacement context cannot reuse old locations");
    std::cout << "Uniform lifetime, names, programs and inactive locations passed\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
