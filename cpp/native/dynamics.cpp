#include "dynamics.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <utility>

namespace genesis::gravity {
namespace {
using std::isfinite;
using std::runtime_error;
constexpr Real stepFraction = 0.08L;
constexpr Real eps = std::numeric_limits<Real>::epsilon();

// Symmetric composition of seven drift-kick-drift maps, Yoshida A.
// https://juliagni.github.io/GeometricIntegrators.jl/stable/integrators/splitting/
constexpr Real w1 = 0.78451361047755726381949763L;
constexpr Real w2 = 0.23557321335935813368479318L;
constexpr Real w3 = -1.17767998417887100694641568L;
constexpr std::array<Real, 7> weights{w1, w2, w3, 1 - 2 * (w1 + w2 + w3), w3, w2, w1};

bool finite(Vec a) {
    return isfinite(a.x) && isfinite(a.y) && isfinite(a.z);
}
bool validError(Vec v, Vec e) {
    auto valid = [](Real x, Real r) {
        return std::abs(r) <= std::max(4 * eps * std::abs(x), std::numeric_limits<Real>::denorm_min());
    };
    return valid(v.x, e.x) && valid(v.y, e.y) && valid(v.z, e.z);
}
void validate(const State &s) {
    if (s.bodies.size() < 2 || s.bodies.size() > maxBodies)
        throw runtime_error("引力模拟需要 2 至 64 个天体");
    if (!(s.G > 0 && s.dt > 0 && isfinite(s.G) && isfinite(s.dt) && isfinite(s.time())))
        throw runtime_error("引力常数和时间步长必须为正，时间必须有限");
    for (const auto &b : s.bodies) {
        if (!isfinite(b.mass) || b.mass <= 0 || !isfinite(b.radius) || b.radius < 0)
            throw runtime_error(b.name + " 的质量必须为正，半径须非负");
        if (!finite(b.position) || !finite(b.velocity) || !validError(b.position, b.positionError) ||
            !validError(b.velocity, b.velocityError))
            throw runtime_error(b.name + " 的位置、速度或舍入补偿无效");
    }
}

// TwoSum on each component. Carry the discarded low part into the next update
// rather than repeatedly rounding small kicks away from a large velocity.
template <typename T> void add(T &high, T &low, T delta) {
    T d = delta + low;
    T sum = high + d;
    T actual = sum - high;
    low = (high - (sum - actual)) + (d - actual);
    high = sum;
}
template <typename T> struct Accumulator {
    T value{}, error{};
    void push(T x) { add(value, error, x); }
};

Vec offset(const Body &a, const Body &b) {
    return (b.position - a.position) + (b.positionError - a.positionError);
}
Vec relativeVelocity(const Body &a, const Body &b) {
    return (b.velocity - a.velocity) + (b.velocityError - a.velocityError);
}

[[noreturn]] void contact(const Body &a, const Body &b) {
    throw runtime_error(a.name + " 与 " + b.name + " 已接触或在子步内过近。请减小步长或调整初始条件");
}
[[noreturn]] void unresolved(const Body &a, const Body &b) {
    throw runtime_error(a.name + " 与 " + b.name + " 的相对运动过快，当前步长不足以解析。请缩小步长");
}

// A line segment in a drift is exact for the split flow. Test the closest
// point, including negative substeps. Do not publish the intermediate state.
void move(std::vector<Body> &bodies, Real h, Real dt, Real G) {
    const Real bound = (dt / stepFraction) * (dt / stepFraction);
    for (size_t i = 0; i < bodies.size(); ++i) {
        auto &a = bodies[i];
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            auto &b = bodies[j];
            Vec r = offset(a, b), v = relativeVelocity(a, b);
            Real vv = v.dot(v);
            Real closest = vv > 0 ? std::clamp(-r.dot(v) / vv, std::min(h, 0.L), std::max(h, 0.L)) : 0;
            Real distance = (r + v * closest).norm();
            if (distance <= a.radius + b.radius)
                contact(a, b);
            const Real d2 = distance * distance;
            if (!isfinite(d2) || !(d2 >= bound * vv && d2 * distance >= bound * G * (a.mass + b.mass)))
                unresolved(a, b);
        }
        // All pairs involving a have now been checked at the old positions.
        add(a.position, a.positionError, a.velocity * h);
        if (!finite(a.position))
            throw runtime_error("位置超出可计算范围");
    }
}

void kick(std::vector<Body> &bodies, Real h, Real G) {
    for (size_t i = 0; i < bodies.size(); ++i) {
        auto &a = bodies[i];
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            auto &b = bodies[j];
            Vec r = offset(a, b);
            Real rr = r.dot(r);
            // Both bodies receive the very same pair impulse with opposite signs.
            Real factor = G * h * a.mass * b.mass / (rr * std::sqrt(rr));
            if (!isfinite(factor) || factor == 0)
                throw runtime_error("引力冲量超出可计算范围");
            Vec impulse = r * factor;
            add(a.velocity, a.velocityError, impulse / a.mass);
            add(b.velocity, b.velocityError, impulse / (-b.mass));
        }
        if (!finite(a.velocity))
            throw runtime_error("速度超出可计算范围");
    }
}

