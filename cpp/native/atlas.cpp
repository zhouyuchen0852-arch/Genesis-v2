#include "atlas.hpp"
#include <algorithm>
#include <queue>
namespace genesis {
using namespace std;
static bool named(const Json &j) {
    return j.is_string() && j.get_ref<const string &>().find_first_not_of(" \t\r\n") != string::npos;
}
vector<string> checkTree(const Catalog &c, const Json &tree) {
    if (!tree.is_object())
        return {"结构应为节点对象"};
    vector<string> errors;
    if (!tree.contains("universe") || !tree.at("universe").contains("parent") ||
        !tree.at("universe").at("parent").is_null())
        errors.push_back("根节点须为 universe 且 parent 为 null");
    set<string> models;
    for (auto &[id, n] : tree.items()) {
        if (id.empty() || id[0] < 'a' || id[0] > 'z' ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != string::npos ||
            !n.is_object()) {
            errors.push_back(id + " 节点格式错误");
            continue;
        }
        if (!n.contains("name") || !named(n.at("name")))
            errors.push_back(id + " 缺少名称");
        for (auto &[k, v] : n.items())
            if (k != "parent" && k != "name" && k != "model")
                errors.push_back(id + " 未知属性 " + k);
        if (n.contains("model")) {
            if (!n.at("model").is_string() || !c.groups.contains(n.at("model").get<string>()))
                errors.push_back(id + " 模型不存在");
            else if (!models.insert(n.at("model")).second)
                errors.push_back(id + " 模型重复挂载");
        }
        set<string> path;
        for (string p = id; p != "universe";) {
            if (!path.insert(p).second) {
                errors.push_back(id + " 层级循环引用");
                break;
            }
            auto &a = tree.at(p);
            if (!a.contains("parent") || !a.at("parent").is_string() ||
                !tree.contains(a.at("parent").get<string>())) {
                errors.push_back(id + " 父节点无效");
                break;
            }
            p = a.at("parent").get<string>();
        }
    }
    for (auto &[k, g] : c.groups.items())
        if (!models.count(k))
            errors.push_back(k + " 模型未挂载");
    return errors;
}
Json blankGraph() {
    return {{"notes", Json::object()}, {"links", Json::array()}, {"pins", Json::object()}};
}
static size_t length16(const string &s) {
    size_t len = 0;
    for (unsigned char c : s)
        if ((c & 0xc0) != 0x80)
            len += 1 + (c >= 0xf0);
    return len;
}
Graph createGraph(const Catalog &c, const Json &tree, const Json &world, const Json &extras) {
    Graph g;
    for (auto &[k, n] : tree.items()) {
        string id = "s:" + k, group = n.value("model", "");
        g.nodes[id] = {id, n.at("name"), group.empty() ? "branch" : "model", group, k};
        if (!n.at("parent").is_null())
            g.edges.push_back({"s:" + n.at("parent").get<string>(), id, "tree"});
        if (group.empty())
            continue;
        for (auto &[key, f] : c.fields)
            if (f.group == group) {
                string v = "v:" + key;
                g.nodes[v] = {v, f.name, f.input ? "input" : "law", group, key};
                g.edges.push_back({id, v, "member"});
            }
    }
    for (auto &[k, expr] : world.at("laws").items()) {
        auto tokens = tokenize(expr);
        set<string> seen;
        for (size_t i = 0; i < tokens.size(); ++i) {
            auto &t = tokens[i];
            if (c.fields.count(t) && (i + 1 == tokens.size() || tokens[i + 1] != "(") &&
                seen.insert(t).second)
                g.edges.push_back({"v:" + t, "v:" + k, "dep"});
        }
    }
    if (!extras.at("notes").is_object() || !extras.at("links").is_array() ||
        !extras.at("pins").is_object())
        throw runtime_error("缺少笔记、连线或位置数据");
    for (auto &[id, n] : extras.at("notes").items()) {
        if (!n.contains("text") || !n.at("text").is_string() || length16(n.at("text")) > 4000)
            throw runtime_error("笔记正文格式不正确或超过 4000 字");
        if (id.rfind("n:", 0) == 0 && id.size() > 2 && id.size() <= 52 &&
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-", 2) == string::npos) {
            if (!n.contains("title") || !named(n.at("title")) || length16(n.at("title")) > 50)
                throw runtime_error("笔记标题不正确或超过 50 字");
            g.nodes[id] = {id, n.at("title"), "note", "", id.substr(2)};
        } else if (!g.nodes.count(id))
            throw runtime_error("笔记对应的节点不存在");
    }
    if (g.nodes.size() > 400 || extras.at("links").size() > 1500)
        throw runtime_error("超出本地图谱规模上限");
    set<pair<string, string>> links;
    for (auto &pair : extras.at("links")) {
        if (!pair.is_array() || pair.size() != 2)
            throw runtime_error("关联格式无效");
        string a = pair.at(0), b = pair.at(1);
        if (!g.nodes.count(a) || !g.nodes.count(b) || a == b)
            throw runtime_error("关联不存在或指向自身");
        if (!links.insert(minmax(a, b)).second)
            throw runtime_error("关联重复");
        g.edges.push_back({a, b, "manual"});
    }
    for (auto &[id, xy] : extras.at("pins").items()) {
        if (!g.nodes.count(id) || !xy.is_array() || xy.size() != 2)
            throw runtime_error("固定位置无效");
        for (auto &v : xy)
            if (!v.is_number() || !(abs(v.get<double>()) <= 1e5))
                throw runtime_error("固定位置无效");
    }
    return g;
}
map<string, int> Graph::distances(const string &start, const string &dir, int depth) const {
    map<string, int> dist{{start, 0}};
    queue<string> todo;
    todo.push(start);
    while (!todo.empty()) {
        auto u = todo.front();
        todo.pop();
        if (dist.at(u) >= depth)
            continue;
        for (auto &e : edges) {
            if (dir != "both" && e.kind != "dep")
                continue;
            string v;
            if (e.from == u && dir != "in")
                v = e.to;
            else if (e.to == u && dir != "out")
                v = e.from;
            if (!v.empty() && dist.emplace(v, dist.at(u) + 1).second)
                todo.push(v);
        }
    }
    return dist;
}
Project::Project(const fs::path &executable)
    : root(fs::absolute(executable).parent_path().parent_path()),
      catalog(read(root / "native/catalog.json")), tree(read(root / "structure.json")),
      reference(read(root / "test/reference.json")) {
    auto problems = checkShape(catalog, reference);
    if (!problems.empty())
        throw runtime_error("基准配置 " + problems.front());
    auto base = run(catalog, reference, reference);
    if (!base.ok)
        throw runtime_error("基准物理检查失败 " + base.issues.front().message);
}
Json Project::loadWorld(const fs::path &file, Json &extras) const {
    auto data = read(file);
    bool archive = data.is_object() && data.value("format", "") == "genesis-atlas-1";
    auto world = archive ? data.at("world") : data;
    auto errors = checkShape(catalog, world);
    if (!errors.empty())
        throw runtime_error(errors.front());
    auto graph = archive ? data.at("graph") : extras;
    createGraph(catalog, tree, world, graph);
    extras = graph;
    return world;
}
void exportVault(const fs::path &dir, const Graph &g, const Catalog &c, const Json &w,
                 const Json &extras, const Report &r) {
    if (!fs::create_directory(dir))
        throw runtime_error("导出目录已存在");
    map<string, string> folders = {{"model", "02 物理模型"},
                                   {"branch", "01 世界结构"},
                                   {"input", "03 参数"},
                                   {"law", "04 公式"},
                                   {"note", "05 笔记"}};
    map<string, string> names;
    int index = 0;
    for (auto &[id, n] : g.nodes) {
        string title = n.name;
        for (char &ch : title)
            if ((unsigned char)ch < 32 || string("\\/:*?\"<>|[]#^").find(ch) != string::npos)
                ch = ' ';
        if (id[0] == 'v')
            title += " · " + n.key;
        if (title.size() > 180) {
            size_t cut = 180;
            while ((title[cut] & 0xc0) == 0x80)
                --cut;
            title.resize(cut);
        }
        names[id] = to_string(++index) + " " + title;
    }
    for (auto &[id, n] : g.nodes) {
        auto path = dir / fs::u8path(folders.at(n.kind));
        fs::create_directories(path);
        string text = "# " + names[id] + "\n";
        if (n.kind == "model")
            text += "\n" + c.groups.at(n.group).at("note").get<string>() + "\n";
        if (id[0] == 'v') {
            const auto &f = c.fields.at(n.key);
            if (!f.input) {
                auto law = w.at("laws").at(n.key).get<string>();
                replace(law.begin(), law.end(), '\n', ' ');
                text += "\n    " + n.key + " = " + law + "\n";
            }
            text += "\n" +
                    (f.input ? w.at("parameters").at(n.key).dump()
                     : r.ok  ? format(r.values.at(n.key), 17)
                             : "配置有错误，暂停显示") +
                    " " + f.unit + "\n";
            for (auto &i : r.issues)
                if (i.key == n.key)
                    text += "\n> " + i.message + "\n";
        }
        for (auto &e : g.edges)
            if (e.from == id || e.to == id) {
                bool incoming = e.to == id;
                string label = e.kind == "manual" ? "手动关联"
                               : e.kind == "dep"  ? (incoming ? "直接依赖" : "直接影响")
                               : e.kind == "tree" ? (incoming ? "上级结构" : "下级结构")
                                                  : (incoming ? "所属模型" : "参数与公式");
                text += "\n- " + label + " [[" + names.at(incoming ? e.from : e.to) + "]]";
            }
        if (extras.at("notes").contains(id)) {
            text += "\n\n## 节点笔记\n\n";
            istringstream in(extras.at("notes").at(id).at("text").get<string>());
            for (string line; getline(in, line);)
                text += "    " + line + "\n";
        }
        write(path / fs::u8path(names[id] + ".md"), text);
    }
}
} // namespace genesis
