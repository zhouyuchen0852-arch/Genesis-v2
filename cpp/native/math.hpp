#pragma once
#include <array>
#include <functional>
#include <string>
#include <vector>

namespace genesis {
using Dim = std::array<long long, 5>; // kg, m, s, A, K
struct Quantity {
    double n;
    Dim dim{};
};
using Lookup = std::function<Quantity(const std::string &)>;
void requireDim(const Dim &actual, const Dim &expected);
std::vector<std::string> tokenize(const std::string &source);
Quantity evaluate(const std::string &source, const Lookup &lookup);
double decimal(const std::string &text);
constexpr double pi = 3.14159265358979323846;
} // namespace genesis