Real period(Real G, Real mass, Real distance) {
    return tau * distance * std::sqrt(distance / (G * mass));
}
} // namespace

Diagnostics measure(const State &s) {
    validate(s);
    Diagnostics d;
    d.minDistance = d.maxStep = std::numeric_limits<Real>::infinity();
    Accumulator<Real> mass, kinetic, potential;
    Accumulator<Vec> center, momentum, angular;
    for (size_t i = 0; i < s.bodies.size(); ++i) {
        const auto &a = s.bodies[i];
        mass.push(a.mass);
        center.push(a.position * a.mass);
        center.push(a.positionError * a.mass);
        Vec p = a.velocity * a.mass, L = a.position.cross(p);
        momentum.push(p);
        momentum.push(a.velocityError * a.mass);
        angular.push(L);
        d.momentumScale += p.norm();
        d.angularScale += L.norm();
        kinetic.push(.5L * a.mass * a.velocity.dot(a.velocity));
        for (size_t j = i + 1; j < s.bodies.size(); ++j) {
            const auto &b = s.bodies[j];
            Real r = offset(a, b).norm();
            if (r <= a.radius + b.radius)
                contact(a, b);
            Real v = relativeVelocity(a, b).norm();
            d.minDistance = std::min(d.minDistance, r);
            Real speed = std::max(v, std::sqrt(s.G * (a.mass + b.mass) / r));
            d.maxStep = std::min(d.maxStep, stepFraction * r / speed);
            potential.push(-s.G * a.mass * b.mass / r);
        }
    }
    d.center = center.value / mass.value;
    d.momentum = momentum.value;
    d.centerVelocity = d.momentum / mass.value;
    d.angular = angular.value;
    d.kinetic = kinetic.value;
    d.potential = potential.value;
    d.energy = d.kinetic + d.potential;
    // All bodies may initially be at rest or on a radial trajectory.
    Real characteristic = std::sqrt(-2 * mass.value * d.potential);
    if (d.momentumScale == 0)
        d.momentumScale = characteristic;
    if (d.angularScale == 0)
        d.angularScale = characteristic * d.minDistance;
    if (!isfinite(d.energy) || !(d.potential < 0) || !finite(d.angular) || !finite(d.center) ||
        !finite(d.momentum) || !finite(d.centerVelocity) || !isfinite(d.maxStep) || !(d.maxStep > 0) ||
        !isfinite(d.momentumScale) || !isfinite(d.angularScale) || !(d.angularScale > 0) ||
        !(d.momentumScale > 0))
        throw runtime_error("初态或守恒量超出数值范围");
    return d;
}
Drift drift(const Diagnostics &start, const Diagnostics &now, Real elapsed) {
    return {std::abs(now.energy - start.energy) / (start.kinetic - start.potential),
            (now.momentum - start.momentum).norm() / start.momentumScale,
            (now.angular - start.angular).norm() / start.angularScale,
            ((now.center - start.center) - start.centerVelocity * elapsed).norm()};
}
void barycentric(State &s) {
    auto d = measure(s);
    for (auto &b : s.bodies) {
        add(b.position, b.positionError, d.center * (-1));
        add(b.velocity, b.velocityError, d.centerVelocity * (-1));
    }
}

