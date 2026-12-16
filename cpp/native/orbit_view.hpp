#pragma once
#include "imgui.h"
#include "orbit_io.hpp"
#include <array>
#include <deque>
#include <optional>

namespace genesis {
struct Desktop;

class OrbitView {
  public:
    bool playing = false, dirty = false;
    void start(const Json &world, const Json &reference);
    void toolbar(Desktop &);
    void draw(Desktop &);
    void smoke(int frame, const Json &reference);

  private:
    struct Sample {
        gravity::Vec center;
        vector<gravity::Vec> points;
        explicit Sample(const gravity::Simulation &sim);
    };
    gravity::State initial;
    std::optional<gravity::Simulation> sim;
    std::deque<Sample> history;
    vector<Sample> preview;
    std::deque<float> energyTrace;
    int scene = 1, rate = 3, selected = 1, follow = -1;
    bool limited = false, showPaths = true, showNames = true, showPreview = true;
    bool initialDirty = false;
    gravity::Real fraction = 0, span = 1;
    ImVec2 pan{};
    float yaw = -.36f, tilt = .68f;
    string fault, hint, tickEdit, formName, formError;
    bool adding = false;
    std::array<string, 8> fields;
    void restart(const gravity::State &, int preset, bool changed);
    void branch(gravity::State, int target);
    void advance(int count);
    void tick(float seconds);
    void fit(int anchor);
    void canvas();
    void monitor();
    void controls(Desktop &);
    void sidebar(Desktop &);
    void editDialog();
    void beginEdit(bool add);
    void setStep(gravity::Real step);
};
} // namespace genesis
