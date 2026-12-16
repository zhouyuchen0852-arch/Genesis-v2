#include "orbit_view.hpp"
#include "desktop.hpp"
#include "imgui_stdlib.h"
#include <algorithm>
#include <charconv>
#include <limits>
#include <stdexcept>

namespace genesis {
using namespace ImGui;
using namespace gravity;
namespace {
constexpr Real day = 86400;
constexpr Real rates[] = {3600, day, day * 7, day * 30, day * 90, day * 365.25L, day * 1826.25L, 1, 60};
constexpr const char *presets[] = {"双体圆轨道", "双行星系统", "源星与卫星", "双体偏心轨道"};
const ImVec4 dim{.57f, .67f, .80f, 1}, aqua{.34f, .90f, .80f, 1}, amber{1, .76f, .43f, 1},
    danger{1, .49f, .45f, 1};
const ImU32 colors[] = {IM_COL32(255, 194, 100, 255), IM_COL32(85, 213, 255, 255),
                        IM_COL32(202, 161, 255, 255), IM_COL32(108, 234, 184, 255),
                        IM_COL32(255, 145, 135, 255), IM_COL32(255, 220, 157, 255)};
float em(float n) {
    return GetFontSize() * n;
}
string fmt(Real n, int digits = 6) {
    char buf[80];
    auto r = std::to_chars(buf, buf + sizeof(buf), n, std::chars_format::general, digits);
    return r.ec == std::errc{} ? string(buf, r.ptr) : "—";
}
string distanceLabel(Real x) {
    if (x >= 1e10L)
        return fmt(x / 149597870700.L, 5) + " AU";
    return x >= 1e4L ? fmt(x / 1000, 5) + " km" : fmt(x, 5) + " m";
}
string duration(Real t) {
    if (std::abs(t) >= day)
        return fmt(t / day, 9) + " 天";
    return fmt(t, 9) + " s";
}
ImU32 tint(int i) {
    return colors[i % IM_ARRAYSIZE(colors)];
}
ImU32 fade(ImU32 c, int opacity) {
    return (c & 0xffffffu) | (ImU32(opacity) << 24);
}
void text(const string &s) {
    TextUnformatted(s.c_str());
}
void color(ImVec4 c, const string &s) {
    TextColored(c, "%s", s.c_str());
}
void tip(const char *msg) {
    if (IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        SetTooltip("%s", msg);
}
bool action(const char *s, bool primary = false, float width = 0) {
    if (primary)
        PushStyleColor(ImGuiCol_Button, ImVec4(.04f, .4f, .4f, 1));
    bool click = Button(s, {width, 0});
    if (primary)
        PopStyleColor();
    return click;
}
bool confirm(HWND hwnd, const wchar_t *prompt) {
    return MessageBoxW(hwnd, prompt, L"创世录 · 引力演化", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) ==
           IDYES;
}
} // namespace
OrbitView::Sample::Sample(const Simulation &sim) : center(sim.diagnostics().center) {
    points.reserve(sim.state().bodies.size());
    for (auto &b : sim.state().bodies)
        points.push_back(b.position);
}
void OrbitView::start(const Json &world, const Json &reference) {
    try {
        restart(fromWorld(Preset::Triple, world), 1, false);
    } catch (const std::exception &e) {
        restart(fromWorld(Preset::Triple, reference), 1, false);
        fault = string("工作配置无法生成轨道，已使用参考值。") + e.what();
    }
}
void OrbitView::restart(const State &s, int preset, bool changed) {
    Simulation next(s);
    playing = false;
    limited = false;
    fraction = 0;
    scene = preset;
    initial = next.state();
    sim = std::move(next);
    dirty = initialDirty = changed;
    fault.clear();
    hint.clear();
    tickEdit = exact(initial.dt);
    selected = 1;
    history.clear();
    history.emplace_back(*sim);
    energyTrace.clear();
    energyTrace.push_back(0);
    preview.clear();
    if (scene >= 0) {
        // Draw a thin, explicitly labelled reference path using a separate copy
        // of the actual integrator. Opening a scene never advances its clock.
        auto prediction = *sim;
        int n = scene == 1 ? 2520 : scene == 3 ? 4096 : 1024;
        for (int i = 0; i < n; ++i) {
            if (i % (n / 256) == 0)
                preview.emplace_back(prediction);
            try {
                prediction.step();
            } catch (const std::exception &) {
                break;
            }
        }
        preview.emplace_back(prediction);
    }
    fit(scene == 2 ? 1 : -1);
    if (scene == 2) {
        selected = 2;
        rate = 1;
    } else if (scene >= 0)
        rate = 3;
}
void OrbitView::branch(State s, int target) {
    s.epoch = s.time();
    s.steps = 0;
    restart(s, -1, true);
    selected = target;
}
void OrbitView::setStep(Real dt) {
    if (!(dt > 0) || dt > sim->diagnostics().maxStep)
        throw std::runtime_error("步长必须大于零，且不得超过当前局部上限");
    if (dt == sim->state().dt)
        return;
    auto s = sim->state();
    s.epoch = s.time();
    s.steps = 0;
    s.dt = dt;
    // Keep the camera and physical epoch when refining after a close encounter.
    Real savedSpan = span;
    int anchor = follow;
    ImVec2 savedPan = pan;
    branch(s, selected);
    span = savedSpan;
    follow = anchor;
    pan = savedPan;
    hint = "步长已更新，从当前时刻重新统计误差";
}
void OrbitView::advance(int count) {
    for (int i = 0; i < count; ++i) {
        try {
            sim->step();
        } catch (const std::exception &e) {
            fault = e.what();
            playing = false;
            fraction = 0;
            break;
        }
        dirty = true;
        auto &s = sim->state();
        auto stride = scene == 3 ? 4 : 2;
        if ((s.steps - initial.steps) % stride == 0) {
            history.emplace_back(*sim);
            if (history.size() > 2048)
                history.pop_front();
        }
        if (energyTrace.size() == 256)
            energyTrace.pop_front();
        energyTrace.push_back(static_cast<float>(std::min(sim->residuals().energy, 1.L)));
    }
}
void OrbitView::tick(float seconds) {
    if (!playing)
        return;
    // Wall time sets only the requested number of whole steps. Avoid a backlog
    // after resizing, a modal dialog, suspension, or an expensive 64-body run.
    auto n = sim->state().bodies.size();
    int budget = std::min(2048, static_cast<int>(18000 / (n * (n - 1))));
    Real stepsPerSecond = rate == IM_ARRAYSIZE(rates) ? 60 : rates[rate] / sim->state().dt;
    Real request = fraction + std::clamp(seconds, 0.f, .125f) * stepsPerSecond;
    limited = seconds > .125f || request >= budget + 1;
    int count = static_cast<int>(std::min(request, Real(budget)));
    fraction = limited ? 0 : request - count;
    advance(count);
}
void OrbitView::toolbar(Desktop &d) {
    SameLine(0, em(1.4f));
    if (action("载入快照")) {
        playing = false;
        auto file = choose(d.hwnd, false);
        if (!file.empty())
            try {
                auto next = restore(read(file));
                if (!dirty || confirm(d.hwnd, L"用快照替换当前演化状态？未保存的进度将丢失。")) {
                    restart(next, -1, false);
                    rate = IM_ARRAYSIZE(rates);
                }
            } catch (const std::exception &e) {
                d.message = e.what();
            }
    }
    SameLine();
    if (action("保存快照")) {
        playing = false;
        auto file = choose(d.hwnd, true, false, L"genesis-orbit.json");
        if (!file.empty())
            try {
                atomicWrite(file, snapshot(sim->state()));
                dirty = false;
                hint = "快照已保存";
            } catch (const std::exception &e) {
                d.message = e.what();
            }
    }
    SameLine();
    if (action("操作指南")) {
        playing = false;
        OpenPopup("引力实验");
    }
    if (BeginPopup("引力实验")) {
        PushTextWrapPos(em(27));
        text("选择预设，按空格开始或暂停。暂停时按右箭头单步。拖动空白可平移，右键拖动旋转，滚轮缩放。双"
             "击天体跟随，按 F 查看全局。");
        Separator();
        text("初始预演使用相同积分器独立计算，亮线为实际轨迹。天体图标夸大显示。卫星预设自动跟随源星。");
        text("预设从物理实验室取 "
             "G、Ms、M、a、R。修改实验室后点击重新生成。演化独立使用牛顿引力，实验室的公式编辑不会改写引"
             "力。");
        text("固定步长积分。改变倍速不会改变步长。天体接触或运动过快会暂停，可以减半步长后继续。编辑天体"
             "或步长会从当前物理时刻重设起点和误差基准。");
        text("快照单独保存所有天体、时钟和舍入补偿。读入时重建轨迹和误差基准。切换页面或最小化会暂停。");
        PopTextWrapPos();
        EndPopup();
    }
}
void OrbitView::controls(Desktop &d) {
    auto load = [&](int index) {
        playing = false;
        try {
            auto s = fromWorld(static_cast<Preset>(index), d.world);
            if (!dirty || confirm(d.hwnd, L"从实验室参数重新生成初态？未保存的演化进度将丢失。"))
                restart(s, index, false);
        } catch (const std::exception &e) {
            d.message = e.what();
        }
    };
    SetNextItemWidth(em(8.8f));
    if (BeginCombo("##preset", scene < 0 ? "自定义系统" : presets[scene])) {
        for (int i = 0; i < 4; ++i)
            if (Selectable(presets[i], scene == i))
                load(i);
        EndCombo();
    }
    SameLine();
    BeginDisabled(scene < 0);
    if (action("重新生成"))
        load(scene);
    tip("从当前实验室重新读取 G、Ms、M、a、R");
    EndDisabled();
    SameLine(0, em(1.2f));
    bool keys = !GetIO().WantTextInput &&
                !IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (action(playing ? "暂停" : "运行", true, em(4.6f)) ||
        (keys && IsKeyPressed(ImGuiKey_Space, false))) {
        playing = !playing;
        fault.clear();
        hint.clear();
        limited = false;
    }
    tip("空格键  ·  运行或暂停");
    SameLine();
    BeginDisabled(playing);
    if (action("单步") || (keys && !playing && IsKeyPressed(ImGuiKey_RightArrow))) {
        fault.clear();
        hint.clear();
        limited = false;
        advance(1);
    }
    tip("右箭头  ·  推进一个固定步长");
    EndDisabled();
    SameLine();
    if (action("复位")) {
        playing = false;
        if (!dirty || confirm(d.hwnd, L"回到本段初态并清空演化轨迹？"))
            restart(initial, scene, initialDirty);
    }
    SameLine();
    SetNextItemWidth(em(8.2f));
    Combo("##speed", &rate,
          "1 时 / 秒\0"
          "1 天 / 秒\0"
          "7 天 / 秒\0"
          "30 天 / 秒\0"
          "90 天 / 秒\0"
          "1 年 / 秒\0"
          "5 年 / 秒\0"
          "1 秒 / 秒\0"
          "1 分 / 秒\0"
          "60 步 / 秒\0");
    tip("目标播放速度。计算量过大时自动减慢播放，积分步长保持不变");
    SameLine(0, em(1));
    color(playing ? (limited ? amber : aqua) : dim,
          playing ? (limited ? "已限速" : "演化中") : "已暂停");
    SameLine();
    color(dim, " /  " + std::to_string(sim->state().steps) + " 步");
    if (keys && IsKeyPressed(ImGuiKey_F, false))
        fit(-1);
}
void OrbitView::fit(int anchor) {
    follow = anchor;
    pan = {};
    auto &b = sim->state().bodies;
    Vec center = follow < 0 ? sim->diagnostics().center : b[anchor].position;
    span = follow < 0 ? 0 : std::numeric_limits<Real>::max();
    for (auto &body : b) {
        Real r = (body.position - center).norm();
        if (follow < 0)
            span = std::max(r, span);
        else if (r > 0)
            span = std::min(span, r);
    }
    if (scene == 3 && anchor < 0)
        span = std::max(span, initial.bodies.at(1).position.norm() * 3.5L);
    span *= 1.10L;
}

namespace {
ImVec2 plus(ImVec2 a, ImVec2 b) {
    return {a.x + b.x, a.y + b.y};
}
ImVec2 minus2(ImVec2 a, ImVec2 b) {
    return {a.x - b.x, a.y - b.y};
}
ImVec2 times(ImVec2 a, float s) {
    return {a.x * s, a.y * s};
}
float length(ImVec2 a) {
    return std::hypot(a.x, a.y);
}
void drawBody(ImDrawList *list, ImVec2 p, float r, ImU32 col, bool isStar, bool active) {
    for (int k = isStar ? 10 : 4; k >= 1; --k)
        list->AddCircleFilled(p, r * (1 + .23f * k), fade(col, 3 + 15 / k), 32);
    list->AddCircleFilled(p, r, col, 32);
    if (isStar) {
        list->AddCircleFilled(p, r * .78f, IM_COL32(255, 225, 146, 255), 32);
        list->AddCircleFilled(plus(p, {-r * .12f, -r * .18f}), r * .53f, IM_COL32(255, 245, 190, 255),
                              32);
    } else {
        list->AddCircleFilled(plus(p, {r * .19f, r * .12f}), r * .78f, IM_COL32(8, 21, 45, 130), 32);
        list->AddCircleFilled(plus(p, {-r * .32f, -r * .36f}), r * .25f, IM_COL32(240, 255, 255, 126),
                              16);
    }
    if (active)
        list->AddCircle(p, r + em(.35f), fade(col, 210), 40, em(.09f));
}
} // namespace

void OrbitView::canvas() {
    auto size = GetContentRegionAvail();
    size.y -= em(2.6f);
    if (size.x < 1 || size.y < 1)
        return;
    auto pos = GetCursorScreenPos(), end = plus(pos, size);
    auto midpoint = plus(pos, times(size, .5f));
    auto &io = GetIO();
    auto *list = GetWindowDrawList();
    InvisibleButton("##orbit", size,
                    ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hover = IsItemHovered();
    auto mouse = io.MousePos;
    if (hover && io.MouseWheel) {
        float factor = std::pow(1.19f, std::clamp(io.MouseWheel, -5.f, 5.f));
        Real newSpan = span / factor;
        if (std::isfinite(newSpan) && newSpan > 0) {
            auto offset = minus2(mouse, midpoint);
            auto nextPan = minus2(offset, times(minus2(offset, pan), factor));
            if (length(nextPan) < 1e6f) {
                pan = nextPan;
                span = newSpan;
            }
        }
    }
    if (IsItemActive() && IsMouseDragging(0))
        pan = plus(pan, io.MouseDelta);
    if (IsItemActive() && IsMouseDragging(1)) {
        yaw = std::remainder(yaw + io.MouseDelta.x * .006f, static_cast<float>(tau));
        tilt = std::remainder(tilt + io.MouseDelta.y * .006f, static_cast<float>(tau));
    }
    auto origin = plus(midpoint, pan);
    Real scale = std::min(size.x, size.y) * .5L / span;
    const Real c = std::cos(yaw), s = std::sin(yaw), u = std::cos(tilt), v = std::sin(tilt);
    auto project = [&](Vec r) {
        auto clamp = [](Real n) { return static_cast<float>(std::clamp(n, -1e6L, 1e6L)); };
        return plus(origin, {clamp(scale * (c * r.x - s * r.y)),
                             clamp(-scale * (u * (s * r.x + c * r.y) - v * r.z))});
    };
    auto &state = sim->state();
    auto &bodies = state.bodies;
    Vec center = follow < 0 ? sim->diagnostics().center : bodies[follow].position;
    list->PushClipRect(pos, end, true);
    list->AddRectFilledMultiColor(pos, end, IM_COL32(8, 17, 33, 255), IM_COL32(11, 24, 44, 255),
                                  IM_COL32(7, 15, 30, 255), IM_COL32(8, 18, 33, 255));
    // A deterministic star field is purely decorative and never enters the solver.
    unsigned seed = 173;
    auto rand01 = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return (seed >> 8) / 16777216.f;
    };
    for (int i = 0; i < 190; ++i) {
        auto p = plus(pos, {size.x * rand01(), size.y * rand01()});
        list->AddCircleFilled(p, em(i % 13 ? .035f : .062f), IM_COL32(162, 197, 244, i % 13 ? 65 : 115),
                              6);
    }
    Real grid = std::pow(10.L, std::floor(std::log10(span / 3)));
    if (grid * scale < size.y * .055f)
        grid *= 5;
    else if (grid * scale < size.y * .1f)
        grid *= 2;
    float spacing = static_cast<float>(grid * scale);
    if (spacing > 2 && std::isfinite(spacing)) {
        for (float x = pos.x + std::fmod(origin.x - pos.x, spacing); x < end.x; x += spacing)
            list->AddLine({x, pos.y}, {x, end.y}, IM_COL32(88, 145, 198, 21));
        for (float y = pos.y + std::fmod(origin.y - pos.y, spacing); y < end.y; y += spacing)
            list->AddLine({pos.x, y}, {end.x, y}, IM_COL32(88, 145, 198, 21));
    }
    int nearest = -1;
    float closest = em(1.1f);
    for (int i = 0; i < int(bodies.size()); ++i) {
        auto p = project(bodies[i].position - center);
        float distance = length(minus2(mouse, p));
        if (hover && distance < closest) {
            nearest = i;
            closest = distance;
        }
        auto point = [&](const Sample &sample) {
            return project(sample.points[i] - (follow < 0 ? sample.center : sample.points[follow]));
        };
        if (showPreview && preview.size() > 1) {
            // Uniform dash lengths in screen space, independent of orbital speed.
            float phase = 0;
            auto last = point(preview.front());
            for (size_t j = 1; j < preview.size(); ++j) {
                auto q = point(preview[j]);
                if (phase < em(.65f))
                    list->AddLine(last, q, fade(tint(i), 110), em(.075f));
                phase = std::fmod(phase + length(minus2(q, last)), em(1.04f));
                last = q;
            }
        }
        if (showPaths && !history.empty()) {
            size_t stride = 1 + history.size() * bodies.size() / 11000;
            auto last = point(history.front());
            for (size_t j = stride; j < history.size(); j += stride) {
                auto q = point(history[j]);
                if (length(minus2(q, last)) > .65f) {
                    list->AddLine(last, q, fade(tint(i), 35 + 205 * j / history.size()), em(.115f));
                    last = q;
                }
            }
            list->AddLine(last, p, tint(i), em(.115f));
        }
    }
    int heaviest = int(std::max_element(bodies.begin(), bodies.end(),
                                        [](auto &a, auto &b) { return a.mass < b.mass; }) -
                       bodies.begin());
    for (int i = 0; i < int(bodies.size()); ++i) {
        auto p = project(bodies[i].position - center);
        if (p.x < pos.x - 60 || p.x > end.x + 60 || p.y < pos.y - 60 || p.y > end.y + 60)
            continue;
        float radius = em(i == heaviest ? .86f : i == 2 ? .52f : .43f);
        drawBody(list, p, radius, tint(i), i == heaviest, selected == i || nearest == i);
        if (showNames || i == selected || i == nearest) {
            auto label = bodies[i].name;
            auto bounds = CalcTextSize(label.c_str());
            float x = p.x + radius + em(.7f);
            if (x + bounds.x > end.x - em(.3f))
                x = p.x - radius - em(.7f) - bounds.x;
            auto q = ImVec2(x, p.y - bounds.y * .5f);
            list->AddRectFilled(minus2(q, {5, 3}), plus(q, plus(bounds, {5, 3})),
                                IM_COL32(10, 20, 36, 214), 4);
            list->AddText(q, tint(i), label.c_str());
        }
    }
    if (nearest >= 0) {
        auto &b = bodies[nearest];
        SetMouseCursor(ImGuiMouseCursor_Hand);
        SetTooltip("%s\n%s kg  ·  %s m/s\n单击查看，双击跟随", b.name.c_str(), fmt(b.mass).c_str(),
                   fmt(b.velocity.norm()).c_str());
        if (IsMouseClicked(0))
            selected = nearest;
        if (IsMouseDoubleClicked(0))
            fit(nearest);
    }
    auto top = plus(pos, {em(1.1f), em(1)});
    list->AddText(top, GetColorU32(dim), "模拟时间");
    PushFont(nullptr, 26);
    list->AddText(plus(top, {0, em(.92f)}), IM_COL32(228, 242, 255, 255),
                  duration(state.time()).c_str());
    PopFont();
    string mode = follow < 0 ? "质心视角" : "跟随   " + bodies[follow].name;
    list->AddText({end.x - em(1) - CalcTextSize(mode.c_str()).x, top.y}, GetColorU32(aqua),
                  mode.c_str());
    if (spacing > 2 && std::isfinite(spacing)) {
        auto a = ImVec2(top.x, end.y - em(1.35f)), b = plus(a, {spacing, 0});
        ImU32 ink = GetColorU32(dim);
        list->AddLine(a, b, ink, 1.5f);
        for (auto p : {a, b})
            list->AddLine({p.x, p.y - 4}, {p.x, p.y + 4}, ink, 1.5f);
        list->AddText({b.x + em(.55f), a.y - em(.5f)}, ink, distanceLabel(grid).c_str());
    }
    list->PopClipRect();
    if (action("全局"))
        fit(-1);
    tip("F  ·  回到质心并适配当前天体范围");
    SameLine();
    if (action("俯视")) {
        yaw = tilt = 0;
    }
    SameLine();
    if (action("倾斜")) {
        yaw = -.36f;
        tilt = .68f;
    }
    SameLine();
    Checkbox("轨迹", &showPaths);
    SameLine();
    Checkbox("名称", &showNames);
    if (!preview.empty()) {
        SameLine();
        Checkbox("初始预演", &showPreview);
        tip("虚线来自本段初态的独立预演，实线为已经走过的路径");
    }
}

void OrbitView::monitor() {
    auto &d = sim->residuals();
    auto &peak = sim->peaks();
    auto metric = [](const char *name, Real value, Real maximum, const char *detail) {
        TableNextColumn();
        color(dim, name);
        tip(detail);
        color(aqua, fmt(value, 4));
        if (IsItemHovered())
            SetTooltip("%s", exact(value).c_str());
        color(dim, "峰值 " + fmt(maximum, 3));
        if (IsItemHovered())
            SetTooltip("%s", exact(maximum).c_str());
    };
    bool wide = GetContentRegionAvail().x >= em(48);
    PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(em(.25f), 0));
    PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em(.4f), em(.28f)));
    if (BeginTable("drifts", wide ? 5 : 4, ImGuiTableFlags_SizingStretchSame)) {
        TableNextRow();
        metric("能量偏差", d.energy, peak.energy, "总能量改变量绝对值 / 初始动能与势能绝对值之和");
        metric("动量偏差", d.momentum, peak.momentum, "总动量变化向量的模 / 初始各动量模之和");
        metric("角动量偏差", d.angular, peak.angular, "总角动量变化向量的模 / 初始各角动量模之和");
        metric("质心偏移  m", d.center, peak.center, "相对初始质心匀速运动预测位置的绝对距离");
        if (wide) {
            TableNextColumn();
            color(dim, "能量偏差趋势");
        }
        if (!wide)
            EndTable();
        std::array<float, 256> data{};
        std::copy(energyTrace.begin(), energyTrace.end(), data.begin());
        float high = *std::max_element(data.begin(), data.end());
        PushStyleColor(ImGuiCol_PlotLines, aqua);
        PlotLines("##energy", data.data(), std::max(2, static_cast<int>(energyTrace.size())), 0, nullptr,
                  0, std::max(high, 1e-30f), {-1, em(wide ? 2.3f : 1.6f)});
        PopStyleColor();
        if (wide)
            EndTable();
    }
    PopStyleVar(2);
}

