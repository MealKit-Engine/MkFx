#pragma once

// The screen of MkFx: the project's effects (assets/effects/*.fx) in a list, the selected one in a preview that runs the
// engine's particle update (mkfx/Sim.h) and in an inspector of its fields. Saving writes the file the editor and a running
// game reread on their own (module-feedback pollEffects), so a save shows in the game at once.
#include "Doc.h"
#include "Values.h"
#include "mkfx/Effect.h"
#include "mkfx/Sim.h"

#include <mkkit/ProjectIcons.h>
#include <mkkit/Projects.h>
#include <mkkit/Recovery.h>
#include <mkkit/Shell.h>
#include <mkkit/Status.h>
#include <mkkit/UndoStack.h>

#include <SDL3/SDL.h>
#include <imgui.h>

#include <atomic>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace mkfx::tool {

class App {
public:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    bool iconFont = false;
    std::string languageOverride;

    // project: a MealKit project folder (has assets/); empty: the last one, else the empty state. userDir: shortcuts, last project
    void init(const std::string& project, const std::string& userDir);
    mkkit::Shell& shell() { return m_shell; }
    void select(const std::string& name); // --file: a name, "<name>.fx" or a path to one
    void selectEmitter(const std::string& name); // --emitter: of the selected effect
    void frame(double dt);
    std::string title() const;
    void requestQuit() { m_quitAsked = true; }
    bool canQuit() const { return m_quitConfirmed; }
    void shutdown();

private:
    void buildCommands();
    std::string panelTitle(const char* glyph, const char* name) const;
    void layoutDocks(unsigned dockspace);
    void drawMenu();
    void drawList();
    void drawPreview(double dt);
    void drawInspector(); // Inspector.cpp
    bool drawParams(Effect& fx);
    bool drawEmitters(Effect& fx);
    bool drawFields(Effect& fx, const std::string& effect);
    void drawStart();
    void drawToasts();
    void drawStatusBar();
    void drawUnsavedDialog();
    void keepUnsaved(double dt); // for a crash, and the question about what one left (mkkit/Recovery.h)
    void drawNameDialog();
    void drawDeleteDialog();
    void drawPreviewOptions();

    void browse();                                // the folder dialog
    void takePick(mkkit::ProjectPick pick);       // from the start screen or the project menu
    void requestProject(const std::string& folder); // asks about unsaved work first
    bool openProject(const std::string& folder);
    void scan();             // reads every .fx of the folder (keeps docs with unsaved edits)
    void pollFiles(double dt); // rereads files changed on disk
    void readDoc(Doc& doc);
    bool save(Doc& doc);
    bool saveAll();
    enum class NameFor { New, Duplicate, Rename };
    void askName(NameFor what);
    void applyName(const std::string& name);
    void deleteEffect();
    void selectName(const std::string& name);
    void undo(bool redo);
    void play();
    void showInPreview(const Effect& fx);
    static std::string effectDetail(const Effect& fx);
    std::string effectPath(const std::string& name) const;
    Doc* current() { return m_selected >= 0 && m_selected < static_cast<int>(m_docs.size()) ? &m_docs[static_cast<size_t>(m_selected)] : nullptr; }
    bool anyDirty() const;
    void beforeEdit() { m_history.push(m_docs); }
    SDL_Texture* discTexture(float softness, bool additive);
    void drawParticle(ImDrawList& draw, const Drawn& p, ImVec2 center, float half);
    void effectPicture(ImDrawList& draw, ImVec2 min, float size, const std::string& key, const Effect& fx);
    void drawPresets();
    std::string freeName(const std::string& base) const;

    mkkit::Shell m_shell;
    mkkit::Notices m_notices;
    mkkit::History<std::vector<Doc>> m_history;
    std::string m_userDir, m_project, m_folder;
    mkkit::Recovery m_recovery;
    double m_time = 0.0;
    mkcontract::ProjectInfo m_info; // of m_project
    mkkit::ProjectPicker m_picker;
    mkkit::ProjectIcons m_icons;
    std::vector<Doc> m_docs;
    int m_selected = -1;
    char m_search[64] = {};
    bool m_focusSearch = false, m_listFocused = false;
    bool m_layoutDone = false;
    bool m_resetLayout = false;
    bool m_quitAsked = false, m_quitConfirmed = false;
    std::string m_nextProject; // waits for the answer about unsaved work
    double m_pollTimer = 0.0;
    bool m_editOpen = false; // an undo step is open for the edit in progress

    // New, duplicate, rename: the name dialog
    bool m_nameOpen = false, m_nameFocus = false;
    NameFor m_nameFor = NameFor::New;
    int m_uses = 0; // of the effect the name or delete dialog is about
    bool m_deleteOpen = false;
    char m_name[65] = {};
    int m_preset = 0;      // new effect: index in presets()
    std::string m_offered; // the name the dialog filled in; a preset changes it only while it is untouched

    // Open project folder dialog (SDL calls back on any thread)
    std::mutex m_dialogMutex;
    std::string m_dialogResult;
    std::atomic<bool> m_dialogDone{false};

    // Preview
    Simulation m_sim;
    std::optional<Effect> m_shown; // what m_sim holds as effect 0
    Cost m_cost; // of m_costOf, for the status bar
    std::optional<Effect> m_costOf;
    std::vector<Drawn> m_drawn;
    int m_previewOf = -1;     // doc the live particles belong to
    bool m_paused = false, m_loop = true, m_guides = true, m_grid = true;
    float m_strength = 1.0f, m_timeScale = 1.0f, m_interval = 1.0f;
    float m_sinceBurst = 0.0f;
    int m_background = 0; // 0 dark, 1 gray, 2 light
    float m_yaw = 0.6f, m_pitch = 0.35f, m_distance = 6.0f;
    // Pictures of the effects by name, simulated again when the effect changes
    struct Thumb {
        Effect fx;
        bool made = false;
        std::vector<Drawn> drawn;
        float center[2] = {}, extent = 1.0f;
    };
    std::map<std::string, Thumb> m_thumbs;
    // Inspector
    int m_emitter = 0;          // selected emitter of the effect
    std::string m_emitterOf;    // the effect it belongs to
    Picked m_picked;            // the curve point in hand
    char m_emitterName[65] = {}, m_paramName[65] = {};
    std::string m_naming;       // "<effect>.<emitter>": whose name m_emitterName holds
    std::map<int, SDL_Texture*> m_discs; // by softness step * 2 + additive
};

} // namespace mkfx::tool
