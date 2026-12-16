#pragma once
#include "atlas.hpp"
#include "imgui.h"
#include "orbit_view.hpp"
#include <windows.h>
namespace genesis {
struct Desktop {
    HWND hwnd;
    Project project;
    Json world, extras = blankGraph(), saved;
    vector<Json> history;
    Report base, report;
    Graph graph;
    string active = "planet", selected = "v:R", edit, search, note, title, newTitle, message;
    bool atlas = false, localWritable = true;
    bool evolving = true;
    OrbitView orbit;
    int view = 0;
    bool layoutDirty = true;
    float zoom = 1;
    ImVec2 pan{}, canvasSize{};
    std::map<string, ImVec2> positions;
    string drag;
    Desktop(HWND handle, const fs::path &exe);
    bool canClose() const;
    void draw();
    void refresh();
    void select(const string &id);
    void replace(Json next);
    void saveGraph(Json next);
    void editField(const Field &f, Json value);
    void toolbar();
    void lab();
    void inspector();
    void notes(const Node &n);
    void network();
    void layout();
    void open();
    void save(bool archive);
    void smoke(int step);
};
std::wstring wide(const string &text);
fs::path choose(HWND hwnd, bool save, bool archive = false, const wchar_t *filename = nullptr);
void atomicWrite(const fs::path &path, const Json &data);
} // namespace genesis
