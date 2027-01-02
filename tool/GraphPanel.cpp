// The Graph panel: the node graph of the selected emitter (mkfx/Graph.h) on a canvas, and the selected node's values beside it. What is changed
// shows in the preview and in running games at once, like every other edit
#include "App.h"
#include "GraphStarts.h"
#include "Strings.h"

#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/GraphLayout.h>
#include <mkkit/Style.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconGraph = "\xEF\x9E\xAE";  // text_bullet_list_tree
constexpr const char* kIconAdd = "\xEF\x84\x89";    // add
constexpr const char* kIconDelete = "\xEF\x8D\x8C"; // delete
constexpr const char* kIconCut = "\xEF\x8D\xA9";    // dismiss: takes a link away

// The names of pins on screen; a, b, c and d are themselves
constexpr std::pair<const char*, const char*> kPinLabels[] = {
    {"position", trn("position")}, {"velocity", trn("velocity")}, {"lifetime", trn("lifetime")}, {"angle", trn("angle")}, {"force", trn("force")}, {"kill", trn("kill")},
    {"size", trn("size")}, {"color", trn("color")}, {"alpha", trn("alpha")}, {"world", trn("in the world")}, {"speed", trn("speed")}, {"life", trn("share of life")},
    {"seconds", trn("seconds")}, {"low", trn("low")}, {"high", trn("high")}, {"value", trn("value")}, {"vector", trn("vector")}, {"direction", trn("direction")},
    {"number", trn("number")}, {"place", trn("place")}, {"step", trn("step (s)")}, {"result", trn("result")}, {"fromLow", trn("from low")}, {"fromHigh", trn("from high")},
    {"toLow", trn("to low")}, {"toHigh", trn("to high")}, {"exponent", trn("exponent")}, {"sine", trn("sine")}, {"cosine", trn("cosine")}, {"from", trn("from")}, {"to", trn("to")},
    {"above", trn("above")}, {"else", trn("else")}, {"length", trn("length")}, {"at", trn("at")}, {"drift", trn("drift")}, {"strength", trn("strength")}, {"distance", trn("distance")},
    {"center", trn("center")}, {"axis", trn("axis")}, {"around", trn("around")}, {"outward", trn("outward")}, {"height", trn("height")}, {"turns", trn("turns")},
};
const char* pinLabel(const char* name) {
    for (const auto& [key, label] : kPinLabels)
        if (!std::strcmp(key, name)) return tr(label);
    return name;
}

ImVec4 colorOf(const GraphKind& kind) {
    const std::string_view group = kind.group;
    if (group == "Result") return mkkit::graph::action();
    if (group == "Particle") return mkkit::graph::event();
    if (group == "Effect") return mkkit::graph::talk();
    if (group == "Value") return mkkit::graph::quest();
    if (group == "Motion") return mkkit::graph::condition();
    return mkkit::graph::plain();
}

std::string numbers(Vec3 v) {
    char text[96];
    if (v.x == v.y && v.y == v.z) std::snprintf(text, sizeof(text), "%.3g", static_cast<double>(v.x));
    else std::snprintf(text, sizeof(text), "%.3g, %.3g, %.3g", static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z));
    return text;
}

// What an input takes when nothing is connected
std::string freeInput(const GraphNode& n, const GraphPin& pin, size_t i) {
    switch (pin.source) {
    case PinSource::Typed: return pin.width == 1 ? numbers({n.in[i].x, n.in[i].x, n.in[i].x}) : numbers(n.in[i]);
    case PinSource::Position: return tr("where it is");
    case PinSource::Life: return tr("share of life");
    case PinSource::Nothing: break;
    }
    return pin.name[1] == 0 || !std::strcmp(pin.name, "kill") || !std::strcmp(pin.name, "force") ? "-" : tr("by the settings");
}

