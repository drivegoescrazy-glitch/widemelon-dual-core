// Anchor-based UI layout for the widescreen/dual-panel presentation.
//
// The original game positions every window in DS pixels on a 256x192 panel.
// Rather than editing hundreds of call sites, each interface element is
// described once by an anchor rule (which panel edge it is tied to, its
// pivot, offsets, size, scale and which physical display it belongs to).
// The solver produces final rectangles for the current display geometry and
// presentation mode.
#ifndef HGPORT_LAYOUT_H
#define HGPORT_LAYOUT_H

#include <string>
#include <vector>

#include "hgport/common.h"

namespace hgport {

enum class AnchorRef {
    Screen = 0,  // the logical screen the node targets
    Combined = 1,  // the whole expanded canvas (spans both panels)
};

struct UiNode {
    std::string id;
    DisplayTarget target = DisplayTarget::Primary;
    AnchorRef ref = AnchorRef::Screen;
    float anchor_x = 0.0f;  // 0..1 across the reference rect
    float anchor_y = 0.0f;
    float pivot_x = 0.0f;  // 0..1 across the node's own box
    float pivot_y = 0.0f;
    float off_x = 0.0f;    // DS pixels, positive right/down
    float off_y = 0.0f;
    float w = 0.0f;        // DS pixels; 0 = intrinsic (renderer decides)
    float h = 0.0f;
    float scale = 1.0f;
    bool stretch_w = false;  // fill reference width minus margins
    float margin_l = 0.0f;
    float margin_r = 0.0f;
    int z = 0;
    bool visible = true;
};

struct LayoutInput {
    RectF primary;    // logical rect of the primary panel, in DS units
    RectF secondary;  // logical rect of the secondary panel, in DS units
    RectF combined;   // expanded canvas (may include the hinge gap band)
    float ui_scale = 1.0f;  // user UI scale, independent from node scale
};

struct SolvedNode {
    const UiNode *node = nullptr;
    RectF rect;
};

// Parses the compact line-based layout format:
//   <id> <target> <ref> <ax> <ay> <px> <py> <ox> <oy> <w> <h> <scale> <stretch> <zlayer>
// Blank lines and '#' comments are ignored.
class LayoutEngine {
public:
    bool Add(UiNode node, std::string *error);
    bool Parse(const std::string &text, std::string *error);
    // Adds nodes from `text`, keeping existing ones on id conflicts only when
    // `override_existing` is false.
    bool Merge(const std::string &text, bool override_existing, std::string *error);

    std::vector<SolvedNode> Solve(const LayoutInput &in) const;
    const UiNode *Find(const std::string &id) const;
    size_t size() const { return nodes_.size(); }
    std::vector<UiNode> &nodes() { return nodes_; }

    // Built-in HG/SS interface set, one table per presentation mode.
    static const char *DefaultExpandedLayout();
    static const char *DefaultClassicLayout();

private:
    std::vector<UiNode> nodes_;
};

const char *DisplayTargetName(DisplayTarget t);
bool ParseDisplayTarget(const std::string &s, DisplayTarget *out);

}  // namespace hgport

#endif  // HGPORT_LAYOUT_H
