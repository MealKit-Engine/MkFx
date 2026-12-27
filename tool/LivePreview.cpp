#include "LivePreview.h"

#include <mkcontract/Client.h>
#include <mkcontract/Json.h>

#include <algorithm>
#include <chrono>
#include <utility>

namespace mkfx::tool {
namespace {

constexpr auto kLook = std::chrono::milliseconds(100); // while something is dragged this is also how often it is sent
constexpr double kKeepAlive = 1.5;                     // s; a preview lasts 5 s without a request
constexpr double kTryAgain = 2.0;                      // s, a game that didn't answer
constexpr int kTimeoutMs = 800;

bool same(const mkcontract::live::Instance& a, const mkcontract::live::Instance& b) { return a.pid == b.pid && a.port == b.port && a.token == b.token; }

} // namespace

void LivePreview::want(std::vector<mkcontract::live::Instance> games, Texts texts) {
    const std::lock_guard<std::mutex> lock(m_mutex);
    if (m_quit) return;
    m_games = std::move(games);
    m_texts = std::move(texts);
    if (!m_thread.joinable() && !m_games.empty()) m_thread = std::thread([this] { run(); });
}

void LivePreview::play(const std::string& name) {
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_plays.push_back(name);
    }
    m_wake.notify_all();
}

void LivePreview::stop() {
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

LivePreview::Report LivePreview::report() const {
    const std::lock_guard<std::mutex> lock(m_mutex);
    return m_report;
}

void LivePreview::step(Game& game, const Texts& texts, double now) {
    if (game.old || (!game.answers && now - game.last < kTryAgain)) return;
    const auto post = [&](const std::string& name, const std::string& text) {
        const mkcontract::live::HttpResult r = mkcontract::live::request(game.to, "POST", "effects/preview?name=" + name, text, kTimeoutMs);
        game.answers = r.status != 0;
        game.old = r.status == 404;
        if (r.status == 400) {
            mkcontract::Json json;
            mkcontract::Json::parse(r.body, json);
            game.error = name + ": " + json["error"].str();
        }
        return game.answers && !game.old;
    };
    const bool again = now - game.last >= kKeepAlive; // the games forget after a while
    bool asked = false;
    if (again) game.error.clear();
    for (auto it = game.sent.begin(); it != game.sent.end();) {
        if (texts.contains(it->first)) {
            ++it;
            continue;
        }
        asked = true;
        if (!post(it->first, {})) break;
        it = game.sent.erase(it);
    }
    for (const auto& [name, text] : texts) {
        const auto sent = game.sent.find(name);
        if (!again && sent != game.sent.end() && sent->second == text) continue;
        asked = true;
        if (!post(name, text)) break;
        game.sent[name] = text; // also one it refused: that isn't sent again before it changes or the time is up
    }
    if (again && !asked) { // nothing to show: is it there at all?
        asked = true;
        const mkcontract::live::HttpResult r = mkcontract::live::request(game.to, "GET", "api/hello", {}, kTimeoutMs);
        game.answers = r.status != 0;
    }
    if (asked) game.last = now;
}

void LivePreview::run() {
    const auto start = std::chrono::steady_clock::now();
    std::vector<Game> games;
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
        const bool quit = m_quit;
        const std::vector<mkcontract::live::Instance> wanted = m_games;
        const Texts texts = quit ? Texts{} : m_texts;
        const std::vector<std::string> plays = std::exchange(m_plays, {});
        lock.unlock();

        std::erase_if(games, [&](const Game& g) { return std::none_of(wanted.begin(), wanted.end(), [&](const auto& w) { return same(w, g.to); }); });
        for (const auto& w : wanted)
            if (std::none_of(games.begin(), games.end(), [&](const Game& g) { return same(g.to, w); })) {
                games.emplace_back();
                games.back().to = w;
                games.back().answers = true; // asked at once
            }
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Report report;
        for (Game& g : games) {
            if (!quit || !g.sent.empty()) step(g, texts, now);
            for (const std::string& name : plays)
                if (!g.old && g.answers) mkcontract::live::request(g.to, "POST", "effects/play?name=" + name, {}, kTimeoutMs);
            report.games += g.answers && !g.old;
            report.old += g.old;
            if (report.error.empty()) report.error = g.error;
        }

        lock.lock();
        m_report = report;
        if (quit) return;
        m_wake.wait_for(lock, kLook, [this] { return m_quit || !m_plays.empty(); });
    }
}

} // namespace mkfx::tool
