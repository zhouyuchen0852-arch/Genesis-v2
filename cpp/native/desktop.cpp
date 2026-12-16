#include "desktop.hpp"
#include "imgui_stdlib.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <commdlg.h>

namespace genesis {
using namespace std;
using namespace ImGui;
namespace {
bool discardDraft(const Desktop &d);
const ImVec4 mint{.32f, .88f, .78f, 1}, blue{.48f, .74f, 1, 1}, gold{1, .77f, .4f, 1},
    red{1, .47f, .49f, 1}, muted{.59f, .68f, .79f, 1};
float em(float n) {
    return GetFontSize() * n;
}
void text(const string &s) {
    TextUnformatted(s.c_str());
}
void color(ImVec4 c, const string &s) {
    TextColored(c, "%s", s.c_str());
}
void wrap(const string &s) {
    TextWrapped("%s", s.c_str());
}
void heading(const string &s) {
    PushFont(nullptr, 23);
    text(s);
    PopFont();
}
void badge(const string &s) {
    color(mint, s);
}
bool button(const string &name, bool highlight = false, float width = 0) {
    if (highlight)
        PushStyleColor(ImGuiCol_Button, ImVec4(.045f, .38f, .39f, 1));
    bool pressed = Button(name.c_str(), {width, 0});
    if (highlight)
        PopStyleColor();
    return pressed;
}
string label(const Node &n) {
    return n.id[0] == 'v' ? n.key + "   " + n.name : n.name;
}
string unit(const Field &f) {
    return f.unit == "1" ? "无量纲" : f.unit;
}
string delta(double n, double base) {
    if (n == base)
        return "—";
    if (!base)
        return "Δ " + format(n - base, 4);
    double change = (n - base) / abs(base) * 100;
    if (!isfinite(change))
        return "Δ " + format(n - base, 4);
    return (change > 0 ? "+" : "") + format(change, 5) + "%";
}
} // namespace
fs::path choose(HWND hwnd, bool save, bool archive, const wchar_t *filename) {
    wchar_t file[32768] = {};
    if (save)
        wcscpy_s(file, filename ? filename : archive ? L"genesis-atlas.json" : L"world-export.json");
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = file;
    ofn.nMaxFile = 32768;
    ofn.lpstrDefExt = L"json";
    ofn.lpstrFilter = L"JSON (*.json)\0*.json\0\0";
    ofn.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn))
        return file;
    return {};
}
void atomicWrite(const fs::path &path, const Json &data) {
    auto temp = path;
    temp += L"." + to_wstring(GetCurrentProcessId()) + L".tmp";
    write(temp, data.dump(2));
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw runtime_error("无法保存 " + path.u8string());
}
namespace {
string timestamp() {
    return to_string(
        chrono::duration_cast<chrono::milliseconds>(chrono::system_clock::now().time_since_epoch())
            .count());
}
} // namespace
wstring wide(const string &s) {
    int size = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, result.data(), size);
    if (size)
        result.pop_back();
    return result;
}
Desktop::Desktop(HWND handle, const fs::path &exe) : hwnd(handle), project(exe) {
    auto &c = project.catalog;
    auto errors = checkTree(c, project.tree);
    if (!errors.empty())
        throw runtime_error(errors.front());
    base = run(c, project.reference, project.reference);
    try {
        world = project.loadWorld(project.root / "world.json", extras);
    } catch (const exception &e) {
        world = project.reference;
        message = "工作配置读取失败，已加载基准。" + string(e.what());
    }
    saved = world;
    auto local = project.root / "native/local-graph.json";
    if (fs::exists(local)) {
        try {
            auto data = read(local);
            createGraph(c, project.tree, world, data);
            extras = data;
        } catch (const exception &e) {
            localWritable = false;
            message += "本地图谱无效，已保留原文件。请用备份图谱保存新笔记。" + string(e.what());
        }
    }
    refresh();
    orbit.start(world, project.reference);
}
bool Desktop::canClose() const {
    if (!discardDraft(*this))
        return false;
    return (world == saved && localWritable && !orbit.dirty) ||
           MessageBoxW(hwnd, L"有未保存的演化快照、实验改动或图谱。确认退出？", L"创世录",
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
void Desktop::select(const string &id) {
    selected = graph.nodes.count(id) ? id : "s:universe";
    auto &n = graph.nodes.at(selected);
    if (!n.group.empty())
        active = n.group;
    edit.clear();
    note.clear();
    title = n.name;
    if (selected[0] == 'v') {
        auto &f = project.catalog.fields.at(n.key);
        auto &value = world.at(f.section()).at(n.key);
        edit = f.input ? value.dump() : value.get<string>();
    }
    if (extras.at("notes").contains(selected))
        note = extras.at("notes").at(selected).at("text").get<string>();
    layoutDirty = true;
}
void Desktop::refresh() {
    report = run(project.catalog, world, project.reference);
    graph = createGraph(project.catalog, project.tree, world, extras);
    select(selected);
}
void Desktop::replace(Json next) {
    if (world != next) {
        if (history.size() >= 80)
            history.erase(history.begin());
        history.push_back(world);
        world = std::move(next);
    }
    refresh();
}
void Desktop::editField(const Field &f, Json value) {
    auto next = world;
    next[f.section()][f.key] = value;
    replace(std::move(next));
}
void Desktop::saveGraph(Json next) {
    try {
        auto validated = createGraph(project.catalog, project.tree, world, next);
        extras = std::move(next);
        graph = std::move(validated);
        layoutDirty = true;
    } catch (const exception &e) {
        message = e.what();
        return;
    }
    if (!localWritable) {
        message = "请使用备份图谱保存个人修改。";
        return;
    }
    try {
        atomicWrite(project.root / "native/local-graph.json", extras);
    } catch (const exception &e) {
        localWritable = false;
        message = string(e.what()) + "。请使用备份图谱保存个人修改。";
    }
}
void Desktop::open() {
    auto path = choose(hwnd, false);
    if (path.empty())
        return;
    try {
        auto data = extras;
        auto next = project.loadWorld(path, data);
        if (data != extras) {
            if (MessageBoxW(hwnd, L"备份将替换当前笔记、关联和固定位置。继续导入？", L"导入图谱",
                            MB_YESNO | MB_DEFBUTTON2) != IDYES)
                return;
            saveGraph(data);
        }
        replace(next);
    } catch (const exception &e) {
        message = e.what();
    }
}
void Desktop::save(bool archive) {
    auto path = choose(hwnd, true, archive);
    if (path.empty())
        return;
    try {
        auto data =
            archive ? Json{{"format", "genesis-atlas-1"}, {"world", world}, {"graph", extras}} : world;
        atomicWrite(path, data);
        saved = world;
    } catch (const exception &e) {
        message = e.what();
    }
}
void Desktop::toolbar() {
    PushFont(nullptr, 23);
    badge("创世录");
    PopFont();
    SameLine(0, em(1.3f));
    if (button("引力演化", evolving))
        evolving = true;
    SameLine();
    if (button("物理实验室", !evolving && !atlas) && (selected[0] == 'v' || discardDraft(*this))) {
        evolving = false;
        atlas = false;
        if (selected[0] != 'v')
            select("v:" + project.catalog.groups.at(active).at("inputs").begin().key());
    }
    SameLine();
    if (button("关系图谱", !evolving && atlas)) {
        evolving = false;
        atlas = true;
        layoutDirty = true;
    }
    if (evolving) {
        orbit.toolbar(*this);
        return;
    }
    orbit.playing = false;
    SameLine(0, em(1.5f));
    BeginDisabled(history.empty());
    if (button("撤销") && discardDraft(*this)) {
        world = history.back();
        history.pop_back();
        refresh();
    }
    EndDisabled();
    SameLine();
    if (button("恢复基准") && discardDraft(*this))
        replace(project.reference);
    SameLine();
    if (button("导入") && discardDraft(*this))
        open();
    SameLine();
    BeginDisabled(!report.ok);
    if (button("导出配置"))
        save(false);
    EndDisabled();
    SameLine();
    if (button("备份图谱"))
        save(true);
    SameLine();
    if (button("帮助"))
        OpenPopup("操作指南");
    if (BeginPopup("操作指南")) {
        PushTextWrapPos(em(27));
        text("点选参数或公式，在右栏修改后按回车或应用。半径翻倍后，重力应减少 "
             "75%。红色错误暂停展示和导出计算结果。");
        text("支持 + - * / ^ ( ) pi sqrt ln "
             "exp。符号区分大小写，乘号不可省略，指数须为数值且绝对值不超过 32。");
        text("图谱滚轮缩放，拖动空白平移，双击节点进入局部。笔记需点保存。备份图谱可保存未通过校验的实验"
             "。");
        text("实验修改只保留在本次会话。下次启动读取工程 world.json。检查只覆盖已实现的物理约束。");
        PopTextWrapPos();
        EndPopup();
    }
}
namespace {
string fieldText(const Desktop &d, const Field &f) {
    auto &v = d.world.at(f.section()).at(f.key);
    return f.input ? v.dump() : v.get<string>();
}
bool noteChanged(const Desktop &d) {
    auto &notes = d.extras.at("notes");
    auto &n = d.graph.nodes.at(d.selected);
    return (n.kind == "note" && d.title != n.name) ||
           (notes.contains(n.id) ? d.note != notes.at(n.id).at("text").get_ref<const string &>()
                                 : !d.note.empty());
}
bool discardDraft(const Desktop &d) {
    if (d.selected.empty() || !d.graph.nodes.count(d.selected))
        return true;
    auto &n = d.graph.nodes.at(d.selected);
    bool edited = n.id[0] == 'v' && d.edit != fieldText(d, d.project.catalog.fields.at(n.key));
    if (!edited && !noteChanged(d))
        return true;
    return MessageBoxW(d.hwnd, L"当前节点有未应用的输入或未保存的笔记。放弃草稿并继续？", L"创世录",
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
bool visitNode(Desktop &d, const string &id) {
    if (id == d.selected)
        return true;
    if (!discardDraft(d))
        return false;
    // Global and tree views use the same geometry for every selection.
    bool keepView = d.atlas && d.view < 2 && !d.layoutDirty && d.positions.count(id);
    d.select(id);
    if (d.atlas && d.view == 1 && id[0] == 'v')
        d.view = 0;
    if (keepView)
        d.layoutDirty = false;
    return true;
}
bool selectionChanged(const string &id) {
    auto key = GetID("##selection");
    int current = static_cast<int>(GetID(id.c_str()));
    if (GetStateStorage()->GetInt(key) == current)
        return false;
    GetStateStorage()->SetInt(key, current);
    return true;
}
bool hasError(const Report &r, const string &k) {
    return any_of(r.issues.begin(), r.issues.end(),
                  [&](const Issue &i) { return i.level == "error" && i.key == k; });
}
void coloredWrap(ImVec4 c, const string &s) {
    PushStyleColor(ImGuiCol_Text, c);
    wrap(s);
    PopStyleColor();
}
} // namespace

void Desktop::lab() {
    auto &c = project.catalog;
    bool compact = GetContentRegionAvail().x < em(51);
    auto chooseModel = [&](const Json &group) {
        visitNode(*this, "v:" + group.at("inputs").begin().key());
    };
    auto modelError = [&](const string &id) {
        return any_of(report.issues.begin(), report.issues.end(), [&](const Issue &i) {
            return i.level == "error" && c.fields.count(i.key) && c.fields.at(i.key).group == id;
        });
    };
    if (compact) {
        SetNextItemWidth(em(12));
        if (BeginCombo("##model", c.groups.at(active).at("title").get_ref<const string &>().c_str())) {
            for (auto &[id, g] : c.groups.items()) {
                if (Selectable((g.at("title").get<string>() + (modelError(id) ? "   !" : "")).c_str(),
                               id == active))
                    chooseModel(g);
            }
            EndCombo();
        }
        SameLine();
    } else {
        BeginChild("models", {em(10.6f), 0}, ImGuiChildFlags_Borders);
        color(muted, "物理模型    /    " + to_string(c.groups.size()));
        Separator();
        int index = 0;
        for (auto &[id, g] : c.groups.items()) {
            bool error = modelError(id);
            if (error)
                PushStyleColor(ImGuiCol_Text, red);
            ++index;
            string prefix = error ? "!    " : to_string(index) + "   ";
            if (button(prefix + g.at("title").get<string>(), id == active, -1))
                chooseModel(g);
            if (error)
                PopStyleColor();
        }
        Spacing();
        Separator();
        color(muted, "快速实验");
    }
    if (button("半径翻倍", false, compact ? 0 : -1) && discardDraft(*this)) {
        select("v:R");
        editField(c.fields.at("R"), 2 * project.reference.at("parameters").at("R").get<double>());
    }
    if (compact)
        SameLine();
    if (button("模拟公式错误", false, compact ? 0 : -1) && discardDraft(*this)) {
        select("v:g");
        editField(c.fields.at("g"), "G*M/R");
    }
    if (!compact) {
        EndChild();
        SameLine();
    }
    BeginChild("results", {0, 0}, ImGuiChildFlags_Borders);
    auto &g = c.groups.at(active);
    if (selectionChanged(active))
        SetScrollY(0);
    if (!compact) {
        color(muted, "本源宇宙    /    " + g.at("section").get<string>());
        heading(g.at("title"));
    }
    coloredWrap(muted, g.at("note"));
    // Measure actual strings, including exponents and long unit names. If
    // the row cannot fit, keep the value and unit together on a second line.
    for (bool input : {true, false}) {
        auto &entries = g.at(input ? "inputs" : "outputs");
        Spacing();
        badge((input ? "输入参数    " : "计算结果    ") + to_string(entries.size()));
        auto valueText = [&](const Field &f) {
            if (input)
                return format(world.at("parameters").at(f.key), 10);
            return report.ok ? format(report.values.at(f.key), 10) : string("暂停");
        };
        auto compared = [&](const Field &f) {
            return input || !report.ok ? string()
                                       : delta(report.values.at(f.key), base.values.at(f.key));
        };
        auto width = [](const string &s) { return CalcTextSize(s.c_str()).x; };
        float names = width("物理量"), values = width("数值   /   SI"), units = width("单位"),
              changes = input ? 0 : width("对比基准");
        for (auto &[key, v] : entries.items()) {
            auto &f = c.fields.at(key);
            names = max(names, width(key + "   " + f.name));
            values = max(values, width(valueText(f)));
            units = max(units, width(unit(f)));
            changes = max(changes, width(compared(f)));
        }
        float available = GetContentRegionAvail().x;
        bool stack = names + values + units + changes + GetStyle().CellPadding.x * 8 + em(1) > available;
        if (!stack) {
            if (!BeginTable(input ? "params" : "laws", input ? 3 : 4, ImGuiTableFlags_RowBg))
                continue;
            TableSetupColumn("物理量", ImGuiTableColumnFlags_WidthStretch);
            TableSetupColumn("数值   /   SI", ImGuiTableColumnFlags_WidthFixed, values);
            TableSetupColumn("单位", ImGuiTableColumnFlags_WidthFixed, units);
            if (!input)
                TableSetupColumn("对比基准", ImGuiTableColumnFlags_WidthFixed, changes);
            TableHeadersRow();
        }
        for (auto &[key, v] : entries.items()) {
            auto &f = c.fields.at(key);
            auto &current = world.at(f.section()).at(key);
            bool changed = current != project.reference.at(f.section()).at(key);
            bool error = hasError(report, key);
            string id = "v:" + key, name = key + "   " + f.name, value = valueText(f),
                   diff = compared(f);
            if (!stack) {
                TableNextRow();
                TableSetColumnIndex(0);
            }
            auto p = GetCursorScreenPos();
            float h = stack ? GetTextLineHeight() * 2 + em(.35f) : 0;
            if (error || changed)
                PushStyleColor(ImGuiCol_Text, error ? red : gold);
            if (Selectable(name.c_str(), selected == id, stack ? 0 : ImGuiSelectableFlags_SpanAllColumns,
                           {0, h}))
                visitNode(*this, id);
            if (error || changed)
                PopStyleColor();
            if (IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
                BeginTooltip();
                PushTextWrapPos(em(28));
                wrap(name + "    " + unit(f));
                if (!input)
                    wrap(key + " = " + current.get<string>());
                if (input || report.ok)
                    badge(input ? current.dump() : format(report.values.at(key), 17));
                for (auto &i : report.issues)
                    if (i.key == key)
                        coloredWrap(i.level == "error" ? red : gold, i.message);
                PopTextWrapPos();
                EndTooltip();
            }
            ImVec4 tint = input ? GetStyleColorVec4(ImGuiCol_Text) : report.ok ? blue : muted;
            if (stack) {
                auto *dl = GetWindowDrawList();
                p.y += GetTextLineHeight() + em(.2f);
                dl->AddText(p, GetColorU32(tint), (value + "    " + unit(f)).c_str());
                if (!diff.empty() && diff != "—")
                    dl->AddText({p.x + available - width(diff), p.y}, GetColorU32(gold), diff.c_str());
            } else {
                TableSetColumnIndex(1);
                color(tint, value);
                TableSetColumnIndex(2);
                color(muted, unit(f));
                if (!input) {
                    TableSetColumnIndex(3);
                    color(diff == "—" ? muted : gold, diff);
                }
            }
        }
        if (!stack)
            EndTable();
    }
    EndChild();
}

void Desktop::inspector() {
    auto n = graph.nodes.at(selected);
    if (selectionChanged(selected))
        SetScrollY(0);
    PushID(selected.c_str());
    color(muted, n.kind == "input"   ? "输入参数"
                 : n.kind == "law"   ? "物理公式"
                 : n.kind == "note"  ? "个人笔记"
                 : n.kind == "model" ? "物理模型"
                                     : "结构节点");
    PushFont(nullptr, 21);
    wrap(n.name);
    PopFont();
    if (selected[0] == 'v') {
        auto &f = project.catalog.fields.at(n.key);
        color(blue, n.key + "     /     " + unit(f));
        auto &ref = project.reference.at(f.section()).at(n.key);
        string applied = fieldText(*this, f);
        if (!f.input) {
            if (report.ok) {
                string full = format(report.values.at(n.key), 17);
                badge(full);
                if (IsItemHovered())
                    SetTooltip("点击复制结果");
                if (IsItemClicked())
                    SetClipboardText(full.c_str());
            } else
                color(muted, "计算结果已暂停");
            coloredWrap(muted, "基准结果    " + format(base.values.at(n.key), 12));
            wrap(n.key + " = " + applied);
        }
        for (auto &i : report.issues)
            if (i.key == n.key)
                coloredWrap(i.level == "error" ? red : gold, i.message);

        bool error = hasError(report, n.key);
        if (error) {
            PushStyleColor(ImGuiCol_Border, red);
            PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1);
        }
        SetNextItemWidth(-1);
        bool enter = InputText("##edit", &edit, ImGuiInputTextFlags_EnterReturnsTrue);
        if (error) {
            PopStyleVar();
            PopStyleColor();
        }
        bool dirty = edit != applied;
        Json candidate = edit;
        bool valid = true;
        if (f.input) {
            try {
                candidate = decimal(edit);
            } catch (const exception &e) {
                valid = false;
                coloredWrap(red, e.what());
            }
            if (valid)
                coloredWrap(muted, "支持科学计数法，如 6.371e6");
        } else if (dirty)
            coloredWrap(gold, "草稿    " + edit);
        else
            coloredWrap(muted, "可用 pi、sqrt、ln、exp，乘号写 *");
        auto submit = [&](const Json &value) {
            // Applying a formula refreshes the graph, but its note draft
            // still belongs to the same node.
            auto draft = note;
            editField(f, value);
            note = std::move(draft);
        };
        BeginDisabled(!dirty || !valid);
        bool apply = button(dirty ? "应用修改" : "已应用", true);
        EndDisabled();
        if (valid && dirty && (apply || enter))
            submit(candidate);
        SameLine();
        if (button("恢复该项"))
            submit(ref);
        if (dirty && button("放弃草稿"))
            edit = fieldText(*this, f);
        coloredWrap(muted, "基准    " + (f.input ? ref.dump() : ref.get<string>()));
    } else if (!n.group.empty()) {
        wrap(project.catalog.groups.at(n.group).at("note"));
        if (button("打开模型") &&
            visitNode(*this, "v:" + project.catalog.groups.at(n.group).at("inputs").begin().key()))
            atlas = false;
    }
    Separator();
    for (bool incoming : {true, false}) {
        bool first = true;
        PushID(incoming ? 1 : 0);
        for (auto &e : graph.edges) {
            if ((incoming ? e.to : e.from) != n.id || e.kind == "manual" || (!atlas && e.kind != "dep"))
                continue;
            if (first) {
                color(muted, n.id[0] == 'v'
                                 ? (incoming ? (atlas ? "所属模型与直接依赖" : "直接依赖") : "直接影响")
                                 : (incoming ? "上级结构" : "下级节点"));
                first = false;
            }
            auto &target = graph.nodes.at(incoming ? e.from : e.to);
            string info = label(target);
            if (target.kind == "law" && report.ok)
                info += "    " + format(report.values.at(target.key), 6);
            if (Selectable((info + "##" + target.id).c_str()))
                visitNode(*this, target.id);
            if (IsItemHovered())
                SetTooltip("%s", info.c_str());
        }
        PopID();
    }
    if (selected == n.id) {
        if (atlas)
            notes(n);
        else if (button("在图谱中查看", false, -1)) {
            atlas = true;
            view = 2;
            layoutDirty = true;
        }
    }
    PopID();
}
void Desktop::notes(const Node &n) {
    Separator();
    color(noteChanged(*this) ? gold : muted,
          noteChanged(*this) ? "个人笔记    ·    未保存" : "个人笔记");
    if (n.kind == "note") {
        SetNextItemWidth(-1);
        InputText("##title", &title);
    }
    InputTextMultiline("##body", &note, {-1, em(5)});
    BeginDisabled(!noteChanged(*this));
    if (button("保存笔记")) {
        auto data = extras;
        auto &entry = data["notes"][n.id];
        entry["text"] = note;
        if (n.kind == "note")
            entry["title"] = title;
        saveGraph(data);
    }
    EndDisabled();
    SameLine();
    if (button("新建笔记"))
        OpenPopup("新建笔记");
    if (BeginPopup("新建笔记")) {
        InputTextWithHint("##new", "标题", &newTitle);
        if (button("创建并关联") && discardDraft(*this)) {
            auto data = extras;
            string id = "n:" + timestamp();
            data["notes"][id] = {{"title", newTitle}, {"text", ""}};
            data["links"].push_back({n.id, id});
            saveGraph(data);
            if (graph.nodes.count(id)) {
                select(id);
                newTitle.clear();
            }
            CloseCurrentPopup();
        }
        EndPopup();
    }
    if (n.kind == "note") {
        SameLine();
        if (button("删除") && MessageBoxW(hwnd, L"删除这篇笔记和相关连线？", L"个人笔记",
                                          MB_YESNO | MB_DEFBUTTON2) == IDYES) {
            auto data = extras;
            data["notes"].erase(n.id);
            data["pins"].erase(n.id);
            auto &links = data["links"];
            for (size_t i = links.size(); i > 0; --i)
                if (links[i - 1][0] == n.id || links[i - 1][1] == n.id)
                    links.erase(i - 1);
            saveGraph(data);
            select("s:universe");
            return;
        }
    }
    if (extras.at("pins").contains(n.id) && button("取消固定")) {
        auto data = extras;
        data["pins"].erase(n.id);
        saveGraph(data);
    }
    color(muted, "手动关联");
    SetNextItemWidth(-1);
    string add;
    if (BeginCombo("##link", "添加关联…")) {
        set<string> linked{n.id};
        for (auto &edge : graph.edges)
            if (edge.kind == "manual") {
                if (edge.to == n.id)
                    linked.insert(edge.from);
                if (edge.from == n.id)
                    linked.insert(edge.to);
            }
        for (auto &[id, other] : graph.nodes)
            if (!linked.count(id) && Selectable((label(other) + "##" + id).c_str()))
                add = id;
        EndCombo();
    }
    if (!add.empty()) {
        auto data = extras;
        data["links"].push_back({n.id, add});
        saveGraph(data);
    }
    auto &links = extras.at("links");
    for (size_t i = 0; i < links.size(); ++i) {
        auto &link = links[i];
        if (link[0] != n.id && link[1] != n.id)
            continue;
        string other = link[link[0] == n.id ? 1 : 0];
        if (button("解除##" + other)) {
            auto data = extras;
            data["links"].erase(i);
            saveGraph(data);
            break;
        }
        SameLine();
        if (Selectable((label(graph.nodes.at(other)) + "##manual" + other).c_str()))
            visitNode(*this, other);
    }
}
namespace {
ImVec2 plus2(ImVec2 a, ImVec2 b) {
    return {a.x + b.x, a.y + b.y};
}
ImVec2 scale2(ImVec2 a, float k) {
    return {a.x * k, a.y * k};
}
ImVec2 diff2(ImVec2 a, ImVec2 b) {
    return {a.x - b.x, a.y - b.y};
}
float length2(ImVec2 a) {
    return hypotf(a.x, a.y);
}
ImVec4 tone(const Node &n) {
    return n.kind == "input"   ? mint
           : n.kind == "law"   ? blue
           : n.kind == "model" ? gold
           : n.kind == "note"  ? ImVec4(.98f, .57f, .82f, 1)
                               : muted;
}
} // namespace
// Place each subtree in a sector proportional to its leaf count. Dependency
// views use a separate breadth-first layout so cycles cannot inflate depth.
void Desktop::layout() {
    layoutDirty = false;
    positions.clear();
    pan = {};
    zoom = 1;
    auto size = GetContentRegionAvail();
    float radius = min(size.x, size.y) * .43f;
    if (view >= 2) {
        auto d = graph.distances(selected,
                                 view == 5   ? "in"
                                 : view == 6 ? "out"
                                             : "both",
                                 view <= 4 ? view - 1 : 400);
        map<int, vector<string>> rows;
        for (auto &[id, level] : d)
            rows[level].push_back(id);
        int last = rows.rbegin()->first;
        for (auto &[level, ids] : rows) {
            int count = (int)ids.size();
            for (int i = 0; i < count; ++i) {
                if (view >= 5) {
                    float x = (level - last * .5f) * (size.x - em(6)) / max(last, 1);
                    positions[ids[i]] = {view == 5 ? -x : x,
                                         (i - (count - 1) * .5f) * (size.y - em(4)) / max(count, 1)};
                } else {
                    float angle = 2 * pi * i / count + .35f * level;
                    positions[ids[i]] =
                        scale2({cosf(angle), sinf(angle)}, radius * level / max(1, last));
                }
            }
        }
        return;
    }
    map<string, vector<string>> children;
    for (auto &e : graph.edges)
        if (e.kind == "tree" || (view == 0 && e.kind == "member"))
            children[e.from].push_back(e.to);
    for (auto &[id, n] : graph.nodes)
        if (n.kind == "note")
            children["s:universe"].push_back(id);
    map<string, int> leaves;
    int depth = 1;
    function<int(string, int)> count = [&](string id, int level) {
        depth = max(depth, level);
        int total = 0;
        for (auto &child : children[id])
            total += count(child, level + 1);
        return leaves[id] = max(1, total);
    };
    count("s:universe", 0);
    function<void(string, int, float, float)> place = [&](string id, int level, float start, float arc) {
        float theta = start + arc / 2;
        float r = children[id].empty() ? 1.f : float(level) / depth;
        positions[id] = {cosf(theta) * size.x * .425f * r, sinf(theta) * size.y * .425f * r};
        for (auto &child : children[id]) {
            float span = arc * leaves[child] / leaves[id];
            place(child, level + 1, start, span);
            start += span;
        }
    };
    place("s:universe", 0, -pi / 2, 2 * pi);
    for (auto &[id, xy] : extras.at("pins").items())
        if (positions.count(id))
            positions[id] = {xy.at(0), xy.at(1)};
}
void Desktop::network() {
    SetNextItemWidth(em(7.3f));
    if (Combo("##view", &view, "全局\0结构\0局部一层\0局部两层\0局部三层\0全部上游\0全部下游\0"))
        layoutDirty = true;
    SameLine();
    if (Shortcut(ImGuiMod_Ctrl | ImGuiKey_F, ImGuiInputFlags_RouteGlobal))
        SetKeyboardFocusHere();
    SetNextItemWidth(em(10));
    bool enter =
        InputTextWithHint("##search", "搜索  Ctrl+F", &search,
                          ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (IsItemHovered())
        SetTooltip("符号区分大小写，可搜索名称、笔记内容");
    SameLine();
    string focus;
    if (!search.empty()) {
        vector<pair<int, string>> matches;
        auto &notes = extras.at("notes");
        for (auto &[id, n] : graph.nodes) {
            int rank = -1;
            if (n.key == search)
                rank = id[0] == 'v' ? 0 : 1;
            else if (n.name == search)
                rank = 2;
            else if (label(n).find(search) != string::npos)
                rank = 3;
            else if (notes.contains(id) &&
                     notes.at(id).at("text").get_ref<const string &>().find(search) != string::npos)
                rank = 4;
            if (rank >= 0)
                matches.emplace_back(rank, id);
        }
        sort(matches.begin(), matches.end());
        BeginDisabled(matches.empty());
        if ((button("定位") || enter) && !matches.empty())
            focus = matches.front().second;
        SameLine();
        SetNextItemWidth(em(5.3f));
        string summary = matches.empty() ? "无匹配" : to_string(matches.size()) + " 项";
        SetNextWindowSizeConstraints({em(17), 0}, {em(26), em(18)});
        if (BeginCombo("##matches", summary.c_str())) {
            for (auto &[rank, id] : matches) {
                auto &n = graph.nodes.at(id);
                if (Selectable((label(n) + "##" + id).c_str(), id == selected))
                    focus = id;
            }
            EndCombo();
        }
        EndDisabled();
        SameLine();
    }
    if (button("居中"))
        layoutDirty = true;
    SameLine();
    BeginDisabled(extras.at("pins").empty());
    if (button("重排")) {
        auto data = extras;
        data["pins"] = Json::object();
        saveGraph(data);
    }
    EndDisabled();
    if (IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        SetTooltip("清除全部固定位置");
    bool compact = GetContentRegionAvail().x < em(45);
    auto exportButton = [&]() {
        if (button("导出笔记库")) {
            try {
                auto path = project.root / ("Genesis-Obsidian-" + timestamp());
                exportVault(path, graph, project.catalog, world, extras, report);
                message = "已导出至 " + path.u8string();
            } catch (const exception &e) {
                message = e.what();
            }
        }
    };
    if (!compact) {
        SameLine();
        exportButton();
    }
    if (!focus.empty() && !visitNode(*this, focus))
        focus.clear();
    color(muted, "结构");
    SameLine();
    color(gold, "模型");
    SameLine();
    badge("参数");
    SameLine();
    color(blue, "公式");
    SameLine();
    color(muted,
          to_string(graph.nodes.size()) + " 个节点  /  " + to_string(graph.edges.size()) + " 条关系");
    if (compact) {
        SameLine(0, em(1.5f));
        exportButton();
    } else if (GetContentRegionAvail().x > em(49)) {
        SameLine();
        color(muted, "双击看局部 · 滚轮缩放 · 拖动平移");
    }
    auto size = GetContentRegionAvail();
    if (size.x < 10 || size.y < 10)
        return;
    if (size.x != canvasSize.x || size.y != canvasSize.y) {
        canvasSize = size;
        layoutDirty = true;
    }
    if (layoutDirty)
        layout();
    if (!focus.empty() && positions.count(focus))
        pan = scale2(positions.at(focus), -zoom);
    auto pos = GetCursorScreenPos(), center = plus2(pos, scale2(size, .5f));
    InvisibleButton("canvas", size);
    auto &io = GetIO();
    auto mouse = io.MousePos;
    if (IsItemHovered() && io.MouseWheel != 0) {
        float next = clamp(zoom * powf(1.15f, io.MouseWheel), .25f, 10.f);
        auto focusPoint = diff2(mouse, center);
        pan = diff2(focusPoint, scale2(diff2(focusPoint, pan), next / zoom));
        zoom = next;
    }
    if (IsItemActive() && IsMouseDragging(0)) {
        if (drag.empty())
            pan = plus2(pan, io.MouseDelta);
        else if (positions.count(drag))
            positions[drag] = plus2(positions.at(drag), scale2(io.MouseDelta, 1 / zoom));
    }
    auto screen = [&](const string &id) {
        return plus2(plus2(center, pan), scale2(positions.at(id), zoom));
    };
    string hover;
    float closest = em(.8f);
    if (IsItemHovered())
        for (auto &[id, p] : positions) {
            float distance = length2(diff2(screen(id), mouse));
            if (distance < closest) {
                closest = distance;
                hover = id;
            }
        }

    auto *dl = GetWindowDrawList();
    dl->PushClipRect(pos, plus2(pos, size), true);
    dl->AddRectFilled(pos, plus2(pos, size), IM_COL32(11, 18, 30, 255), 7);
    set<string> neighbors;
    for (auto &e : graph.edges) {
        if (!positions.count(e.from) || !positions.count(e.to))
            continue;
        auto a = screen(e.from), b = screen(e.to);
        bool lit = e.from == selected || e.to == selected;
        if (lit)
            neighbors.insert(e.from == selected ? e.to : e.from);
        auto col = GetColorU32(e.kind == "dep"      ? blue
                               : e.kind == "manual" ? ImVec4(1, .48f, .7f, 1)
                                                    : muted);
        if (!lit)
            col = (col & 0x00ffffff) | 0x46000000;
        dl->AddLine(a, b, col, lit ? 2.f : 1.f);
        float len = length2(diff2(b, a));
        if ((lit || view >= 5) && e.kind == "dep" && len > em(1.5f)) {
            auto u = scale2(diff2(b, a), 1 / len);
            auto tip = diff2(b, scale2(u, em(.55f))), tail = diff2(tip, scale2(u, em(.55f)));
            auto normal = scale2({-u.y, u.x}, em(.22f));
            dl->AddTriangleFilled(tip, plus2(tail, normal), diff2(tail, normal), col);
        }
    }
    vector<string> labels;
    for (auto &[id, xy] : positions) {
        auto &n = graph.nodes.at(id);
        auto p = screen(id);
        float r = em(id[0] == 'v' ? .27f : .4f);
        bool error = any_of(report.issues.begin(), report.issues.end(),
                            [&](auto &i) { return id == "v:" + i.key && i.level == "error"; });
        dl->AddCircleFilled(p, r, GetColorU32(error ? red : tone(n)));
        if (id == selected || id == hover)
            dl->AddCircle(p, r + 5, IM_COL32_WHITE, 24, 2);
        if (id[0] == 'v' && view < 2 && zoom < 1.6f && id != selected && id != hover &&
            !neighbors.count(id))
            continue;
        labels.push_back(id);
    }
    // Reserve space for the selected label and its immediate dependencies first.
    auto priority = [&](const string &id) {
        return id == selected                       ? 4
               : id == hover                        ? 3
               : neighbors.count(id)                ? 2
               : graph.nodes.at(id).kind == "model" ? 1
                                                    : 0;
    };
    stable_sort(labels.begin(), labels.end(),
                [&](const string &a, const string &b) { return priority(a) > priority(b); });
    vector<pair<ImVec2, ImVec2>> occupied;
    for (auto &id : labels) {
        auto &n = graph.nodes.at(id);
        auto p = screen(id);
        string s = id[0] == 'v' ? n.key : n.name;
        auto t = CalcTextSize(s.c_str());
        auto gap = em(.8f);
        for (auto offset : vector<ImVec2>{
                 {-t.x / 2, gap}, {-t.x / 2, -gap - t.y}, {gap, -t.y / 2}, {-gap - t.x, -t.y / 2}}) {
            auto q = plus2(p, offset);
            auto lo = diff2(q, {3, 2}), hi = plus2(q, plus2(t, {3, 2}));
            if (lo.x < pos.x || lo.y < pos.y || hi.x > pos.x + size.x || hi.y > pos.y + size.y)
                continue;
            bool blocked = false;
            for (auto &[a, b] : occupied)
                if (lo.x < b.x && hi.x > a.x && lo.y < b.y && hi.y > a.y) {
                    blocked = true;
                    break;
                }
            if (!blocked)
                for (auto &[k, point] : positions) {
                    auto v = plus2(plus2(center, pan), scale2(point, zoom));
                    if (v.x >= lo.x - 4 && v.x <= hi.x + 4 && v.y >= lo.y - 4 && v.y <= hi.y + 4) {
                        blocked = true;
                        break;
                    }
                }
            if (blocked)
                continue;
            occupied.emplace_back(lo, hi);
            if (IsItemHovered() && hover.empty() && IsMouseHoveringRect(lo, hi))
                hover = id;
            dl->AddRectFilled(lo, hi, IM_COL32(11, 18, 30, 210), 3);
            dl->AddText(q, GetColorU32(ImGuiCol_Text), s.c_str());
            break;
        }
    }
    dl->PopClipRect();
    // Click labels as well as dots. Defer selection until release so a drag
    // can pin a node without resetting the inspector or losing its draft.
    if (IsItemActivated())
        drag = hover;
    if (IsItemDeactivated()) {
        if (!drag.empty() && positions.count(drag)) {
            bool moved = io.MouseDragMaxDistanceSqr[0] >= io.MouseDragThreshold * io.MouseDragThreshold;
            if (moved && view < 2) {
                auto data = extras;
                auto xy = positions.at(drag);
                data["pins"][drag] = {xy.x, xy.y};
                saveGraph(data);
                layoutDirty = false;
            } else if (!moved && drag == hover)
                visitNode(*this, drag);
        }
        drag.clear();
    }
    if (!hover.empty()) {
        SetMouseCursor(ImGuiMouseCursor_Hand);
        if (IsMouseDoubleClicked(0) && visitNode(*this, hover)) {
            view = 2;
            layoutDirty = true;
            drag.clear();
        }
        auto &n = graph.nodes.at(hover);
        string info = label(n);
        if (n.kind == "input" || n.kind == "law") {
            auto &f = project.catalog.fields.at(n.key);
            if (f.input || report.ok)
                info += "\n" + (f.input ? fieldText(*this, f) : format(report.values.at(n.key), 12)) +
                        "  " + unit(f);
        }
        SetTooltip("%s", info.c_str());
    } else if (IsItemActive())
        SetMouseCursor(ImGuiMouseCursor_ResizeAll);
}

void Desktop::draw() {
    auto size = GetIO().DisplaySize;
    SetNextWindowPos({0, 0});
    SetNextWindowSize(size);
    Begin("Genesis", nullptr,
          ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
              ImGuiWindowFlags_NoBringToFrontOnFocus);
    toolbar();
    if (evolving) {
        orbit.draw(*this);
    } else {
        float bottom = report.issues.empty() ? em(1.8f) : em(5.6f);
        BeginChild("workspace", {-em(18.7f), -bottom});
        if (atlas)
            network();
        else
            lab();
        EndChild();
        SameLine();
        BeginChild("info", {0, -bottom}, ImGuiChildFlags_Borders);
        inspector();
        EndChild();
        BeginChild("status");
        size_t changes = 0;
        for (auto &[k, f] : project.catalog.fields)
            if (world.at(f.section()).at(k) != project.reference.at(f.section()).at(k))
                ++changes;
        color(report.ok ? mint : red,
              report.ok ? "检查通过    /    " + to_string(report.values.size()) + " 条公式已计算"
                        : "检查失败    /    结果暂停显示");
        SameLine();
        color(muted, to_string(changes) + " 项改动    ·    " + to_string(report.issues.size()) +
                         " 条诊断" + (world == saved ? "" : "    ·    尚未导出"));
        for (auto &i : report.issues) {
            PushID(&i);
            if (SmallButton(i.key.c_str()) && project.catalog.fields.count(i.key))
                visitNode(*this, "v:" + i.key);
            SameLine();
            PushStyleColor(ImGuiCol_Text, i.level == "error" ? red : gold);
            wrap(i.message);
            PopStyleColor();
            PopID();
        }
        EndChild();
    }
    if (!message.empty()) {
        MessageBoxW(hwnd, wide(message).c_str(), L"创世录", MB_OK | MB_ICONINFORMATION);
        message.clear();
    }
    End();
}
void Desktop::smoke(int step) {
    evolving = step < 8;
    if (evolving) {
        orbit.smoke(step, project.reference);
        return;
    }
    step -= 8;
    if (step == 0) {
        replace(project.reference);
        if (!report.ok)
            throw runtime_error("baseline");
    }
    if (step == 1) {
        editField(project.catalog.fields.at("R"),
                  2 * project.reference.at("parameters").at("R").get<double>());
        if (abs(report.values.at("g") * 4 / base.values.at("g") - 1) > 1e-12)
            throw runtime_error("scaling");
    }
    if (step == 2) {
        select("v:g");
        editField(project.catalog.fields.at("g"), "G*M/R");
        if (report.ok)
            throw runtime_error("dimension");
    }
    if (step == 3)
        replace(project.reference);
    if (step >= 4) {
        atlas = true;
        view = (step - 4) % 7;
        select(step == 11 ? "s:universe" : "v:G");
    }
}
} // namespace genesis
