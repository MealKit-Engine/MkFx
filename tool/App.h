#pragma once

// The screen of MkFx: the project's effects (assets/effects/*.fx) in a list, the selected one in a preview that runs the
// engine's particle update (mkfx/Sim.h) and in an inspector of its fields. Saving writes the file the editor and a running
// game reread on their own (module-feedback pollEffects), so a save shows in the game at once.
#include "Doc.h"
#include "GameView.h"
#include "Model.h"
#include "Reaction.h"
#include "Sound.h"
#include "Values.h"
#include "View.h"
#include "mkfx/Effect.h"
#include "mkfx/Graph.h"
#include "mkfx/Presets.h"
#include "mkfx/Sim.h"

#include <mkkit/AssetRename.h>
#include <mkkit/ProjectIcons.h>
#include <mkkit/AssetPicker.h>
#include <mkkit/FileDialog.h>
#include <mkkit/GraphView.h>
#include <mkkit/Projects.h>
#include <mkkit/Recovery.h>
#include <mkkit/Shell.h>
#include <mkkit/Status.h>
#include <mkkit/UndoStack.h>

#include <mkcontract/Preview.h>

#include <SDL3/SDL.h>
#include <imgui.h>

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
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
    void onEvent(const SDL_Event& event); // dropped files
    void select(const std::string& name); // --file: a name, "<name>.fx" or a path to one
    void selectEmitter(const std::string& name); // --emitter: of the selected effect
    void importPictures(std::vector<std::string> files); // --import: opens the dialog for the selected emitter
    void frame(double dt);
    std::string title() const;
    void requestQuit() { m_quitAsked = true; }
    bool canQuit() const { return m_quitConfirmed; }
    void showCrash(const std::string& report); // of MkFx itself, the last time it ran (mkkit/CrashNotice.h)
    void shutdown();

