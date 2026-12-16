#pragma once
#include "math.hpp"
#include "third_party/json.hpp"
#include <filesystem>
#include <map>
#include <set>
namespace genesis {
namespace fs = std::filesystem;
using std::string;
using std::vector;
using Json = nlohmann::ordered_json;
Json read(const fs::path &file);
void write(const fs::path &file, const string &text);
string format(double n, int precision = 10);
struct Field {
    string key, name, unit, group;
    bool input;
    Dim dimension;
    const char *section() const { return input ? "parameters" : "laws"; }
};
struct Catalog {
    Json groups;
    std::map<string, Field> fields;
    vector<string> inputs, outputs;
    explicit Catalog(const Json &data);
};
struct Issue {
    string key, level, message;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Issue, key, level, message)
struct Report {
    bool ok = true;
    vector<Issue> issues;
    std::map<string, double> values;
    std::map<string, vector<string>> deps;
    void error(const string &k, const string &msg) {
        ok = false;
        issues.push_back({k, "error", msg});
    }
    void warn(const string &k, const string &msg) { issues.push_back({k, "warning", msg}); }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Report, ok, issues, values, deps)
vector<string> checkShape(const Catalog &, const Json &);
Report run(const Catalog &, const Json &config, const Json &reference);
} // namespace genesis
