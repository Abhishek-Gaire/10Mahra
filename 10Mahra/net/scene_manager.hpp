// net/scene_manager.hpp — SceneTransitionManager.cs, event-based.
#pragma once

#include <functional>
#include <string>

#include <nlohmann/json.hpp>

namespace nepali {

class SceneManager {
public:
    using EmitFn = std::function<void(const nlohmann::json&)>;

    explicit SceneManager(EmitFn emit) : emit_(std::move(emit)) {}

    const std::string& current() const { return current_; }

    // fadeSeconds mirrors the duration you passed to FadeToBlack/FadeFromBlack.
    // Emits: transition(out) -> scene -> transition(in). The browser's event
    // queue serializes them, so the scene switches exactly while the screen
    // is black.
    void loadScene(const std::string& name, float fadeSeconds = 0.35f) {
        if (name == current_) return;  // already there
        int ms = static_cast<int>(fadeSeconds * 1000.0f);
        emit_({{"type", "transition"}, {"phase", "out"}, {"duration", ms}});
        emit_({{"type", "scene"}, {"name", name}});
        emit_({{"type", "transition"}, {"phase", "in"}, {"duration", ms}});
        current_ = name;
    }

private:
    std::string current_ = "home";
    EmitFn emit_;
};

}  // namespace nepali