private:
    void buildCommands();
    std::string panelTitle(const char* glyph, const char* name) const;
    void layoutDocks(unsigned dockspace);
    void drawMenu();
    void drawList();
    void drawPreview(double dt); // Preview.cpp
    void frameSelected();         // the camera on the selected emitter
    void moveEffect(Vec3 by);
    void drawInspector(); // Inspector.cpp
    bool drawEffectFields(Doc& doc);
    bool drawParams(Effect& fx);
    bool drawEmitters(Doc& doc);
    void pickEmitter(const Effect& fx, int index, bool toggle, bool range); // a click in the list of emitters
    std::vector<size_t> selectedEmitters(const Effect& fx) const;           // the one in hand and the others, in their order
    bool drawFields(Effect& fx, const Effect* base, const std::string& effect);
    // GraphPanel.cpp
    void drawGraph();
    bool drawGraphNode(Effect& fx, Graph& graph, int id);
    void showGraph();             // the panel, with room for it
    void startGraph(Graph graph); // in place of the selected emitter's. Empty: none
    void copyGraphNodes();
    void pasteGraphNodes(const std::string& text);
    void drawStart();
    void drawToasts();
    void drawStatusBar();
    void drawUnsavedDialog();
    void keepUnsaved(double dt); // for a crash, and the question about what one left (mkkit/Recovery.h)
    void drawNameDialog();
    void drawAssetRename();
    void assetsRenamed(const mkcontract::AssetRename& done); // reads the effects again
    void undoAssetRename();
    void drawDeleteDialog();
    void drawPreviewOptions();
    void drawImportDialog(); // Import.cpp
    // Extras.cpp
    void addPictures(const Effect& fx);           // the library pictures it names, written into the project
    bool pictureLibrary(Emitter& emitter);        // the button and its popup beside the picture field; true when one was taken
    SDL_Texture* libraryThumb(const std::string& id);
    void drawTransformDialog();
    void askBake();
    void drawBakeDialog();

    void browse();                                // the folder dialog
    void browsePictures();                        // the one for pictures, then the import dialog. For the selected emitter
    void takeDropped(std::vector<std::string> files);
    void drawAssets();
    void packImport();
    void takePick(mkkit::ProjectPick pick);       // from the start screen or the project menu
    void requestProject(const std::string& folder); // asks about unsaved work first
    bool openProject(const std::string& folder);
    void drawStartHereDialog(); // "this folder has no effects yet"
    std::string m_startHere;    // an opened folder without assets, being asked about
    void scan();             // reads every .fx of the folder (keeps docs with unsaved edits)
    void pollFiles(double dt); // rereads files changed on disk
    void readDoc(Doc& doc);
    bool save(Doc& doc);
    bool saveAll();
    enum class NameFor { New, Duplicate, Rename, Preset };
    void askName(NameFor what);
    void applyName(const std::string& name);
    void deleteEffect();
    void selectName(const std::string& name);
    void undo(bool redo);
    void drawHistory();
    void noteEdit(bool changed, std::vector<Doc>&& before); // one undo step per drag, typed value or picker session
    void updateLive();
    // Guides.cpp
    struct ViewHandle {
        enum What { None, Direction, Radius, Size, Attract, Floor };
        What what = None;
        Vec3 at; // from the effect's place
        const char* tip = "";
    };
    std::vector<ViewHandle> handlesOf(const Emitter& emitter) const;
    bool dragHandle(Emitter& emitter, ViewHandle::What what, Vec3 to);
    void drawGuides(ImDrawList& draw, const View& view, const Effect& fx);
    bool drawHandles(ImDrawList& draw, const View& view, Doc& doc, bool hovered);
    // Timeline.cpp
    void play();
    void advance(float step);
    void scrub(float time);
    void prepare(Simulation& sim);
    void clearPreview();
    void react(float late); // plays the reaction of the effect as it was this long ago
    Vec3 motionAt(double time) const;
    Effect previewed(const Doc& doc) const;
    bool hidden(const Doc& doc, const std::string& emitter) const;
    void showInPreview(const Effect& fx);
    void drawTimeline();
    void copyEmitter();
    void pasteEmitter();
    void loadPresets();
    static std::string effectDetail(const Effect& fx);
    std::string effectPath(const std::string& name) const;
    Doc* current() { return m_selected >= 0 && m_selected < static_cast<int>(m_docs.size()) ? &m_docs[static_cast<size_t>(m_selected)] : nullptr; }
    bool anyDirty() const;
    void beforeEdit() { m_history.push(m_docs); }
    // Preview.cpp
    bool drawGame(ImDrawList& draw, ImVec2 a, ImVec2 size, const View& view);
    void drawCounts(ImDrawList& draw, ImVec2 corner) const;
    void drawLegend(ImDrawList& draw, ImVec2 at) const;
    void readReactionsOf(const std::string& effect);
    const Reaction* reaction() const; // the one that plays with the effect
    SDL_Texture* discTexture(float softness, bool additive);
    SDL_Texture* fileTexture(const std::string& file, bool additive);
    void clearPictures();
    using Place = std::function<bool(Vec3 position, ImVec2& at, float& pixelsPerMeter)>;
    void drawParticle(ImDrawList& draw, const Drawn& p, const Place& place);
    void effectPicture(ImDrawList& draw, ImVec2 min, float size, const std::string& key, const Effect& fx);
    void drawPresets();
    void livePicture(ImDrawList& draw, ImVec2 min, float size, const std::string& key, const Effect& fx); // the same, playing
    void drawEffectRow(int index);
    std::string freeName(const std::string& base) const;

    mkkit::Shell m_shell;
    mkkit::Notices m_notices;
    mkkit::History<std::vector<Doc>> m_history;
    std::string m_userDir, m_project, m_folder;
    mkkit::Recovery m_recovery;
    double m_time = 0.0;
    mkcontract::ProjectInfo m_info; // of m_project
    mkkit::ProjectPicker m_picker;
    mkkit::AssetRename m_assetRename;
    mkkit::ProjectIcons m_icons;
    std::vector<Doc> m_docs;
    int m_selected = -1;
    char m_search[64] = {};
    std::set<std::string> m_tagsOn; // the list shows the effects that have all of them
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
    int m_maybeUses = 0; // the same word in game code and elsewhere (countProjectUses)
    int m_uses = 0; // of the effect the name or delete dialog is about
    int m_derived = 0; // effects that start from it
    bool m_deleteOpen = false;
    char m_name[129] = {};
    int m_preset = 0;      // new effect: index in presets(), then in m_ownPresets
    std::vector<std::pair<std::string, Effect>> m_ownPresets; // <userDir>/presets/<name>.fx
    std::string m_offered; // the name the dialog filled in; a preset changes it only while it is untouched

    mkkit::FileDialog m_folderDialog, m_pictureDialog; // open a project; pictures to import

    // Assets of the project: the panel, and the ones behind the picture and the model of an emitter
    mkkit::Thumbnails m_thumbnails;
    mkkit::AssetPicker m_assets, m_textures, m_models;
    std::vector<std::string> m_dropping; // files of the drop that is coming in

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
    Handle m_handle;          // the last play
    float m_playTime = 0.0f;  // since its start
    bool m_scrubbed = false;  // the timeline chose the moment that is shown
    bool m_countShown = false;           // the graph of how many particles there are
    std::vector<float> m_counts;         // of the last frames, the newest last
    std::map<int, Simulation> m_states; // by scrub step: where scrubbing goes on from
    float m_timeSpan = 1.0f, m_grabbed = 0.0f; // of the timeline: seconds it shows, where a drag began
    enum class Motion { Still, Circle, Line };
    Motion m_motion = Motion::Still;
    double m_motionTime = 0.0;
    float m_motionSpeed = 3.0f, m_height = 0.0f, m_quality = 1.0f; // m/s, m above the ground, share of the particles
    Vec3 m_place;             // where the effect is now
    std::set<std::string> m_muted, m_solo; // "<effect>.<emitter>"
    ViewHandle m_held;        // under the mouse button
    float m_heldDepth = 0.0f;
    // A/B: the edits against the saved file, or against a state that was kept
    bool m_showA = false;
    std::map<std::string, Effect> m_keptA; // by effect
    // Edits shown in running games
    mkcontract::live::Preview m_livePreview; // unsaved effects in the running games of the project
    bool m_live = true;
    int m_background = 0; // 0 dark, 1 gray, 2 light
    // As the game draws it. Where that can't be, or m_simple: soft discs and flat pictures through ImGui
    GameView m_view;
    bool m_viewTried = false, m_simple = false;
    std::string m_viewWhy; // why there is none
    int m_viewFailed = 0;  // frames in a row without a picture
    SDL_Texture* m_picture = nullptr; // the last one
    Image m_pixels;
    struct Drawing { // what the last picture shows
        Vec3 eye, forward;
        uint32_t width = 0, height = 0, edits = 0;
        size_t particles = 0;
        float time = 0.0f;
        ViewSettings settings;
        bool operator==(const Drawing&) const = default;
    } m_pictureOf;
    double m_pictureTime = 0.0;
    uint32_t m_edits = 0; // times showInPreview changed the effect
    ViewSettings::Behind m_behind = ViewSettings::Behind::Nothing;
    std::string m_behindFile;
    float m_fog = 0.0f, m_exposure = 0.0f;
    bool m_toneMapping = true, m_softFade = true, m_shadows = true, m_overdraw = false;
    ShapeMeshes m_shapes; // models that emitters start on
    // The reaction of the game that plays the effect
    std::vector<Reaction> m_reactions; // those of m_reactionsOf
    std::string m_reactionsOf, m_reactionName; // m_reactionName empty: the first one
    double m_reactionsRead = 0.0;
    ReactionPlayer m_reacting;
    bool m_reactionOn = true, m_soundOn = false;
    float m_volume = 0.7f;
    Sound m_sound;
    std::string m_soundError; // told already
    float m_yaw = 0.6f, m_pitch = 0.35f, m_distance = 6.0f;
    Vec3 m_pan; // what the camera looks at, from kTarget
    Vec3 m_at;  // where the effect was dragged to
    Vec3 cameraTarget() const { return {kTarget.x + m_pan.x, kTarget.y + m_pan.y, kTarget.z + m_pan.z}; }
    // Pictures of the effects by name, simulated again when the effect changes
    struct Thumb {
        Effect fx;
        bool made = false;
        Simulation sim; // drawn points into it
        std::vector<Drawn> drawn;
        float center[2] = {}, extent = 1.0f;
    };
    std::map<std::string, Thumb> m_thumbs;
    void drawThumb(ImDrawList& draw, ImVec2 min, float size, const Thumb& thumb, bool offered);
    // New effect: what is looked for, and the picture that plays
    char m_presetSearch[48] = {};
    int m_presetCategory = 0;
    Thumb m_playing;
    std::string m_liveKey;
    float m_liveTime = 0.0f, m_liveLength = 1.0f;
    // Inspector
    int m_emitter = 0;          // selected emitter of the effect
    std::string m_emitterOf;    // the effect it belongs to
    std::set<std::string> m_also; // emitters selected besides that one: a setting changed in the inspector changes in them too
    std::string m_primary, m_alsoIn; // the one in hand when they were picked
    Picked m_picked;            // the curve point in hand
    char m_fieldSearch[64] = {}; // of the emitter's settings
    char m_emitterName[65] = {}, m_paramName[65] = {}, m_tags[256] = {};
    std::vector<std::string> m_assetNames; // of the open file list
    std::string m_tagsOf; // the effect and tags m_tags was filled from
    std::string m_naming;       // "<effect>.<emitter>": whose name m_emitterName holds
    std::map<int, SDL_Texture*> m_discs; // by softness step * 2 + additive
    std::map<std::pair<std::string, bool>, SDL_Texture*> m_files; // pictures of assets, for the simple preview; null: can't be read
    // The node graph of the emitter in hand
    mkkit::GraphView m_graph;
    std::string m_graphOf; // "<effect>/<emitter>" that m_graph shows
    Graph m_graphShown;    // and its graph, with the parameters the next two were made for
    std::vector<Param> m_graphParams;
    std::vector<GraphProblem> m_graphProblems;
    int m_graphSteps = 0;
    std::vector<int> m_graphPasted; // to be selected
    char m_graphSearch[48] = {};
    bool m_graphFocused = false; // Ctrl+C and Ctrl+V are about nodes
    // Resize or retime, and bake (Extras.cpp)
    bool m_transformOpen = false, m_bakeOpen = false;
    float m_size = 1.0f, m_speed = 1.0f;
    int m_bakeColumns = 4, m_bakeRows = 4, m_bakeCell = 256;
    char m_bakeName[129] = {};
    std::map<std::string, SDL_Texture*> m_libraryThumbs;
    // Pictures to import (Import.cpp)
    bool m_importOpen = false, m_importBlack = false;
    std::vector<std::string> m_import;
    int m_importColumns = 0, m_importCell = 0;
    char m_importName[65] = {};
    Packed m_packed; // what the choices give
    std::string m_packError;
    SDL_Texture* m_packedTexture = nullptr;
};

} // namespace mkfx::tool
