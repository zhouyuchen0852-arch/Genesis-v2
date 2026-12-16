#include "orbit_io.hpp"
#include <algorithm>
#include <charconv>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <windows.h>

namespace {
using namespace genesis;
using namespace genesis::gravity;
using std::runtime_error;

constexpr auto help = R"(创世录 · 多体引力演化
genesis-evolve [--world world.json] [--preset triple|binary|satellite|eccentric]
               [--steps N] [--dt 秒] [--save 新快照.json]
genesis-evolve --load 快照.json [--steps N] [--dt 秒] [--save 新快照.json]

默认从工程 world.json 初始化 triple，前进 1 步。设 --steps 0 可查看初值。
--dt 指定固定步长。续算时若更换步长，从当前物理时刻重新计步。
--save 只创建新文件。中途暂停时输出最后一个完整步的状态，退出码为 1。
报告的 drift 和 peakDrift 以本次运行起点为基准，center_m 为质心偏移量。
)";

struct Options {
    fs::path world, load, save;
    std::optional<Preset> type;
    std::optional<Real> dt;
    std::uint64_t steps = 1;
};

Options options(int argc, wchar_t **argv) {
    Options o;
    std::set<string> seen;
    for (int i = 1; i < argc; ++i) {
        string key = fs::path(argv[i]).u8string();
        if (!seen.insert(key).second || i + 1 == argc)
            throw runtime_error("选项重复或缺少参数 " + key);
        fs::path arg = argv[++i];
        if (arg.empty())
            throw runtime_error("选项参数不能为空 " + key);
        auto text = arg.u8string();
        if (key == "--load")
            o.load = arg;
        else if (key == "--save")
            o.save = arg;
        else if (key == "--world")
            o.world = arg;
        else if (key == "--steps") {
            auto end = text.data() + text.size();
            auto parsed = std::from_chars(text.data(), end, o.steps);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
                throw runtime_error("--steps 需要非负整数");
        } else if (key == "--dt") {
            o.dt = parseReal(text);
            if (*o.dt <= 0)
                throw runtime_error("--dt 需要正数");
        } else if (key == "--preset") {
            if (text == "binary")
                o.type = Preset::Binary;
            else if (text == "triple")
                o.type = Preset::Triple;
            else if (text == "satellite")
                o.type = Preset::Satellite;
            else if (text == "eccentric")
                o.type = Preset::Eccentric;
            else
                throw runtime_error("未知预设 " + text);
        } else
            throw runtime_error("未知选项 " + key + "，请用 --help 查看用法");
    }
    if (!o.load.empty() && (!o.world.empty() || o.type))
        throw runtime_error("--load 不能与 --world 或 --preset 同时使用");
    if (o.world.empty())
        o.world = fs::absolute(argv[0]).parent_path().parent_path() / "world.json";
    if (!o.save.empty() && fs::exists(o.save))
        throw runtime_error("快照文件已存在，请指定新路径");
    return o;
}

void saveNew(const fs::path &path, const Json &data) {
    auto bytes = data.dump(2) + "\n";
    HANDLE file =
        CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw runtime_error("无法创建新快照 " + path.u8string());
    DWORD size = 0;
    bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &size, nullptr) &&
              size == bytes.size();
    if (!CloseHandle(file) || !ok)
        throw runtime_error("快照写入不完整 " + path.u8string());
}

Json residuals(const Drift &change) {
    return {{"energy", exact(change.energy)},
            {"momentum", exact(change.momentum)},
            {"angular", exact(change.angular)},
            {"center_m", exact(change.center)}};
}

int evolve(const Options &o) {
    State initial = o.load.empty() ? fromWorld(o.type.value_or(Preset::Triple), read(o.world))
                                   : restore(read(o.load));
    if (o.dt && initial.dt != *o.dt) {
        initial.epoch = initial.time();
        initial.steps = 0;
        initial.dt = *o.dt;
    }
    Simulation simulation(initial);
    string error;
    for (std::uint64_t i = 0; i < o.steps; ++i) {
        try {
            simulation.step();
        } catch (const std::exception &e) {
            error = e.what();
            break;
        }
    }
    const auto &state = simulation.state();
    auto &current = simulation.diagnostics();
    Json report = {{"ok", error.empty()},
                   {"significandBits", std::numeric_limits<Real>::digits},
                   {"requestedSteps", o.steps},
                   {"completedSteps", state.steps - initial.steps},
                   {"time_s", exact(state.time())},
                   {"energy_J", exact(current.energy)},
                   {"minDistance_m", exact(current.minDistance)},
                   {"maxStep_s", exact(current.maxStep)},
                   {"drift", residuals(simulation.residuals())},
                   {"peakDrift", residuals(simulation.peaks())},
                   {"state", snapshot(state)}};
    if (!error.empty())
        report["error"] = error;
    if (!o.save.empty())
        saveNew(o.save, report.at("state"));
    std::cout << report.dump(2) << '\n';
    return error.empty() ? 0 : 1;
}
} // namespace

int wmain(int argc, wchar_t **argv) {
    SetConsoleOutputCP(CP_UTF8);
    try {
        if (argc == 2 && std::wstring(argv[1]) == L"--help") {
            std::cout << help;
            return 0;
        }
        return evolve(options(argc, argv));
    } catch (const std::exception &e) {
        std::cout << genesis::Json{{"ok", false}, {"error", e.what()}}.dump(
                         2, ' ', false, genesis::Json::error_handler_t::replace)
                  << '\n';
        return 2;
    }
}