// The rows of a box: the outputs, the node's own value if it has one, the inputs
int ownRows(const GraphKind& kind) { return kind.own == GraphOwn::None ? 0 : 1; }
int rowOfOut(int out) { return out; }
int rowOfIn(const GraphKind& kind, int in) { return static_cast<int>(kind.out.size()) + ownRows(kind) + in; }
int outOfRow(const GraphKind& kind, int row) { return row >= 0 && row < static_cast<int>(kind.out.size()) ? row : -1; }
int inOfRow(const GraphKind& kind, int row) {
    const int in = row - static_cast<int>(kind.out.size()) - ownRows(kind);
    return in >= 0 && in < static_cast<int>(kind.in.size()) ? in : -1;
}

std::string ownText(const GraphNode& n, const GraphKind& kind) {
    switch (kind.own) {
    case GraphOwn::Number: return numbers({n.value.x, n.value.x, n.value.x});
    case GraphOwn::Vector: {
        char text[96];
        std::snprintf(text, sizeof(text), "%.3g, %.3g, %.3g", static_cast<double>(n.value.x), static_cast<double>(n.value.y), static_cast<double>(n.value.z));
        return text;
    }
    case GraphOwn::Color: {
        char text[16];
        const auto byte = [](float v) { return static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        std::snprintf(text, sizeof(text), "#%02X%02X%02X", byte(n.value.x), byte(n.value.y), byte(n.value.z));
        return text;
    }
    case GraphOwn::Curve: return trf("%d points", static_cast<int>(n.curve.keys.size()));
    case GraphOwn::Gradient: return trf("%d points", static_cast<int>(n.gradient.keys.size()));
    case GraphOwn::Param: return n.text.empty() ? tr("none chosen") : n.text;
    case GraphOwn::Formula:
    case GraphOwn::Note: return n.text.empty() ? "..." : n.text;
    case GraphOwn::None: break;
    }
    return {};
}

int idOf(const std::string& box) { return std::atoi(box.c_str()); }

mkkit::GraphBox boxOf(const Graph& graph, const GraphNode& n, const GraphKind& kind) {
    mkkit::GraphBox b;
    b.key = std::to_string(n.id);
    b.title = tr(kind.label);
    b.color = colorOf(kind);
    for (const GraphPin& p : kind.out) {
        mkkit::GraphRow& row = b.rows.emplace_back();
        row.text = pinLabel(p.name), row.out = true;
    }
    if (kind.own != GraphOwn::None) {
        mkkit::GraphRow& row = b.rows.emplace_back();
        row.text = ownText(n, kind);
        if (kind.own == GraphOwn::Color) row.color = ImVec4(n.value.x, n.value.y, n.value.z, 1.0f);
    }
    for (size_t i = 0; i < kind.in.size(); ++i) {
        mkkit::GraphRow& row = b.rows.emplace_back();
        const bool linked = std::any_of(graph.links.begin(), graph.links.end(), [&](const GraphLink& l) { return l.to == n.id && l.in == static_cast<int>(i); });
        row.in = true;
        row.text = pinLabel(kind.in[i].name);
        if (!linked) row.text += "   " + freeInput(n, kind.in[i], i);
        row.dim = !linked && kind.in[i].source == PinSource::Nothing;
    }
    return b;
}

// New places from left to right along the links
void arrange(Graph& graph) {
    std::vector<mkkit::LayoutBox> boxes;
    std::vector<mkkit::LayoutLink> links;
    for (const GraphNode& n : graph.nodes) {
        const GraphKind* kind = findGraphKind(n.kind);
        boxes.push_back({10.0f, 2.2f + 1.5f * static_cast<float>(kind ? kind->in.size() + kind->out.size() + static_cast<size_t>(ownRows(*kind)) : 1)});
    }
    const auto at = [&](int id) { return static_cast<int>(std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& n) { return n.id == id; }) - graph.nodes.begin()); };
    for (const GraphLink& l : graph.links) {
        const GraphNode *from = findNode(graph, l.from), *to = findNode(graph, l.to);
        const GraphKind* kind = to ? findGraphKind(to->kind) : nullptr;
        if (!from || !kind) continue;
        links.push_back({at(l.from), at(l.to), 2.9f + 1.5f * static_cast<float>(rowOfOut(l.out)), 2.9f + 1.5f * static_cast<float>(rowOfIn(*kind, l.in))});
    }
    const std::vector<mkkit::LayoutPoint> places = mkkit::layoutGraph(boxes, links);
    for (size_t i = 0; i < graph.nodes.size() && i < places.size(); ++i) graph.nodes[i].x = std::round(places[i].x * 10.0f) / 10.0f, graph.nodes[i].y = std::round(places[i].y * 10.0f) / 10.0f;
}

