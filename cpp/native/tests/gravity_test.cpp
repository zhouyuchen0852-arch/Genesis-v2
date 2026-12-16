#include "dynamics.hpp"
#include "orbit_io.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace genesis::gravity;
using genesis::Json;
using std::abs;
using std::cout;
using std::sqrt;

void check(bool ok, const char *what) {
    if (!ok)
        throw std::runtime_error(what);
}

template <typename F> void mustReject(F operation, const char *what) {
    try {
        operation();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error(what);
}

bool equal(Vec a, Vec b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

void exactState(const State &a, const State &b) {
    check(a.G == b.G && a.dt == b.dt && a.epoch == b.epoch && a.steps == b.steps &&
              a.bodies.size() == b.bodies.size(),
          "different clock, gravity or body count");
    for (size_t i = 0; i < a.bodies.size(); ++i) {
        const auto &x = a.bodies[i], &y = b.bodies[i];
        check(x.name == y.name && x.mass == y.mass && x.radius == y.radius &&
                  equal(x.position, y.position) && equal(x.velocity, y.velocity) &&
                  equal(x.positionError, y.positionError) && equal(x.velocityError, y.velocityError),
              "different body state or roundoff compensation");
    }
}

// The orbit is inclined, so errors in any Cartesian component affect the solution.
// Synthetic units: a = G = m1 + m2 = 1, period = tau. The ellipse starts at periapsis.
constexpr Vec axis{1, 0, 0}, tangent{0, 0.6L, 0.8L};
State binary(int stepsPerPeriod, Real e = 0) {
    State s;
    s.G = 1;
    s.dt = tau / stepsPerPeriod;
    const Vec r = axis * (1 - e), v = tangent * sqrt((1 + e) / (1 - e));
    s.bodies = {{"A", 0.75L, 1e-6L, r * -0.25L, v * -0.25L}, {"B", 0.25L, 1e-6L, r * 0.75L, v * 0.75L}};
    return s;
}

Vec separation(const State &s) {
    return s.bodies[1].position - s.bodies[0].position;
}

void circularEndurance() {
    constexpr int revolutions = 1000, resolution = 256;
    const State initial = binary(resolution);
    const auto start = measure(initial);
    constexpr Real reducedMass = 0.75L * 0.25L;
    check(abs(start.kinetic - reducedMass / 2) < 1e-15L && abs(start.potential + reducedMass) < 1e-15L &&
              abs(start.energy + reducedMass / 2) < 1e-15L &&
              (start.angular - axis.cross(tangent) * reducedMass).norm() < 1e-15L &&
              start.center.norm() < 1e-15L && start.momentum.norm() < 1e-15L,
          "analytic circular invariants");
    Simulation model(initial);
    Real peakE = 0, peakL = 0, peakP = 0, peakC = 0, peakR = 0;
    for (int i = 1; i <= revolutions * resolution; ++i) {
        model.step();
        const auto &s = model.state();
        const auto now = measure(s);
        const Real dE = abs(now.energy - start.energy) / abs(start.energy);
        const Real dL = (now.angular - start.angular).norm() / start.angular.norm();
        const Real dP = (now.momentum - start.momentum).norm() / (2 * reducedMass);
        const Real dC = now.center.norm(), dR = abs(separation(s).norm() - 1);
        check(std::isfinite(dE + dL + dP + dC + dR), "nonfinite circular observables");
        peakE = std::max(peakE, dE);
        peakL = std::max(peakL, dL);
        peakP = std::max(peakP, dP);
        peakC = std::max(peakC, dC);
        peakR = std::max(peakR, dR);
        if (i == resolution / 4)
            check((separation(s) - tangent).norm() < 1e-9L, "quarter orbit direction");
    }
    const auto &end = model.state();
    const Real finalError = (separation(end) - axis).norm();
    cout << "Circle: " << revolutions << " revolutions, " << end.steps
         << " steps, peak |dE/E0|=" << peakE << ", |dL|/|L0|=" << peakL << ", |dP|/sum|p0|=" << peakP
         << ", |dCOM|/a=" << peakC << ", |dr|/a=" << peakR << ", final |dx|/a=" << finalError << '\n';
    check(end.steps == revolutions * resolution && abs(end.time() - revolutions * tau) < 1e-11L,
          "step count or simulation clock");
    check(peakE < 1e-11L && peakL < 1e-11L && peakP < 1e-11L && peakC < 1e-9L,
          "long-term circular conservation");
    check(peakR < 1e-10L && finalError < 2e-7L, "long-term circular geometry or phase");
    const auto &peaks = model.peaks();
    check(abs(3 * peaks.energy - peakE) < 1e-20L && abs(peaks.angular - peakL) < 1e-20L &&
              abs(peaks.momentum - peakP) < 1e-20L && abs(peaks.center - peakC) < 1e-20L,
          "peak tracking must include intermediate steps");
}

Real eccentricError(int n) {
    constexpr Real e = 0.3L;
    const State initial = binary(n, e);
    const auto start = measure(initial);
    Simulation model(initial);
    Real peakE = 0, peakX = 0;
    for (int i = 1; i <= n; ++i) {
        model.step();
        const auto &s = model.state();
        // Independent reference from Kepler's equation, including intermediate phase.
        const Real mean = tau * i / n;
        Real u = mean;
        for (int k = 0; k < 8; ++k)
            u -= (u - e * std::sin(u) - mean) / (1 - e * std::cos(u));
        const Vec expected = axis * (std::cos(u) - e) + tangent * (sqrt(1 - e * e) * std::sin(u));
        const auto now = measure(s);
        const Real dE = abs((now.energy - start.energy) / start.energy);
        const Real dX = (separation(s) - expected).norm();
        check(std::isfinite(dE + dX), "nonfinite eccentric orbit");
        peakE = std::max(peakE, dE);
        peakX = std::max(peakX, dX);
        const Drift d = drift(start, now, s.time());
        check(abs(d.energy - abs(now.energy - start.energy) / (start.kinetic + abs(start.potential))) <
                  1e-16L,
              "energy diagnostic normalization");
    }
    const Real finalError = (separation(model.state()) - separation(initial)).norm();
    cout << "Ellipse: " << n << " steps, peak |dE/E0|=" << peakE << ", peak |dx|/a=" << peakX
         << ", final |dx|/a=" << finalError << '\n';
    check(peakX < 1e-8L && peakE < 1e-9L, "eccentric orbit accuracy");
    return finalError;
}

void triangle() {
    // Exact Lagrange solution. Different masses make a fixed central body incorrect.
    // The unperturbed triangle rotates rigidly with angular speed sqrt(G*M/a^3).
    State s;
    s.G = 1;
    constexpr int resolution = 256;
    s.dt = tau / resolution;
    const Vec vertices[] = {{}, axis, axis * 0.5L + tangent * (sqrt(3.L) / 2)};
    const Real masses[] = {0.9989L, 0.001L, 0.0001L};
    for (int i = 0; i < 3; ++i) {
        const Vec r = vertices[i];
        s.bodies.push_back({std::to_string(i), masses[i], 1e-6L, r, axis.cross(tangent).cross(r)});
    }
    barycentric(s);
    const auto start = measure(s);
    check(start.center.norm() < 1e-15L && start.momentum.norm() < 1e-15L,
          "barycentric transform failed");
    Simulation model(s);
    Real peakX = 0, peakEdge = 0, peakE = 0;
    for (int i = 1; i <= resolution * 20; ++i) {
        model.step();
        const auto &now = model.state();
        const Real angle = tau * (i % resolution) / resolution;
        const Real dE = abs((measure(now).energy - start.energy) / start.energy);
        check(std::isfinite(dE), "nonfinite triangle energy");
        peakE = std::max(peakE, dE);
        for (int j = 0; j < 3; ++j) {
            const Vec x = now.bodies[j].position;
            const Vec exact =
                s.bodies[j].position * std::cos(angle) + s.bodies[j].velocity * std::sin(angle);
            const Real dX = (x - exact).norm();
            const Real edge = (x - now.bodies[(j + 1) % 3].position).norm();
            check(std::isfinite(dX + edge), "nonfinite triangle position");
            peakX = std::max(peakX, dX);
            peakEdge = std::max(peakEdge, abs(edge - 1));
        }
    }
    cout << "Lagrange: 20 revolutions, peak |dx|/a=" << peakX << ", edge error=" << peakEdge
         << ", peak |dE/E0|=" << peakE << '\n';
    check(peakX < 1e-8L && peakEdge < 1e-9L && peakE < 1e-11L, "rotating three-body solution");
}

void reverseAndResume() {
    State initial = binary(256, 0.3L);
    initial.epoch = tau / 7;
    // Include nonzero center velocity so drift() has to propagate the reference center.
    const Vec offset{1, -2, 3}, boost{0.125L, 0.0625L, -0.25L};
    for (auto &body : initial.bodies) {
        body.position = body.position + offset;
        body.velocity = body.velocity + boost;
    }
    Simulation model(initial);
    constexpr int n = 723;
    for (int i = 0; i < n; ++i)
        model.step();
    State turn = model.state();
    const auto drifted = drift(measure(initial), measure(turn), turn.time() - initial.time());
    check(drifted.center < 1e-11L && drifted.momentum < 1e-11L && drifted.angular < 1e-11L,
          "inertial frame drift");
    const auto data = Json::parse(snapshot(turn).dump());
    Simulation resumed(restore(data));
    exactState(turn, resumed.state());
    for (int i = 0; i < n; ++i) {
        model.step();
        resumed.step();
    }
    exactState(model.state(), resumed.state());
    mustReject([] { restore(Json::object()); }, "accepted empty snapshot");
    auto malformed = data;
    malformed["steps"] = -1;
    mustReject([&] { restore(malformed); }, "accepted negative step counter");
    malformed = data;
    malformed["bodies"][0]["position"] = Json::array({0, 0});
    mustReject([&] { restore(malformed); }, "accepted incomplete vector");
    malformed = data;
    malformed["bodies"][1]["positionError"][2] = "0.125";
    mustReject([&] { restore(malformed); }, "accepted invalid roundoff compensation");
    State longClock = turn;
    longClock.steps = (std::uint64_t{1} << 53) + 1;
    exactState(longClock, restore(Json::parse(snapshot(longClock).dump())));
    for (auto &body : turn.bodies) {
        body.velocity = body.velocity * -1;
        body.velocityError = body.velocityError * -1;
    }
    Simulation reversed(turn);
    for (int i = 0; i < n; ++i)
        reversed.step();
    for (size_t i = 0; i < initial.bodies.size(); ++i) {
        const auto &end = reversed.state().bodies[i], &start = initial.bodies[i];
        check((end.position - start.position).norm() < 1e-10L &&
                  (end.velocity + start.velocity).norm() < 1e-10L,
              "time reversal failed");
    }
}

void boundaries() {
    auto invalid = [](State s) {
        mustReject([&] { Simulation model(s); }, "accepted invalid initial state");
    };
    State s = binary(256);
    s.G = -1;
    invalid(s);
    s = binary(256);
    s.dt = 0;
    invalid(s);
    s = binary(256);
    s.bodies.front().mass = 0;
    invalid(s);
    s = binary(256);
    s.bodies.back().velocity.y = std::numeric_limits<Real>::infinity();
    invalid(s);
    s = binary(256);
    s.bodies.front().position = s.bodies.back().position;
    invalid(s);
    s = binary(256);
    s.bodies.front().radius = 1;
    invalid(s);
    auto rejectedStep = [](const State &start) {
        Simulation model(start);
        const State previous = model.state();
        mustReject([&] { model.step(); }, "unsafe step was accepted");
        exactState(previous, model.state());
    };
    s = binary(64);
    check(abs(measure(s).maxStep - 0.08L) < 1e-14L, "dynamical time step bound");
    rejectedStep(s);
    s = binary(256);
    s.bodies[1].velocity = axis * -100;
    rejectedStep(s);
    s = binary(256);
    s.steps = std::numeric_limits<std::uint64_t>::max();
    rejectedStep(s);
    s = binary(256);
    s.epoch = 1e35L;
    rejectedStep(s);
    // In this flyby, initial and final separations both exceed one. Even the
    // first drift starts and ends clear, but passes through the contact sphere.
    s.G = 1e-12L;
    s.epoch = 0;
    s.dt = 0.05L;
    s.bodies = {{"A", 1, 0.5L, {}, {}}, {"B", 1, 0.5L, {-0.01L, 0.999999L, 0}, axis}};
    check(s.dt < measure(s).maxStep, "grazing test is underresolved");
    rejectedStep(s);
    // Step 1 is safe. Step 2 crosses the contact radius, including intermediate stages.
    s = binary(256);
    s.bodies[0].radius = s.bodies[1].radius = 0.48L;
    s.bodies[0].velocity = axis * 0.25L;
    s.bodies[1].velocity = axis * -0.75L;
    Simulation incoming(s);
    incoming.step();
    const State last = incoming.state();
    mustReject([&] { incoming.step(); }, "a finite-radius contact passed through");
    exactState(last, incoming.state());
    check(incoming.diagnostics().energy == measure(last).energy, "stale energy after contact");
    // Both momentum and angular momentum scales start at zero for radial infall.
    s = binary(256);
    for (auto &b : s.bodies)
        b.velocity = {};
    Simulation radial(s);
    radial.step();
    const auto d = drift(measure(s), measure(radial.state()), s.dt);
    check(d.momentum < 1e-15L && d.angular < 1e-15L && d.center < 1e-15L,
          "degenerate drift scales for radial infall");
}

void manyBodies() {
    // A non-coplanar cluster, all bodies initially at rest. Independently
    // compute the initial acceleration to check every pair, not just the totals.
    State s;
    s.G = 1;
    s.dt = 1e-5L;
    for (size_t i = 0; i < maxBodies; ++i)
        s.bodies.push_back({std::to_string(i),
                            Real(i + 1) / maxBodies,
                            0,
                            {Real(i % 4), Real(i / 4 % 4), Real(i / 16)},
                            {}});
    barycentric(s);
    Simulation sim(s);
    sim.step();
    for (size_t i = 0; i < maxBodies; ++i) {
        Vec a;
        for (size_t j = 0; j < maxBodies; ++j) {
            if (i == j)
                continue;
            Vec r = s.bodies[j].position - s.bodies[i].position;
            a = a + r * (s.bodies[j].mass / std::pow(r.norm(), 3));
        }
        check((a - sim.state().bodies[i].velocity / s.dt).norm() < 1e-8L, "64-body acceleration");
    }
    for (int i = 0; i < 63; ++i)
        sim.step();
    check(sim.peaks().momentum < 1e-12L && sim.peaks().energy < 1e-12L, "cluster conservation");
    s.bodies.push_back({"extra", 1, 0, {10, 10, 10}, {}});
    mustReject([&] { Simulation tooMany(s); }, "body count limit");

    // At escape speed total energy vanishes and a relative-to-E0 formula diverges.
    s = binary(256);
    for (auto &b : s.bodies)
        b.velocity = b.velocity * sqrt(2.L);
    Simulation escape(s);
    for (int i = 0; i < 256; ++i)
        escape.step();
    check(std::isfinite(escape.peaks().energy) && escape.peaks().energy < 1e-8L,
          "parabolic normalization");
}

void worldData() {
    const auto w = genesis::read("test/reference.json");
    const auto &p = w.at("parameters");
    const Real a = p.at("a").get<Real>(), G = p.at("G").get<Real>();
    const Real m = p.at("M").get<Real>() + p.at("Ms").get<Real>();
    const State initial = fromWorld(Preset::Binary, w);
    const Vec dv = initial.bodies.at(1).velocity - initial.bodies.at(0).velocity;
    check(abs(separation(initial).norm() / a - 1) < 1e-14L &&
              abs(dv.norm() / sqrt(G * m / a) - 1) < 1e-14L,
          "world SI binary geometry");
    for (Preset type : {Preset::Binary, Preset::Triple, Preset::Satellite, Preset::Eccentric}) {
        Simulation model(fromWorld(type, w));
        const auto start = measure(model.state());
        for (int i = 0; i < 1000; ++i)
            model.step();
        const auto d = drift(start, measure(model.state()), 1000 * model.state().dt);
        check(d.energy < 1e-7L && d.momentum < 1e-10L && d.angular < 1e-10L, "SI preset conservation");
        exactState(model.state(), restore(Json::parse(snapshot(model.state()).dump())));
    }
}
} // namespace

int main() try {
    cout << std::scientific << std::setprecision(8);
    circularEndurance();
    const Real coarse = eccentricError(192);
    const Real fine = eccentricError(384);
    cout << "Ellipse step-halving error ratio=" << coarse / fine << '\n';
    check(coarse / fine > 57 && coarse / fine < 71, "expected sixth-order convergence");
    triangle();
    reverseAndResume();
    boundaries();
    manyBodies();
    worldData();
    cout << "PASS: gravity, long-term accuracy, reversibility, safety and snapshot continuity\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << "FAIL: " << e.what() << '\n';
    return 1;
}
