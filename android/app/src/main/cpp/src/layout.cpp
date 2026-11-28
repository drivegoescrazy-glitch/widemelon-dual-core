#include "hgport/layout.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace hgport {

const char *DisplayTargetName(DisplayTarget t) {
    switch (t) {
        case DisplayTarget::Primary:
            return "primary";
        case DisplayTarget::Secondary:
            return "secondary";
        case DisplayTarget::Span:
            return "span";
    }
    return "primary";
}

bool ParseDisplayTarget(const std::string &s, DisplayTarget *out) {
    if (s == "primary") {
        *out = DisplayTarget::Primary;
        return true;
    }
    if (s == "secondary") {
        *out = DisplayTarget::Secondary;
        return true;
    }
    if (s == "span") {
        *out = DisplayTarget::Span;
        return true;
    }
    return false;
}

bool LayoutEngine::Add(UiNode node, std::string *error) {
    if (node.id.empty()) {
        if (error) *error = "layout node needs an id";
        return false;
    }
    for (UiNode &existing : nodes_) {
        if (existing.id == node.id) {
            existing = std::move(node);
            return true;
        }
    }
    nodes_.push_back(std::move(node));
    return true;
}

bool LayoutEngine::Parse(const std::string &text, std::string *error) {
    LayoutEngine parsed;
    std::istringstream in(text);
    std::string line;
    int lineno = 0;
    while (std::getline(in, line)) {
        ++lineno;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream ls(line);
        std::string id, target_s, ref_s;
        if (!(ls >> id)) continue;
        ls >> target_s >> ref_s;
        UiNode n;
        n.id = id;
        if (!ParseDisplayTarget(target_s, &n.target)) {
            if (error) {
                *error = "layout line " + std::to_string(lineno) + ": bad target '" + target_s + "'";
            }
            return false;
        }
        if (ref_s == "combined" || ref_s == "span") {
            n.ref = AnchorRef::Combined;
        } else if (ref_s == "screen") {
            n.ref = AnchorRef::Screen;
        } else {
            if (error) {
                *error = "layout line " + std::to_string(lineno) + ": bad anchor ref '" + ref_s + "'";
            }
            return false;
        }
        int stretch = 0;
        if (!(ls >> n.anchor_x >> n.anchor_y >> n.pivot_x >> n.pivot_y >> n.off_x >> n.off_y >>
              n.w >> n.h >> n.scale >> stretch >> n.z)) {
            if (error) {
                *error = "layout line " + std::to_string(lineno) + ": expected 11 numeric fields";
            }
            return false;
        }
        n.stretch_w = stretch != 0;
        n.margin_l = n.off_x;
        n.margin_r = n.off_x;
        if (ls) {
            // Optional margins for stretch nodes.
            float ml = 0.0f, mr = 0.0f;
            if (ls >> ml >> mr) {
                n.margin_l = ml;
                n.margin_r = mr;
            }
        }
        if (!parsed.Add(std::move(n), error)) return false;
    }
    nodes_ = std::move(parsed.nodes_);
    return true;
}

bool LayoutEngine::Merge(const std::string &text, bool override_existing, std::string *error) {
    LayoutEngine parsed;
    if (!parsed.Parse(text, error)) return false;
    for (UiNode &n : parsed.nodes_) {
        const UiNode *existing = Find(n.id);
        if (existing != nullptr && !override_existing) continue;
        Add(std::move(n), error);
    }
    return true;
}

