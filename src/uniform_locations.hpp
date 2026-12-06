#pragma once
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace observatory {
// Owned by one renderer/context lifetime. Programs are never relinked in place.
// Cache inactive (-1) uniforms too: optional shader variants omit many inputs.
class UniformLocations {
public:
  template <class Resolve>
  int get(unsigned program, std::string_view name, Resolve &&resolve) {
    auto &locations = programs[program];
    if (const auto found = locations.find(name); found != locations.end())
      return found->second;
    std::string owned(name);
    const int location = resolve(program, owned.c_str());
    locations.emplace(std::move(owned), location);
    return location;
  }

private:
  std::map<unsigned, std::map<std::string, int, std::less<>>> programs;
};
} // namespace observatory