bool contains(std::string_view text, std::string_view part) {
    return std::search(text.begin(), text.end(), part.begin(), part.end(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }) != text.end();
}

// The kinds that fit, by group, with a search field. Null: none was taken
const GraphKind* kindMenu(char* search, size_t size, const Graph& graph, bool needsIn, bool needsOut) {
    if (ImGui::IsWindowAppearing()) search[0] = 0, ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    const bool entered = ImGui::InputTextWithHint("##findnode", tr("Search nodes"), search, size, ImGuiInputTextFlags_EnterReturnsTrue);
    const GraphKind* taken = nullptr;
    const auto fits = [&](const GraphKind& k) {
        const bool result = std::string_view(k.group) == "Result";
        return !(needsIn && k.in.empty()) && !(needsOut && k.out.empty()) && !(result && std::any_of(graph.nodes.begin(), graph.nodes.end(), [&](const GraphNode& n) { return n.kind == k.key; }));
    };
    const auto item = [&](const GraphKind& k) {
        if (ImGui::MenuItem(tr(k.label))) taken = &k;
        ImGui::SetItemTooltip("%s", tr(k.tooltip));
    };
    if (search[0]) {
        for (const GraphKind& k : graphKinds()) {
            if (!fits(k) || !(contains(tr(k.label), search) || contains(k.label, search) || contains(k.key, search))) continue;
            if (entered && !taken) taken = &k;
            item(k);
        }
        if (taken) ImGui::CloseCurrentPopup();
        return taken;
    }
    const char* group = nullptr;
    for (const GraphKind& first : graphKinds()) {
        if (group && !std::strcmp(group, first.group)) continue;
        group = first.group;
        const auto of = [&](const GraphKind& k) { return !std::strcmp(k.group, group) && fits(k); };
        if (std::none_of(graphKinds().begin(), graphKinds().end(), of)) continue;
        if (std::string_view(group) == "Note") {
            ImGui::Separator();
            item(first);
        } else if (ImGui::BeginMenu(tr(group))) {
            for (const GraphKind& k : graphKinds())
                if (of(k)) item(k);
            ImGui::EndMenu();
        }
    }
    return taken;
}

bool typedInput(GraphNode& n, const GraphPin& pin, size_t i) {
    Vec3& v = n.in[i];
    const float speed = std::max(0.01f, std::fabs(v.x) * 0.01f);
    if (pin.width == 1) {
        if (!ImGui::DragFloat("##v", &v.x, speed, 0.0f, 0.0f, "%.4g")) return false;
        v.y = v.z = v.x;
        return true;
    }
    if (pin.width == 3) return ImGui::DragFloat3("##v", &v.x, 0.01f, 0.0f, 0.0f, "%.3g");
    // As wide as the node's others: one number for all three, or three
    bool& three = *ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID("##three"), false);
    three |= !(v.x == v.y && v.y == v.z);
    const float box = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SetNextItemWidth(std::max(ImGui::GetContentRegionAvail().x - box, 1.0f));
    bool changed = three ? ImGui::DragFloat3("##v", &v.x, 0.01f, 0.0f, 0.0f, "%.3g") : ImGui::DragFloat("##v", &v.x, speed, 0.0f, 0.0f, "%.4g");
    if (changed && !three) v.y = v.z = v.x;
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Checkbox("##xyz", &three) && !three && !(v.x == v.y && v.y == v.z)) v.y = v.z = v.x, changed = true;
    ImGui::SetItemTooltip("%s", tr("Three numbers instead of one"));
    return changed;
}

