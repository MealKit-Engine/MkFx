#pragma once

// Edits shown in running games and editors before they are saved (POST effects/preview of MealKit). The requests run on a thread of their own, so
// a slow game never holds up the window. A game goes back to its files by itself 5 seconds after the last request, should MkFx be gone.
#include <mkcontract/Live.h>

#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mkfx::tool {

class LivePreview {
public:
    using Texts = std::map<std::string, std::string>; // by effect name: the .fx text, complete (no `base` line)
    struct Report {
        int games = 0;     // that answered
        int old = 0;       // running, but made before there was a preview
        std::string error; // of a text a game refused, in its words
    };

    LivePreview() = default;
    ~LivePreview() { stop(); }
    LivePreview(const LivePreview&) = delete;
    LivePreview& operator=(const LivePreview&) = delete;

    // Which games show what. An effect or a game that is no longer in the list goes back to the file
    void want(std::vector<mkcontract::live::Instance> games, Texts texts);
    void play(const std::string& name); // once, in front of the camera of every game
    void stop();                        // all go back to their files; waits for it
    Report report() const;

private:
    struct Game {
        mkcontract::live::Instance to;
        Texts sent;
        double last = -1e9; // of the last request, in seconds of the thread's clock
        bool answers = false, old = false;
        std::string error;
    };
    void run();
    void step(Game& game, const Texts& texts, double now);

    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::vector<mkcontract::live::Instance> m_games;
    Texts m_texts;
    std::vector<std::string> m_plays;
    Report m_report;
    bool m_quit = false;
    std::thread m_thread;
};

} // namespace mkfx::tool
