#include "Sound.h"
#include "Strings.h"

#include <mkaudio/Events.h>
#include <mkaudio/Mixer.h>
#include <mkcontract/Files.h>

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace mkfx::tool {
namespace {
constexpr const char* kEvents = "assets/sounds.events";

long long fileTime(const std::string& path) {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(mkcontract::pathOf(path), ec);
    return ec ? 0 : static_cast<long long>(t.time_since_epoch().count());
}
} // namespace

Sound::Sound() = default;
Sound::~Sound() {
    if (m_mixer) m_mixer->shutdown();
}

void Sound::setProject(const std::string& project) {
    if (m_mixer) m_mixer->stopAll();
    m_project = project;
    m_time = 0;
}

bool Sound::open(std::string& error) {
    if (!m_tried) {
        m_tried = true;
        auto mixer = std::make_unique<mkaudio::Mixer>();
        if (mixer->init()) {
            m_mixer = std::move(mixer);
            m_mixer->setBusVolume("master", m_volume);
        }
    }
    if (!m_mixer) {
        error = trn("no sound device");
        return false;
    }
    const std::string path = mkcontract::joinPath(m_project, kEvents);
    const long long time = fileTime(path);
    if (!time) {
        error = std::string("no ") + kEvents;
        return false;
    }
    if (time == m_time) return true;
    mkaudio::EventFile file;
    if (!mkaudio::loadEventFile(path, file)) {
        error = std::string("cannot read ") + kEvents;
        return false;
    }
    m_time = time;
    mkaudio::resolveClips(file, [this](std::string name) {
        if (name.starts_with("assets/")) name.erase(0, 7);
        const std::string clip = mkcontract::joinPath(m_project, "assets/" + name);
        return mkcontract::pathExists(clip) ? clip : std::string();
    });
    for (const mkaudio::EventDef& e : file.events)
        if (!e.bank.empty()) m_mixer->loadBank(e.bank);
    m_mixer->setBuses(file.buses);
    m_mixer->setEvents(file.events);
    m_mixer->setSnapshots(file.snapshots);
    return true;
}

bool Sound::play(const std::string& event, bool placed, Vec3 position, const std::string& param, float value, std::string& error) {
    if (!open(error)) return false;
    if (!m_mixer->event(event)) {
        error = "no sound event " + event;
        return false;
    }
    const mkaudio::Vec3 at{position.x, position.y, position.z};
    if (param.empty()) placed ? m_mixer->play(event, at) : m_mixer->play2D(event);
    else placed ? m_mixer->play(event, at, {{param.c_str(), value}}) : m_mixer->play2D(event, {{param.c_str(), value}});
    return true;
}

void Sound::update(double dt, Vec3 ear, Vec3 forward) {
    if (!m_mixer) return;
    m_mixer->setListener({ear.x, ear.y, ear.z}, {forward.x, forward.y, forward.z});
    m_mixer->update(dt);
}

void Sound::stop() {
    if (m_mixer) m_mixer->stopAll();
}

void Sound::setVolume(float volume) {
    m_volume = std::clamp(volume, 0.0f, 1.0f);
    if (m_mixer) m_mixer->setBusVolume("master", m_volume);
}

} // namespace mkfx::tool
