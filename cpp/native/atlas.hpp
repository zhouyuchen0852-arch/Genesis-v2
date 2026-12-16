#pragma once
#include "engine.hpp"
namespace genesis {
struct Node {
    string id, name, kind, group, key;
};
struct Edge {
    string from, to, kind;
};
struct Graph {
    std::map<string, Node> nodes;
    vector<Edge> edges;
    std::map<string, int> distances(const string &start, const string &direction = "both",
                                    int depth = 400) const;
};
Json blankGraph();
vector<string> checkTree(const Catalog &, const Json &);
Graph createGraph(const Catalog &, const Json &tree, const Json &world, const Json &extras);
void exportVault(const fs::path &, const Graph &, const Catalog &, const Json &world, const Json &extras,
                 const Report &);
struct Project {
    fs::path root;
    Catalog catalog;
    Json tree, reference;
    explicit Project(const fs::path &executable);
    Json loadWorld(const fs::path &file, Json &extras) const;
};
} // namespace genesis