bool textField(const char* id, std::string& text, bool lines, size_t most) {
    std::vector<char> buffer(most + 1);
    std::snprintf(buffer.data(), buffer.size(), "%s", text.c_str());
    const bool changed = lines ? ImGui::InputTextMultiline(id, buffer.data(), buffer.size(), ImVec2(-1.0f, ImGui::GetTextLineHeight() * 5.0f)) : ImGui::InputText(id, buffer.data(), buffer.size());
    if (changed) text = buffer.data();
    return changed;
}

} // namespace

void App::showGraph() {
    m_shell.dock.show("Graph");
    // The panel shares the low strip under the preview with the timeline, where a graph has no room
    if (const ImGuiWindow* window = ImGui::FindWindowByID(ImHashStr("###Graph")); window && window->DockNode && window->DockNode->ParentNode) {
        ImGuiDockNode* const node = window->DockNode;
        ImGuiDockNode* const parent = node->ParentNode;
        if (parent->SplitAxis == ImGuiAxis_Y && node->Size.y < parent->Size.y * 0.4f)
            for (ImGuiDockNode* child : parent->ChildNodes) ImGui::DockBuilderSetNodeSize(child->ID, ImVec2(child->Size.x, parent->Size.y * (child == node ? 0.5f : 0.5f)));
    }
}

void App::startGraph(Graph graph) {
    Doc* d = current();
    if (!d || d->fx.emitters.empty()) return;
    beforeEdit();
    d->fx.emitters[static_cast<size_t>(std::clamp(m_emitter, 0, static_cast<int>(d->fx.emitters.size()) - 1))].graph = std::move(graph);
    m_graph.clearSelection();
    m_graph.fit();
}

void App::copyGraphNodes() {
    const Doc* d = current();
    if (!d || d->fx.emitters.empty()) return;
    std::vector<int> ids;
    for (const std::string& box : m_graph.selected()) ids.push_back(idOf(box));
    if (const std::string text = copyNodes(d->fx.emitters[static_cast<size_t>(m_emitter)].graph, ids); !text.empty()) ImGui::SetClipboardText(text.c_str());
}

void App::pasteGraphNodes(const std::string& text) {
    Doc* d = current();
    if (!d || d->fx.emitters.empty()) return;
    std::vector<Doc> before = m_docs;
    const std::vector<int> added = pasteNodes(d->fx.emitters[static_cast<size_t>(m_emitter)].graph, text, 2.0f, 2.0f);
    if (added.empty()) {
        m_notices.warn(tr("There are no nodes in the clipboard that can be added."));
        return;
    }
    m_history.push(std::move(before));
    m_graphPasted = added;
}

