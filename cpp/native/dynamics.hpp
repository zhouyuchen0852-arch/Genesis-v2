#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace genesis::gravity {
using Real = long double;
constexpr Real tau = 6.283185307179586476925286766559005768L;
constexpr std::size_t maxBodies = 64;

struct Vec {
    Real x = 0, y = 0, z = 0;
    Vec operator+(Vec a) const { return {x + a.x, y + a.y, z + a.z}; }
    Vec operator-(Vec a) const { return {x - a.x, y - a.y, z - a.z}; }
    Vec operator*(Real s) const { return {x * s, y * s, z * s}; }
    Vec operator/(Real s) const { return {x / s, y / s, z / s}; }
    Real dot(Vec a) const { return x * a.x + y * a.y + z * a.z; }
    Vec cross(Vec a) const { return {y * a.z - z * a.y, z * a.x - x * a.z, x * a.y - y * a.x}; }
    Real norm() const { return std::sqrt(dot(*this)); }
};

// SI units, inertial frame. The compensation terms belong to a trajectory,
// so snapshots carry them along with the high parts of position and velocity.
struct Body {
    std::string name;
    Real mass = 0, radius = 0;
    Vec position, velocity;
    Vec positionError{}, velocityError{};
};

struct State {
    Real G = 6.67430e-11L, dt = 3600;
    std::vector<Body> bodies;
    std::uint64_t steps = 0;
    Real epoch = 0;
    Real time() const { return epoch + dt * steps; }
};
struct Diagnostics {
    Real kinetic = 0, potential = 0, energy = 0;
    Vec momentum{}, angular{}, center{}, centerVelocity{};
    Real minDistance = 0, maxStep = 0;
    Real momentumScale = 0, angularScale = 0;
};
struct Drift {
    Real energy = 0, momentum = 0, angular = 0, center = 0;
};
Diagnostics measure(const State &state);
Drift drift(const Diagnostics &start, const Diagnostics &now, Real elapsed);
void barycentric(State &state);

class Simulation {
  public:
    explicit Simulation(State initial);
    const State &state() const { return current; }
    const Diagnostics &diagnostics() const { return latest; }
    const Drift &residuals() const { return residual; }
    const Drift &peaks() const { return peak; }
    // Throws on contact, under-resolution or overflow. A rejected step
    // leaves the previous state intact, including roundoff compensation.
    void step();

  private:
    State current;
    std::vector<Body> trial;
    std::uint64_t firstStep;
    Diagnostics baseline, latest;
    Drift residual{}, peak{};
};
enum class Preset { Binary, Triple, Satellite, Eccentric };
State preset(Preset type, Real G, Real starMass, Real planetMass, Real distance, Real planetRadius);
} // namespace genesis::gravity
