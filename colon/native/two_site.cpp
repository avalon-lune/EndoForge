// SPDX-License-Identifier: Apache-2.0
// Standalone oracle for the two-contact Kelvin problem.
// Input header: C00 C01 C11 tau tool_compliance dt, then one depth pair per line.
// Units are millimeters, newtons and seconds. Outputs f0 f1 u0 u1 gap0 gap1.

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using Pair = std::array<double, 2>;
struct Symmetric {
    double a, b, c;
    [[nodiscard]] double determinant() const { return a * c - b * b; }
    [[nodiscard]] Pair operator*(Pair x) const {
        return {a * x[0] + b * x[1], b * x[0] + c * x[1]};
    }
};

// In two dimensions it is cheaper to enumerate open/open, one active
// constraint, and both active than to perform repeated projection sweeps.
Pair solve(Symmetric m, Pair rhs) {
    const auto [x, y] = rhs;
    const auto [a, b, c] = m;
    if (x <= 0 && y <= 0) return {};
    if (x > 0 && b * (x / a) >= y) return {x / a, 0};
    if (y > 0 && b * (y / c) >= x) return {0, y / c};
    const double det = m.determinant();
    return {std::max(0., (c * x - b * y) / det), std::max(0., (a * y - b * x) / det)};
}

void run() {
    Symmetric compliance{};
    double tau{}, tool{}, dt{};
    if (!(std::cin >> compliance.a >> compliance.b >> compliance.c >> tau >> tool >> dt))
        throw std::runtime_error("Missing compliance or timing parameter");
    const double roundoff = 16 * std::numeric_limits<double>::epsilon() *
        std::max(std::abs(compliance.a * compliance.c), compliance.b * compliance.b);
    if (compliance.a < 0 || compliance.c < 0 || compliance.determinant() < -roundoff ||
        !(tau > 0 && dt > 0 && tool > 0))
        throw std::runtime_error("Expected positive timing, tool compliance and PSD material");
    const double weight = dt / (dt + tau);
    const Symmetric system{weight * compliance.a + tool, weight * compliance.b,
                           weight * compliance.c + tool};
    if (!(system.determinant() > 0 && std::isfinite(system.determinant())))
        throw std::runtime_error("Singular or non-finite response");
    Pair displacement{};
    Pair travel{};
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    while (std::cin >> std::ws && !std::cin.eof()) {
        if (!(std::cin >> travel[0] >> travel[1]))
            throw std::runtime_error("Expected a pair of displacements");
        Pair rhs{};
        for (int i = 0; i < 2; ++i) {
            displacement[i] *= (1 - weight);
            rhs[i] = travel[i] - displacement[i];
        }
        const Pair f = solve(system, rhs);
        const Pair elastic = compliance * f;
        Pair gap{};
        for (int i = 0; i < 2; ++i) {
            displacement[i] += weight * elastic[i];
            gap[i] = displacement[i] + tool * f[i] - travel[i];
            if (!std::isfinite(gap[i]) || !std::isfinite(f[i]))
                throw std::runtime_error("Non-finite solution");
        }
        std::cout << f[0] << ' ' << f[1] << ' ' << displacement[0] << ' ' << displacement[1]
                  << ' ' << gap[0] << ' ' << gap[1] << '\n';
    }
}
}  // namespace

int main() {
    try {
        run();
        return 0;
    } catch (const std::exception& err) {
        std::cerr << err.what() << '\n';
        return 1;
    }
}