Simulation::Simulation(State initial) : current(std::move(initial)) {
    firstStep = current.steps;
    latest = baseline = measure(current);
    trial = current.bodies;
}
void Simulation::step() {
    auto &s = current;
    if (s.steps == std::numeric_limits<std::uint64_t>::max())
        throw runtime_error("积分步数达到上限");
    Real next = s.epoch + s.dt * (s.steps + 1);
    if (!isfinite(next) || next <= s.time())
        throw runtime_error("模拟时间溢出或已无法分辨当前步长");
    // Reuse a scratch buffer; commit by swapping only after the entire map succeeds.
    for (size_t i = 0; i < trial.size(); ++i) {
        const Body &from = s.bodies[i];
        Body &to = trial[i];
        to.position = from.position;
        to.velocity = from.velocity;
        to.positionError = from.positionError;
        to.velocityError = from.velocityError;
    }
    Real previous = 0;
    for (Real w : weights) {
        move(trial, (previous + w) * s.dt / 2, s.dt, s.G);
        kick(trial, w * s.dt, s.G);
        previous = w;
    }
    move(trial, previous * s.dt / 2, s.dt, s.G);
    s.bodies.swap(trial);
    ++s.steps;
    try {
        auto checked = measure(s);
        auto change = drift(baseline, checked, (s.steps - firstStep) * s.dt);
        if (!isfinite(change.energy) || !isfinite(change.angular) ||
            !isfinite(change.center) || !isfinite(change.momentum))
            throw runtime_error("守恒量偏差超出数值范围");
        latest = checked;
        residual = change;
        peak.energy = std::max(peak.energy, change.energy);
        peak.momentum = std::max(peak.momentum, change.momentum);
        peak.angular = std::max(peak.angular, change.angular);
        peak.center = std::max(peak.center, change.center);
    } catch (...) {
        s.bodies.swap(trial);
        --s.steps;
        throw;
    }
}

State preset(Preset type, Real G, Real starMass, Real planetMass, Real distance, Real planetRadius) {
    if (!(G > 0 && starMass > 0 && planetMass > 0 && distance > planetRadius && planetRadius > 0))
        throw runtime_error("请检查实验室中的 G、Ms、M、a 和 R");
    State s;
    s.G = G;
    auto &b = s.bodies;
    // Jacobi construction: place each binary about its own center of mass.
    Real e = type == Preset::Eccentric ? .55L : 0.L;
    Real moon = type == Preset::Satellite ? planetMass * .0123L : 0.L;
    Real systemMass = planetMass + moon;
    Real total = starMass + systemMass;
    Real r = distance * (1 - e), v = std::sqrt(G * total * (1 + e) / r);
    Real orbit = period(G, total, distance);
    s.dt = orbit / (e > 0 ? 4096 : 1024);
    b.push_back({"恒星", starMass, 0, {-r * systemMass / total, 0, 0}, {0, -v * systemMass / total, 0}});
    b.push_back(
        {"源星", planetMass, planetRadius, {r * starMass / total, 0, 0}, {0, v * starMass / total, 0}});
    if (type == Preset::Triple) {
        // An inclined outer companion. Its orbit is only initially circular
        // relative to the inner binary's barycenter. It interacts with both.
        Real extra = planetMass * 80, a = distance * 1.8L;
        Real speed = std::sqrt(G * (total + extra) / a);
        Real tilt = .18L;
        b.push_back({"外行星",
                     extra,
                     planetRadius * 4,
                     {0, -a * std::cos(tilt), -a * std::sin(tilt)},
                     {speed, 0, 0}});
    } else if (type == Preset::Satellite) {
        Real a = 60 * planetRadius;
        Real speed = std::sqrt(G * systemMass / a);
        Vec origin = b[1].position, velocity = b[1].velocity;
        b[1].position.x -= a * moon / systemMass;
        b[1].velocity.y -= speed * moon / systemMass;
        b.push_back({"卫星", moon, planetRadius * .27L, origin + Vec{a * planetMass / systemMass, 0, 0},
                     velocity + Vec{0, speed * planetMass / systemMass, 0}});
        s.dt = std::min(s.dt, period(G, systemMass, a) / 1024);
    }
    barycentric(s);
    auto d = measure(s);
    s.dt = std::min(s.dt, d.maxStep / 4);
    return s;
}
} // namespace genesis::gravity