const UiNode *LayoutEngine::Find(const std::string &id) const {
    for (const UiNode &n : nodes_) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

std::vector<SolvedNode> LayoutEngine::Solve(const LayoutInput &in) const {
    std::vector<SolvedNode> out;
    out.reserve(nodes_.size());
    const float ui = in.ui_scale > 0.0f ? in.ui_scale : 1.0f;
    for (const UiNode &n : nodes_) {
        if (!n.visible) continue;
        RectF ref;
        if (n.ref == AnchorRef::Combined || n.target == DisplayTarget::Span) {
            ref = in.combined;
            if (ref.empty()) ref = in.primary;
        } else if (n.target == DisplayTarget::Secondary) {
            ref = in.secondary.empty() ? in.primary : in.secondary;
        } else {
            ref = in.primary;
        }
        const float scale = n.scale * ui;
        RectF r;
        r.h = n.h * scale;
        if (n.stretch_w) {
            r.x = ref.x + n.margin_l * scale;
            r.w = std::max(0.0f, ref.w - (n.margin_l + n.margin_r) * scale);
        } else {
            r.w = n.w * scale;
            r.x = ref.x + n.anchor_x * ref.w - n.pivot_x * r.w + n.off_x * scale;
        }
        r.y = ref.y + n.anchor_y * ref.h - n.pivot_y * r.h + n.off_y * scale;
        out.push_back(SolvedNode{&n, r});
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const SolvedNode &a, const SolvedNode &b) { return a.node->z < b.node->z; });
    return out;
}

// Layout tables. Geometry mirrors the original screens: the dialog box is
// 256x64 at the bottom of the touch panel, the battle command list is
// 256x56 bottom-right, HP bars sit at the left of the upper panel, etc.
// In Expanded mode the lower-panel elements keep their size but are anchored
// to the edges of the expanded canvas so the 3D view is never covered in the
// centre, where the player looks.
const char *LayoutEngine::DefaultExpandedLayout() {
    // id             target    ref       ax    ay    px    py    ox   oy    w    h   scale stretch z
    return R"LAYOUT(# HG/SS expanded-mode interface anchors (DS pixel units)
dialog_box        span      combined  0.00  1.00  0.00  1.00    0  -12  256   64  1.00 0  90
battle_menu       span      combined  1.00  1.00  1.00  1.00  -10 -10  246   56  1.00 0  95
hp_bar            primary   screen    0.00  0.00  0.00  0.00    8   8   104   14  1.00 0  40
mon_info          primary   screen    0.00  0.00  0.00  0.00    8  26   168   40  1.00 0  39
trainer_info      primary   screen    1.00  1.00  1.00  1.00  -10 -44  152   40  1.00 0  38
party_screen      span      combined  0.50  0.50  0.50  0.50    0    0  472  176  1.00 0  80
bag               span      combined  0.50  0.50  0.50  0.50    0    0  472  176  1.00 0  80
pokedex           span      combined  0.50  0.50  0.50  0.50    0    0  472  176  1.00 0  80
pokegear          span      combined  0.50  0.50  0.50  0.50    0    0  472  176  1.00 0  80
status_screen     span      combined  0.50  0.50  0.50  0.50    0    0  472  176  1.00 0  80
save_menu         secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  85
notifications     primary   screen    0.50  0.00  0.50  0.00    0    6  160   28  1.00 0  60
)LAYOUT";
}

const char *LayoutEngine::DefaultClassicLayout() {
    return R"LAYOUT(# HG/SS classic DS-mode interface anchors
dialog_box        secondary screen    0.00  1.00  0.00  1.00    0    0  256   64  1.00 0  90
battle_menu       secondary screen    1.00  1.00  1.00  1.00    0    0  256   56  1.00 0  95
hp_bar            primary   screen    0.00  0.00  0.00  0.00    8    8  104   14  1.00 0  40
mon_info          primary   screen    0.00  0.00  0.00  0.00    8   26  168   40  1.00 0  39
trainer_info      primary   screen    1.00  1.00  1.00  1.00    0  -40  152   40  1.00 0  38
party_screen      secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  80
bag               secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  80
pokedex           secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  80
pokegear          secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  80
status_screen     secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  80
save_menu         secondary screen    0.50  0.50  0.50  0.50    0    0  256  192  1.00 0  85
notifications     primary   screen    0.50  0.00  0.50  0.00    0    6  160   28  1.00 0  60
)LAYOUT";
}

}  // namespace hgport
