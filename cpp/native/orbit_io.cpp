#include "orbit_io.hpp"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace genesis::gravity {
using std::runtime_error;

string exact(Real value) {
    if (!std::isfinite(value))
        throw runtime_error("轨道数据含非有限数值");
    char buffer[96];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::general,
                                std::numeric_limits<Real>::max_digits10);
    if (result.ec != std::errc{})
        throw runtime_error("无法将轨道数值转换为十进制");
    return string(buffer, result.ptr);
}

// Some MinGW versions implement from_chars(long double) via double. strtold
// retains all significand bits when reading the max_digits10 strings above.
Real parseReal(const string &text) {
    if (text.empty() || text.find_first_not_of("0123456789.eE+-") != string::npos)
        throw runtime_error("请输入十进制数，可使用科学计数法");
    char *end = nullptr;
    errno = 0;
    Real value = std::strtold(text.c_str(), &end);
    if (end != text.c_str() + text.size() || !std::isfinite(value) ||
        (errno == ERANGE && (value == 0 || std::abs(value) >= std::numeric_limits<Real>::max())))
        throw runtime_error("轨道数值无效或超出计算范围");
    return value;
}

namespace {
Real scalar(const Json &data) {
    if (data.is_string())
        return parseReal(data.get_ref<const string &>());
    if (data.is_number()) {
        Real value = data.get<Real>();
        if (std::isfinite(value))
            return value;
    }
    throw runtime_error("轨道数据应为有限数值或十进制字符串");
}

Json coordinates(Vec v) {
    return Json::array({exact(v.x), exact(v.y), exact(v.z)});
}

Vec vector3(const Json &data) {
    if (!data.is_array() || data.size() != 3)
        throw runtime_error("位置、速度和误差项必须为三分量数组");
    return {scalar(data.at(0)), scalar(data.at(1)), scalar(data.at(2))};
}

void fields(const Json &data, std::initializer_list<const char *> allowed) {
    if (!data.is_object())
        throw runtime_error("快照和其中的天体必须为 JSON 对象");
    for (const auto &[key, value] : data.items())
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
            throw runtime_error("未知轨道字段 " + key);
}

const Json &required(const Json &data, const char *key) {
    if (!data.contains(key))
        throw runtime_error(string("缺少字段 ") + key);
    return data.at(key);
}
} // namespace

State fromWorld(Preset type, const Json &world) {
    const auto &p = required(world, "parameters");
    auto parameter = [&](const char *key) { return scalar(required(p, key)); };
    return preset(type, parameter("G"), parameter("Ms"), parameter("M"), parameter("a"), parameter("R"));
}

Json snapshot(const State &state) {
    Json list = Json::array();
    for (const auto &body : state.bodies) {
        list.push_back({{"name", body.name},
                        {"mass", exact(body.mass)},
                        {"radius", exact(body.radius)},
                        {"position", coordinates(body.position)},
                        {"velocity", coordinates(body.velocity)},
                        {"positionError", coordinates(body.positionError)},
                        {"velocityError", coordinates(body.velocityError)}});
    }
    return {{"format", "genesis-orbit-1"}, {"G", exact(state.G)},  {"dt", exact(state.dt)},
            {"epoch", exact(state.epoch)}, {"steps", state.steps}, {"bodies", std::move(list)}};
}

State restore(const Json &data) {
    fields(data, {"format", "G", "dt", "epoch", "steps", "bodies"});
    if (required(data, "format") != "genesis-orbit-1")
        throw runtime_error("不支持的轨道快照格式");
    State state;
    state.G = scalar(required(data, "G"));
    state.dt = scalar(required(data, "dt"));
    if (data.contains("epoch"))
        state.epoch = scalar(data.at("epoch"));
    if (data.contains("steps")) {
        const auto &count = data.at("steps");
        if (!count.is_number_unsigned() &&
            !(count.is_number_integer() && count.get<std::int64_t>() >= 0))
            throw runtime_error("快照步数必须为非负整数");
        state.steps = count.get<std::uint64_t>();
    }
    const auto &bodies = required(data, "bodies");
    if (!bodies.is_array() || bodies.size() < 2 || bodies.size() > maxBodies)
        throw runtime_error("天体数量应为 2 至 " + std::to_string(maxBodies));
    for (const auto &item : bodies) {
        fields(item,
               {"name", "mass", "radius", "position", "velocity", "positionError", "velocityError"});
        Body body;
        const auto &name = required(item, "name");
        if (!name.is_string())
            throw runtime_error("天体名称必须为字符串");
        body.name = name.get<string>();
        if (body.name.find_first_not_of(" \t\r\n") == string::npos ||
            std::any_of(body.name.begin(), body.name.end(), [](unsigned char c) { return c < 32; }))
            throw runtime_error("天体名称不能为空或含有控制字符");
        body.mass = scalar(required(item, "mass"));
        if (item.contains("radius"))
            body.radius = scalar(item.at("radius"));
        body.position = vector3(required(item, "position"));
        body.velocity = vector3(required(item, "velocity"));
        if (item.contains("positionError"))
            body.positionError = vector3(item.at("positionError"));
        if (item.contains("velocityError"))
            body.velocityError = vector3(item.at("velocityError"));
        state.bodies.push_back(std::move(body));
    }
    // Reuse the evolution kernel's domain and contact checks before accepting a file.
    (void)Simulation{state};
    return state;
}
} // namespace genesis::gravity