void OrbitView::beginEdit(bool add) {
    playing = false;
    adding = add;
    formError.clear();
    auto &s = sim->state();
    Body b = s.bodies.at(selected);
    if (add) {
        // Suggest a circular orbit outside the existing system. Users can
        // replace all components before committing the new initial condition.
        auto &metrics = sim->diagnostics();
        Real mass = 0, outer = 0;
        for (auto &a : s.bodies) {
            mass += a.mass;
            outer = std::max(outer, (a.position - metrics.center).norm() + a.radius);
        }
        b.name = "天体 " + std::to_string(s.bodies.size() + 1);
        b.mass = mass * 1e-6L;
        b.radius = 0;
        b.position = metrics.center + Vec{outer * 1.45L, 0, 0};
        b.velocity = metrics.centerVelocity + Vec{0, std::sqrt(s.G * mass / (outer * 1.45L)), 0};
    }
    formName = b.name;
    fields = {exact(b.mass),       exact(b.radius),     exact(b.position.x), exact(b.position.y),
              exact(b.position.z), exact(b.velocity.x), exact(b.velocity.y), exact(b.velocity.z)};
    OpenPopup("天体参数");
}
void OrbitView::editDialog() {
    SetNextWindowSize({em(28), 0}, ImGuiCond_Appearing);
    SetNextWindowSizeConstraints({em(28), 0}, {em(28), GetIO().DisplaySize.y - em(2)});
    if (!BeginPopupModal("天体参数", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    color(aqua, adding ? "添加天体" : "编辑当前天体");
    color(dim, "惯性系坐标  /  SI 单位");
    const char *labels[] = {"质量   kg",  "半径   m",     "位置 X   m",   "位置 Y   m",
                            "位置 Z   m", "速度 X   m/s", "速度 Y   m/s", "速度 Z   m/s"};
    auto input = [](const char *name, string &value) {
        PushID(name);
        AlignTextToFramePadding();
        text(name);
        SameLine(em(8));
        SetNextItemWidth(-1);
        InputText("##value", &value, ImGuiInputTextFlags_AutoSelectAll);
        PopID();
    };
    input("名称", formName);
    for (int i = 0; i < 8; ++i)
        input(labels[i], fields[i]);
    if (!formError.empty()) {
        PushStyleColor(ImGuiCol_Text, danger);
        TextWrapped("%s", formError.c_str());
        PopStyleColor();
    }
    TextWrapped("应用时保留当前时刻，以修改后的状态为新起点。");
    if (action("应用并重设起点", true)) {
        try {
            State s = sim->state();
            if (formName.find_first_not_of(" \t\n\r") == string::npos || formName.size() > 120 ||
                formName.find_first_of("\n\r\t") != string::npos)
                throw std::runtime_error("请输入简短的天体名称");
            auto value = [&](int i) {
                try {
                    return parseReal(fields[i]);
                } catch (const std::exception &) {
                    throw std::runtime_error(string(labels[i]) + " 需要有效数字");
                }
            };
            Body b{formName,
                   value(0),
                   value(1),
                   {value(2), value(3), value(4)},
                   {value(5), value(6), value(7)}};
            int target = selected;
            if (adding) {
                target = static_cast<int>(s.bodies.size());
                s.bodies.push_back(b);
            } else {
                const auto &old = s.bodies.at(selected);
                auto keep = [](Vec a, Vec b, Vec low) {
                    return Vec{a.x == b.x ? low.x : 0, a.y == b.y ? low.y : 0, a.z == b.z ? low.z : 0};
                };
                b.positionError = keep(b.position, old.position, old.positionError);
                b.velocityError = keep(b.velocity, old.velocity, old.velocityError);
                s.bodies.at(selected) = b;
            }
            branch(s, target);
            CloseCurrentPopup();
        } catch (const std::exception &e) {
            formError = e.what();
        }
    }
    SameLine();
    if (action("取消") || IsKeyPressed(ImGuiKey_Escape))
        CloseCurrentPopup();
    EndPopup();
}
void OrbitView::sidebar(Desktop &d) {
    auto &state = sim->state();
    auto &stats = sim->diagnostics();
    color(aqua, "天体    /    " + std::to_string(state.bodies.size()));
    SameLine(GetContentRegionAvail().x - em(3.4f));
    BeginDisabled(state.bodies.size() >= maxBodies);
    if (action("添加"))
        beginEdit(true);
    EndDisabled();
    if (BeginListBox("##bodies", {-1, em(std::min<size_t>(state.bodies.size(), 5) * 1.65f + .6f)})) {
        for (int i = 0; i < int(state.bodies.size()); ++i) {
            auto &b = state.bodies[i];
            PushID(i);
            PushStyleColor(ImGuiCol_Text, tint(i));
            if (Selectable(b.name.c_str(), selected == i, ImGuiSelectableFlags_AllowDoubleClick,
                           {0, em(1.11f)})) {
                selected = i;
                if (IsMouseDoubleClicked(0))
                    fit(i);
            }
            PopStyleColor();
            if (IsItemHovered())
                SetTooltip("%s\n%s kg", b.name.c_str(), exact(b.mass).c_str());
            PopID();
        }
        EndListBox();
    }
    const auto &b = state.bodies.at(selected);
    auto row = [](const string &name, const string &value) {
        color(dim, name);
        SameLine(em(6.1f));
        text(value);
    };
    row("质量", fmt(b.mass, 8) + " kg");
    row("速率", fmt(b.velocity.norm(), 8) + " m/s");
    row("距质心", distanceLabel((b.position - stats.center).norm()));
    if (TreeNode("三维状态")) {
        auto component = [&](string name, Vec x) {
            color(dim, name);
            for (auto val : {x.x, x.y, x.z}) {
                text(fmt(val, 12));
                if (IsItemHovered())
                    SetTooltip("%s", exact(val).c_str());
            }
        };
        component("位置  XYZ  /  m", b.position);
        component("速度  XYZ  /  m/s", b.velocity);
        TreePop();
    }
    if (action(selected == follow ? "取消跟随" : "跟随"))
        fit(selected == follow ? -1 : selected);
    SameLine();
    if (action("编辑"))
        beginEdit(false);
    SameLine();
    BeginDisabled(state.bodies.size() <= 2);
    if (action("移除")) {
        playing = false;
        if (confirm(d.hwnd, L"从当前系统移除所选天体并重设演化起点？")) {
            State s = state;
            s.bodies.erase(s.bodies.begin() + selected);
            try {
                branch(s, 0);
            } catch (const std::exception &e) {
                d.message = e.what();
            }
        }
    }
    EndDisabled();
    editDialog();
    Separator();
    color(aqua, "积分精度");
    row("积分器", "六阶对称辛积分");
    row("固定步长", fmt(sim->state().dt, 8) + " s");
    row("局部上限", fmt(stats.maxStep, 7) + " s");
    tip("取所有天体对的最短动力时标与穿越时标的 8%。接近时还会检查各子步");
    row("最小间距", distanceLabel(stats.minDistance));
    row("总能量", fmt(stats.energy, 8) + " J");
    if (TreeNode("时间步长设置")) {
        color(dim, "固定步长  /  s");
        SetNextItemWidth(-1);
        if (InputText("##dt", &tickEdit))
            playing = false;
        auto set = [&](bool half) {
            playing = false;
            try {
                setStep(half ? sim->state().dt * .5L : parseReal(tickEdit));
            } catch (const std::exception &e) {
                d.message = e.what();
            }
        };
        if (action("应用"))
            set(false);
        SameLine();
        if (action("减半"))
            set(true);
        TextWrapped("修改步长会保留当前时刻，重新计步并重设误差基准。");
        TreePop();
    }
    if (sim->state().dt > stats.maxStep) {
        color(amber, "当前步长超限");
        if (action("缩小至上限的 1/4"))
            setStep(stats.maxStep / 4);
    }
    if (!fault.empty()) {
        PushStyleColor(ImGuiCol_Text, danger);
        TextWrapped("%s", fault.c_str());
        PopStyleColor();
    }
    if (!hint.empty()) {
        PushStyleColor(ImGuiCol_Text, aqua);
        TextWrapped("%s", hint.c_str());
        PopStyleColor();
    }
}
void OrbitView::draw(Desktop &d) {
    tick(GetIO().DeltaTime);
    controls(d);
    const float footer = em(1.7f), metrics = em(GetContentRegionAvail().x >= em(68) ? 6.5f : 8.7f);
    BeginChild("trajectory", {-em(18.8f), -footer});
    BeginChild("universe", {0, -metrics}, 0,
               ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    canvas();
    EndChild();
    BeginChild("balance", {0, 0}, ImGuiChildFlags_Borders);
    monitor();
    EndChild();
    EndChild();
    SameLine();
    BeginChild("simulationDetails", {0, -footer}, ImGuiChildFlags_Borders);
    sidebar(d);
    EndChild();
    if (!fault.empty())
        color(danger, "已暂停    " + fault);
    else if (sim->state().dt > sim->diagnostics().maxStep)
        color(amber, "步长超过局部上限，请在右侧缩小步长");
    else {
        color(dim, "滚轮缩放    /    左键平移    /    右键旋转    /    双击跟随");
        SameLine(0, em(1.4f));
        color(dirty ? amber : aqua, dirty ? "尚未保存快照" : "就绪");
        if (limited && playing) {
            SameLine();
            color(amber, "计算限速");
        }
    }
}
void OrbitView::smoke(int frame, const Json &reference) {
    if (frame == 0)
        restart(fromWorld(Preset::Triple, reference), 1, false);
    if (frame == 1) {
        advance(1000);
        if (sim->state().steps != 1000)
            throw std::runtime_error("orbit advance");
    }
    if (frame == 2) {
        // Equivalent requests with different frame subdivision and playback rates.
        auto saved = *this;
        playing = true;
        rate = 3;
        for (int i = 0; i < 8; ++i)
            tick(.125f);
        auto expected = snapshot(sim->state());
        *this = saved;
        tick(.125f);
        if (sim->state().steps != 1000)
            throw std::runtime_error("pause");
        playing = true;
        rate = 1;
        for (int i = 0; i < 480; ++i)
            tick(.0625f);
        if (expected != snapshot(sim->state()))
            throw std::runtime_error("fixed clock");
        auto before = sim->state().steps;
        rate = 6;
        tick(1);
        if (!limited || sim->state().steps - before > std::ceil(.125L * rates[rate] / sim->state().dt))
            throw std::runtime_error("frame budget");
        *this = std::move(saved);
        setStep(sim->state().dt / 2);
        advance(1);
    }
    if (frame == 3) {
        restart(restore(snapshot(sim->state())), -1, false);
        advance(1);
    }
    if (frame == 4) {
        restart(fromWorld(Preset::Satellite, reference), 2, false);
        advance(310);
    }
    if (frame == 5) {
        restart(fromWorld(Preset::Eccentric, reference), 3, false);
        advance(2050);
    }
    if (frame == 6) {
        restart(fromWorld(Preset::Binary, reference), 0, false);
        advance(1040);
    }
    if (frame == 7) {
        auto unsafe = sim->state();
        unsafe.dt = sim->diagnostics().maxStep * 2;
        restart(unsafe, -1, false);
        advance(1);
        if (fault.empty())
            throw std::runtime_error("guard");
    }
}
} // namespace genesis