// The selected node's values
bool App::drawGraphNode(Effect& fx, Graph& graph, int id) {
    GraphNode* n = findNode(graph, id);
    const GraphKind* kind = n ? findGraphKind(n->kind) : nullptr;
    if (!kind) return false;
    bool changed = false;
    ImGui::PushID(id);
    form::section(tr(kind->label));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", tr(kind->tooltip));
    ImGui::PopStyleColor();
    for (const GraphProblem& p : m_graphProblems)
        if (p.node == id) {
            ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
            ImGui::TextWrapped("%s", p.message.c_str());
            ImGui::PopStyleColor();
        }
    const std::string of = "graph." + std::to_string(id);
    switch (kind->own) {
    case GraphOwn::None: break;
    case GraphOwn::Number:
        form::label(tr("Number"));
        changed |= ImGui::DragFloat("##own", &n->value.x, std::max(0.01f, std::fabs(n->value.x) * 0.01f), 0.0f, 0.0f, "%.4g");
        if (changed) n->value.y = n->value.z = n->value.x;
        break;
    case GraphOwn::Vector:
        form::label(tr("Vector"));
        changed |= ImGui::DragFloat3("##own", &n->value.x, 0.01f, 0.0f, 0.0f, "%.3g");
        break;
    case GraphOwn::Color: {
        form::label(tr("Color"));
        const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        Color c = Color::rgb(byte(n->value.x), byte(n->value.y), byte(n->value.z));
        if (colorField("##own", c)) n->value = {static_cast<float>(c.r()) / 255.0f, static_cast<float>(c.g()) / 255.0f, static_cast<float>(c.b()) / 255.0f}, changed = true;
        break;
    }
    case GraphOwn::Curve: changed |= freeCurve(n->curve, of, m_picked); break;
    case GraphOwn::Gradient: changed |= freeGradient(n->gradient, of, m_picked); break;
    case GraphOwn::Param:
        form::label(tr("Parameter"));
        if (ImGui::BeginCombo("##own", n->text.empty() ? tr("none chosen") : n->text.c_str())) {
            for (const Param& p : fx.params)
                if (ImGui::Selectable(p.name.c_str(), n->text == p.name)) n->text = p.name, changed = true;
            if (fx.params.empty()) ImGui::TextDisabled("%s", tr("Add a parameter first (Parameters)"));
            ImGui::EndCombo();
        }
        break;
    case GraphOwn::Formula:
        form::label(tr("Formula"));
        changed |= textField("##own", n->text, false, 500);
        if (ImGui::CollapsingHeader(tr("What a formula knows"))) {
            ImGui::TextWrapped("%s", tr("Inputs: a, b, c, d. Of the particle: life, age, lifetime, number, position, velocity, size, color, alpha. Also time, step, pi and the effect's parameters by name."));
            ImGui::TextWrapped("%s", tr("Signs: + - * / % ^ and ( ). A choice: a > 1 ? b : c. One number of a vector: a.x, a.y, a.z."));
            ImGui::TextWrapped("%s", tr("Functions: sin cos (radians), abs sqrt floor fract min max clamp mix smoothstep length normalize dot cross vec."));
        }
        break;
    case GraphOwn::Note: changed |= textField("##own", n->text, true, 2000); break;
    }
    if (!kind->in.empty()) form::section(tr("Inputs"));
    for (size_t i = 0; i < kind->in.size(); ++i) {
        const GraphPin& pin = kind->in[i];
        ImGui::PushID(static_cast<int>(i));
        const float width = form::label(pinLabel(pin.name));
        const auto link = std::find_if(graph.links.begin(), graph.links.end(), [&](const GraphLink& l) { return l.to == id && l.in == static_cast<int>(i); });
        if (link != graph.links.end()) {
            const GraphNode* from = findNode(graph, link->from);
            const GraphKind* fromKind = from ? findGraphKind(from->kind) : nullptr;
            const std::string name = fromKind ? std::string(tr(fromKind->label)) + ": " + pinLabel(fromKind->out[static_cast<size_t>(link->out)].name) : std::string();
            const float button = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(name.c_str(), false, 0, ImVec2(std::max(width - button, 1.0f), 0.0f))) m_graph.select(std::to_string(link->from)), m_graph.show(std::to_string(link->from));
            ImGui::SameLine();
            if (mkkit::iconButton(kIconCut, tr("Take this connection away"), {.iconFont = iconFont})) disconnect(graph, GraphLink(*link)), changed = true;
        } else if (pin.source == PinSource::Typed) changed |= typedInput(*n, pin, i);
        else {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", freeInput(*n, pin, i).c_str());
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}

void App::drawGraph() {
    m_graphFocused = false;
    bool* open = m_shell.dock.panel("Graph"); // nullptr: closed
    if (!open) return;
    m_shell.dock.firstBeside("Timeline");
    if (!ImGui::Begin(panelTitle(kIconGraph, "Graph").c_str(), open)) {
        ImGui::End();
        return;
    }
    Doc* d = current();
    if (!d || d->fx.emitters.empty()) {
        mkkit::emptyState(tr("Select an effect with an emitter."));
        ImGui::End();
        return;
    }
    m_emitter = std::clamp(m_emitter, 0, static_cast<int>(d->fx.emitters.size()) - 1);
    Emitter& e = d->fx.emitters[static_cast<size_t>(m_emitter)];
    Graph& graph = e.graph;
    const auto starts = [&] { // the finished ones; true: one was taken
        for (const GraphStart& s : graphStarts()) {
            const bool taken = ImGui::MenuItem(tr(s.name));
            ImGui::SetItemTooltip("%s", tr(s.tooltip));
            Graph made;
            if (taken && readGraph(made, s.graph)) return startGraph(std::move(made)), true;
        }
        return false;
    };
    if (graph.empty()) {
        ImGui::TextWrapped("%s", trf("%s has no node graph. With one you make your own behavior out of boxes and lines: where particles start, how they move, what they look like. Everything it doesn't say stays as the settings say.", e.name.c_str()).c_str());
        ImGui::Spacing();
        ImGui::TextUnformatted(tr("Start from:"));
        ImGui::SameLine();
        if (ImGui::Button(tr("Empty graph"))) {
            Graph made;
            addNode(made, "birth", 20.0f, 0.0f), addNode(made, "step", 20.0f, 18.0f), addNode(made, "look", 20.0f, 36.0f);
            startGraph(std::move(made));
            ImGui::End();
            return;
        }
        const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
        for (const GraphStart& s : graphStarts()) {
            const float width = ImGui::CalcTextSize(tr(s.name)).x + ImGui::GetStyle().FramePadding.x * 2.0f;
            if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width < right) ImGui::SameLine();
            const bool taken = ImGui::Button(tr(s.name));
            ImGui::SetItemTooltip("%s", tr(s.tooltip));
            Graph made;
            if (!taken || !readGraph(made, s.graph)) continue;
            startGraph(std::move(made));
            break;
        }
        ImGui::End();
        return;
    }

    std::vector<Doc> before = m_docs;
    const Graph was = graph;
    bool changed = false;
    // Another graph than the one that was drawn last: an undo step, a reload, another emitter
    const std::string of = d->name + "/" + e.name;
    if (m_graphOf != of) m_graphOf = of, m_graphShown = {}, m_graph.clearSelection(), m_graph.fit();
    if (!(m_graphShown == graph) || m_graphParams != d->fx.params) {
        std::map<std::string, ImVec2> places;
        for (const GraphNode& n : graph.nodes) places[std::to_string(n.id)] = ImVec2(n.x, n.y);
        m_graph.setPlaced(std::move(places));
        m_graphProblems.clear();
        const Program program = compile(graph, d->fx.params, &m_graphProblems);
        m_graphSteps = static_cast<int>(program.code.size() / 2);
        m_graphShown = graph, m_graphParams = d->fx.params;
    }
    const auto add = [&](const GraphKind& kind, ImVec2 at) {
        const int id = addNode(graph, kind.key, std::round(at.x * 10.0f) / 10.0f, std::round(at.y * 10.0f) / 10.0f);
        if (id) m_graph.place(std::to_string(id), at), m_graph.select(std::to_string(id)), changed = true;
        else m_notices.warn(trf("A graph has room for %d nodes.", static_cast<int>(kMaxGraphNodes)));
        return id;
    };
    for (const int id : std::exchange(m_graphPasted, {})) m_graph.select(std::to_string(id));

    // ---- Toolbar
    if (mkkit::actionButton(kIconAdd, tr("Add node"), {.iconFont = iconFont})) ImGui::OpenPopup("##addnode");
    if (ImGui::BeginPopup("##addnode")) {
        if (const GraphKind* kind = kindMenu(m_graphSearch, sizeof(m_graphSearch), graph, false, false)) {
            // Left of what is there, below the last one that came this way
            float x = 0.0f, y = 0.0f;
            for (const GraphNode& n : graph.nodes) x = std::min(x, n.x);
            for (const GraphNode& n : graph.nodes)
                if (n.x < x + 12.0f) y = std::max(y, n.y + 10.0f);
            if (const int id = add(*kind, ImVec2(x, y))) m_graph.show(std::to_string(id));
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Examples"))) ImGui::OpenPopup("##starts");
    ImGui::SetItemTooltip("%s", tr("A finished graph in place of this one (undo brings it back)"));
    if (ImGui::BeginPopup("##starts")) {
        const bool taken = starts();
        ImGui::EndPopup();
        if (taken) { // the graph above is another one now
            ImGui::End();
            return;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Arrange"))) arrange(graph), m_graph.fit(), changed = true;
    ImGui::SetItemTooltip("%s", tr("Places the nodes from left to right along their connections"));
    ImGui::SameLine();
    if (ImGui::Button(tr("Show all"))) m_graph.fit();
    ImGui::SameLine();
    if (mkkit::iconButton(kIconDelete, tr("Remove the whole graph (undo brings it back)"), {.iconFont = iconFont})) {
        startGraph({});
        ImGui::End();
        return;
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    if (!m_graphProblems.empty()) {
        const GraphProblem& p = m_graphProblems.front();
        ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
        if (ImGui::Selectable(p.message.c_str(), false, 0, ImVec2(0.0f, 0.0f)) && p.node) m_graph.select(std::to_string(p.node)), m_graph.show(std::to_string(p.node));
        ImGui::PopStyleColor();
    } else {
        const bool card = e.gpu == YesNo::Yes && !gpuProblem(d->fx, static_cast<size_t>(m_emitter));
        ImGui::TextDisabled("%s", trf(card ? trn("%d steps on the graphics card") : trn("%d steps on the processor"), m_graphSteps).c_str());
        ImGui::SetItemTooltip("%s", card ? tr("The graphics card runs this graph for each particle, except in a browser, where the processor does.") :
                                           tr("The processor runs this graph for each particle. For many thousands of them, turn on GPU particles in the emitter's settings."));
    }

    // ---- Canvas, and the selected node at its right
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float side = std::min(ImGui::GetFontSize() * 19.0f, room.x * 0.45f);
    std::vector<mkkit::GraphBox> boxes;
    for (const GraphNode& n : graph.nodes) {
        const GraphKind* kind = findGraphKind(n.kind);
        if (!kind) continue;
        boxes.push_back(boxOf(graph, n, *kind));
        for (const GraphProblem& p : m_graphProblems)
            if (p.node == n.id) boxes.back().problem = p.message;
    }
    std::vector<mkkit::GraphLink> links;
    std::vector<GraphLink> shown;
    for (const GraphLink& l : graph.links) {
        const GraphNode *from = findNode(graph, l.from), *to = findNode(graph, l.to);
        const GraphKind *a = from ? findGraphKind(from->kind) : nullptr, *b = to ? findGraphKind(to->kind) : nullptr;
        if (!a || !b) continue;
        mkkit::GraphLink& link = links.emplace_back();
        link.from = {std::to_string(l.from), rowOfOut(l.out)}, link.to = {std::to_string(l.to), rowOfIn(*b, l.in)};
        link.color = colorOf(*a);
        shown.push_back(l);
    }
    const auto linkOf = [&](const mkkit::GraphEnd& from, const mkkit::GraphEnd& to) { // out < 0 or in < 0: not two pins that fit
        const GraphNode *a = findNode(graph, idOf(from.box)), *b = findNode(graph, idOf(to.box));
        const GraphKind *ka = a ? findGraphKind(a->kind) : nullptr, *kb = b ? findGraphKind(b->kind) : nullptr;
        return GraphLink{idOf(from.box), ka ? outOfRow(*ka, from.row) : -1, idOf(to.box), kb ? inOfRow(*kb, to.row) : -1};
    };
    mkkit::GraphView::Options options;
    options.allowed = [&](const mkkit::GraphEnd& from, const mkkit::GraphEnd& to) {
        Graph tried = graph;
        return connect(tried, linkOf(from, to));
    };
    std::vector<int> remove;
    std::string duplicate;
    int cut = -1;
    options.menu = [&](const mkkit::GraphView::Where& where) {
        if (!where.pulled && where.link >= 0) {
            if (ImGui::MenuItem(tr("Take this connection away"))) cut = where.link;
            return;
        }
        if (!where.pulled && !where.box.empty()) {
            std::vector<int> ids;
            if (m_graph.selected().count(where.box))
                for (const std::string& box : m_graph.selected()) ids.push_back(idOf(box));
            else ids.push_back(idOf(where.box));
            if (ImGui::MenuItem(tr("Copy"))) ImGui::SetClipboardText(copyNodes(graph, ids).c_str());
            if (ImGui::MenuItem(tr("Duplicate"))) duplicate = copyNodes(graph, ids);
            if (ImGui::MenuItem(tr("Delete"))) remove = ids;
            return;
        }
        const GraphKind* kind = kindMenu(m_graphSearch, sizeof(m_graphSearch), graph, where.pulled && where.fromOut, where.pulled && !where.fromOut);
        if (!kind) return;
        const int id = add(*kind, where.at);
        if (!id || !where.pulled) return;
        // The pulled line goes to its first pin
        const mkkit::GraphEnd fresh{std::to_string(id), where.fromOut ? rowOfIn(*kind, 0) : rowOfOut(0)};
        connect(graph, where.fromOut ? linkOf(where.from, fresh) : linkOf(fresh, where.from));
    };
    const mkkit::GraphView::Result done = m_graph.draw("##graph", boxes, links, ImVec2(std::max(room.x - side - ImGui::GetStyle().ItemSpacing.x, 1.0f), room.y), options);
    m_graphFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput;
    for (const std::string& box : done.removed) remove.push_back(idOf(box));
    if (done.removedRow >= 0) remove.push_back(idOf(m_graph.selectedBox())); // a row is only a part of the picked node
    if (done.removedLink >= 0) cut = done.removedLink;
    if (cut >= 0 && cut < static_cast<int>(shown.size())) disconnect(graph, shown[static_cast<size_t>(cut)]), changed = true;
    if (done.linked) changed |= connect(graph, linkOf(done.from, done.to));
    if (!remove.empty()) {
        for (const int id : remove) removeNode(graph, id);
        m_graph.clearSelection();
        changed = true;
    }
    if (!duplicate.empty())
        for (const int id : pasteNodes(graph, duplicate, 2.0f, 2.0f)) m_graph.select(std::to_string(id)), changed = true;
    if (done.moved)
        for (GraphNode& n : graph.nodes)
            if (const auto at = m_graph.placed().find(std::to_string(n.id)); at != m_graph.placed().end()) n.x = std::round(at->second.x * 10.0f) / 10.0f, n.y = std::round(at->second.y * 10.0f) / 10.0f;
    ImGui::SameLine();
    if (ImGui::BeginChild("##node", ImVec2(0.0f, room.y), ImGuiChildFlags_Borders)) {
        if (const std::string box = m_graph.selectedBox(); !box.empty()) changed |= drawGraphNode(d->fx, graph, idOf(box));
        else if (m_graph.selected().size() > 1) ImGui::TextWrapped("%s", trf("%d nodes are selected.", static_cast<int>(m_graph.selected().size())).c_str());
        else ImGui::TextWrapped("%s", tr("Pick a node to see its values. Right-click the canvas to add one, pull a line from a dot to connect it, and press Delete to remove what is picked."));
    }
    ImGui::EndChild();
    noteEdit((changed || done.moved) && !(graph == was), std::move(before));
    ImGui::End();
}

} // namespace mkfx::tool
