#pragma once

// The sound of a reaction, played by the runtime the game has (mkaudio) from the project's assets/sounds.events
#include "mkfx/Effect.h"

#include <memory>
#include <string>

namespace mkaudio {
class Mixer;
}

namespace mkfx::tool {

class Sound {
public:
    Sound();
    ~Sound();
    void setProject(const std::string& project); // reads the events again
    // The device is opened by the first one. False with the reason: no such event, no device
    bool play(const std::string& event, bool placed, Vec3 position, const std::string& param, float value, std::string& error);
    void update(double dt, Vec3 ear, Vec3 forward);
    void stop();
    void setVolume(float volume); // 0..1

private:
    bool open(std::string& error);
    std::string m_project;
    long long m_time = 0;  // the file's, when it was read
    float m_volume = 1.0f;
    bool m_tried = false;
    std::unique_ptr<mkaudio::Mixer> m_mixer;
};

} // namespace mkfx::tool
