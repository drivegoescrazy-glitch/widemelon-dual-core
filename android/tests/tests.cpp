// Host test suite for the platform layer. Built and run by CTest without the
// Android SDK: it exercises the same sources the APK uses.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "hgport/hash.h"
#include "hgport/input.h"
#include "hgport/layout.h"
#include "hgport/rom.h"
#include "hgport/timing.h"
#include "hgport/widescreen.h"
#include "rom_internal.h"

namespace fs = std::filesystem;
using namespace hgport;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                        \
    } while (0)

#define CHECK_NEAR(a, b, eps) CHECK(std::fabs((a) - (b)) <= (eps))

static void Section(const char *name) { std::printf("[test] %s\n", name); }

static void Put16(std::vector<uint8_t> &v, uint16_t x) {
    v.push_back(static_cast<uint8_t>(x & 0xFF));
    v.push_back(static_cast<uint8_t>(x >> 8));
}
static void Put32(std::vector<uint8_t> &v, uint32_t x) {
    Put16(v, static_cast<uint16_t>(x & 0xFFFF));
    Put16(v, static_cast<uint16_t>(x >> 16));
}
static void Patch32(std::vector<uint8_t> &v, size_t at, uint32_t x) {
    v[at + 0] = static_cast<uint8_t>(x & 0xFF);
    v[at + 1] = static_cast<uint8_t>((x >> 8) & 0xFF);
    v[at + 2] = static_cast<uint8_t>((x >> 16) & 0xFF);
    v[at + 3] = static_cast<uint8_t>((x >> 24) & 0xFF);
}

// ---------------------------------------------------------------------------
static void TestHashes() {
    Section("hash primitives");
    CHECK(Sha256Hex("abc", 3) ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(Sha256Hex("", 0) ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(Sha1Hex("abc", 3) == "a9993e364706816aba3e25717850c26c9cd0d89d");
    // Streaming must match one-shot across block boundaries.
    std::vector<uint8_t> blob(1000, 0x5A);
    Sha256 streamed;
    for (size_t i = 0; i < blob.size(); i += 37) {
        const size_t len = std::min<size_t>(37, blob.size() - i);
        streamed.Update(blob.data() + i, len);
    }
    CHECK(streamed.HexFinal() == Sha256Hex(blob.data(), blob.size()));
}

// ---------------------------------------------------------------------------
static std::vector<uint8_t> MakeFnt() {
    // root (dir 0) contains "data/" (dir 1); dir 1 contains "map.bin".
    std::vector<uint8_t> fnt;
    // Two directory headers: offsets patched later.
    const size_t dir_table = 0;
    const size_t root_contents = 16;
    for (int i = 0; i < 2; ++i) {
        Put32(fnt, 0);  // contents offset
        Put16(fnt, 0);  // first file
        Put16(fnt, 0);  // parent
    }
    // Root contents: "data" (dir, id 0xF001), terminator.
    std::vector<uint8_t> root;
    root.push_back(static_cast<uint8_t>(4 | 0x80));
    const char *name = "data";
    root.insert(root.end(), name, name + 4);
    Put16(root, 0xF001);
    root.push_back(0x00);
    // Subdir contents: "map.bin", terminator.
    std::vector<uint8_t> sub;
    sub.push_back(7);
    const char *file = "map.bin";
    sub.insert(sub.end(), file, file + 7);
    sub.push_back(0x00);

    const size_t sub_contents = root_contents + root.size();
    fnt.insert(fnt.end(), root.begin(), root.end());
    fnt.insert(fnt.end(), sub.begin(), sub.end());
    Patch32(fnt, dir_table + 0, static_cast<uint32_t>(root_contents));
    Patch32(fnt, dir_table + 8, static_cast<uint32_t>(sub_contents));
    // root first file = 0, parent = ndirs(2); dir1 first file = 0, parent = 0xF000
    fnt[4] = 0;
    fnt[5] = 0;
    fnt[6] = 2;
    fnt[7] = 0;
    fnt[12] = 0;
    fnt[13] = 0;
    fnt[14] = 0x00;
    fnt[15] = 0xF0;
    return fnt;
}

static void TestFnt() {
    Section("FNT parsing");
    const std::vector<uint8_t> fnt = MakeFnt();
    std::vector<detail::RomFile> files;
    std::string err;
    CHECK(detail::ParseFnt(fnt, &files, &err));
    CHECK(files.size() == 1);
    if (!files.empty()) {
        CHECK(files[0].path == "data/map.bin");
        CHECK(files[0].id == 0);
    }
    // Truncated table must be rejected, not crash.
    std::vector<uint8_t> broken = fnt;
    broken.resize(4);
    files.clear();
    CHECK(!detail::ParseFnt(broken, &files, &err));
}

// ---------------------------------------------------------------------------
static std::vector<uint8_t> MakeNarc() {
    // BTNF: one directory, two named members.
    std::vector<uint8_t> btnf;
    btnf.insert(btnf.end(), {'B', 'T', 'N', 'F'});
    const size_t size_at = btnf.size();
    Put32(btnf, 0);
    // Directory table: root entry (offset to contents, first file, parent=1).
    Put32(btnf, 16);
    Put16(btnf, 0);
    Put16(btnf, 1);
    // Contents
    btnf.push_back(5);
    const char *n1 = "a.bin";
    btnf.insert(btnf.end(), n1, n1 + 5);
    btnf.push_back(5);
    const char *n2 = "b.bin";
    btnf.insert(btnf.end(), n2, n2 + 5);
    btnf.push_back(0);
    Patch32(btnf, size_at, static_cast<uint32_t>(btnf.size()));

    std::vector<uint8_t> gmif;
    gmif.insert(gmif.end(), {'G', 'M', 'I', 'F'});
    const size_t gsize_at = gmif.size();
    Put32(gmif, 0);
    for (int i = 0; i < 8; ++i) gmif.push_back(static_cast<uint8_t>(0xA0 + i));
    for (int i = 0; i < 4; ++i) gmif.push_back(static_cast<uint8_t>(0xB0 + i));
    Patch32(gmif, gsize_at, static_cast<uint32_t>(gmif.size()));

    std::vector<uint8_t> narc;
    narc.insert(narc.end(), {'N', 'A', 'R', 'C'});
    Put16(narc, 0xFFFE);
    Put16(narc, 0x0100);
    const size_t narc_size_at = narc.size();
    Put32(narc, 0);
    Put16(narc, 0x10);
    Put16(narc, 3);
    // BTAF
    narc.insert(narc.end(), {'B', 'T', 'A', 'F'});
    Put32(narc, 0x0C + 2 * 8);
    Put16(narc, 2);
    Put16(narc, 0);
    Put32(narc, 0);
    Put32(narc, 8);
    Put32(narc, 8);
    Put32(narc, 12);
    narc.insert(narc.end(), btnf.begin(), btnf.end());
    narc.insert(narc.end(), gmif.begin(), gmif.end());
    Patch32(narc, narc_size_at, static_cast<uint32_t>(narc.size()));
    return narc;
}

static void TestNarc() {
    Section("NARC parsing");
    const std::vector<uint8_t> narc = MakeNarc();
    const fs::path tmp = fs::temp_directory_path() / "hgport_test.narc";
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char *>(narc.data()),
                  static_cast<std::streamsize>(narc.size()));
    }
    FILE *f = std::fopen(tmp.string().c_str(), "rb");
    CHECK(f != nullptr);
    if (f) {
        detail::NarcIndex idx;
        std::string err;
        CHECK(detail::ParseNarc(f, 0, narc.size(), &idx, &err));
        CHECK(idx.members.size() == 2);
        CHECK(idx.named);
        if (idx.members.size() == 2) {
            CHECK(idx.members[0].name == "a.bin");
            CHECK(idx.members[0].start == 0 && idx.members[0].end == 8);
            CHECK(idx.members[1].name == "b.bin");
            CHECK(idx.members[1].start == 8 && idx.members[1].end == 12);
            // GMIF payload begins right after the "GMIF" chunk header.
            size_t gmif_pos = 0;
            for (size_t i = 0; i + 4 <= narc.size(); ++i) {
                if (std::memcmp(&narc[i], "GMIF", 4) == 0) {
                    gmif_pos = i;
                    break;
                }
            }
            CHECK(gmif_pos > 0);
            CHECK(idx.data_start == gmif_pos + 8);
        }
        std::fclose(f);
    }

    // A member that claims to extend past the GMIF payload must be rejected.
    std::vector<uint8_t> bad = MakeNarc();
    Patch32(bad, 0x24, 0xFFFF);  // second BTAF entry end
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char *>(bad.data()),
                  static_cast<std::streamsize>(bad.size()));
    }
    f = std::fopen(tmp.string().c_str(), "rb");
    CHECK(f != nullptr);
    if (f) {
        detail::NarcIndex idx;
        std::string err;
        CHECK(!detail::ParseNarc(f, 0, bad.size(), &idx, &err));
        CHECK(!err.empty());
        std::fclose(f);
    }
    fs::remove(tmp);
}

// ---------------------------------------------------------------------------
static void TestHeaderAndRejection() {
    Section("NDS header parse and rejection");
    const std::vector<uint8_t> rom = [] {
        std::vector<uint8_t> v(0x2000, 0);
        // Build a minimal valid header at the start.
        std::memcpy(v.data(), "POKEMON SS", 10);
        std::memcpy(v.data() + 12, "IPGE", 4);
        std::memcpy(v.data() + 16, "01", 2);
        Patch32(v, 0x20, 0x200);
        Patch32(v, 0x24, 0x02000000);
        Patch32(v, 0x2C, 0x1000);
        Patch32(v, 0x30, 0x1200);
        Patch32(v, 0x34, 0x02380000);
        Patch32(v, 0x3C, 0x800);
        Patch32(v, 0x40, 0x1A00);
        Patch32(v, 0x44, 0x100);
        Patch32(v, 0x48, 0x1B00);
        Patch32(v, 0x4C, 16);
        Patch32(v, 0x80, 0x2000);
        return v;
    }();
    NdsHeader h;
    std::string err;
    CHECK(ParseNdsHeader(rom.data(), rom.size(), h, &err));
    CHECK(h.valid);
    CHECK(std::strcmp(h.game_code, "IPGE") == 0);
    CHECK(h.fat_size == 16);

    // A header pointing past the end of the file is a truncated dump.
    std::vector<uint8_t> cut(rom.begin(), rom.begin() + 0x1000);
    CHECK(!ParseNdsHeader(cut.data(), cut.size(), h, &err));

    // A file that is not a ROM at all is rejected before hashing.
    const fs::path tmp = fs::temp_directory_path() / "hgport_notarom.nds";
    {
        std::ofstream out(tmp, std::ios::binary);
        const char junk[64] = {0};
        out.write(junk, sizeof(junk));
    }
    const RomInspection info = InspectRom(tmp.string());
    CHECK(!info.supported);
    CHECK(!info.error.empty());
    fs::remove(tmp);

    // Malformed overlay table is rejected.
    std::vector<uint8_t> bad_ovt = rom;
    Patch32(bad_ovt, 0x50, 0x1F00);
    Patch32(bad_ovt, 0x54, 0x400);
    CHECK(!ParseNdsHeader(bad_ovt.data(), bad_ovt.size(), h, &err));
}

// ---------------------------------------------------------------------------
static void TestLayout() {
    Section("anchor layout");
    LayoutEngine engine;
    std::string err;
    CHECK(engine.Parse(LayoutEngine::DefaultExpandedLayout(), &err));
    CHECK(engine.size() >= 12);
    for (const char *id : {"hp_bar", "battle_menu", "dialog_box", "party_screen", "pokedex",
                           "pokegear", "save_menu", "notifications"}) {
        CHECK(engine.Find(id) != nullptr);
    }

    LayoutInput in;
    in.primary = RectF{0, 0, 356.0f, 192.0f};    // 1920x1080 at 5.39 px/DS px
    in.secondary = RectF{230.0f, 0, 230.0f, 192.0f};
    in.combined = RectF{0, 0, 600.0f, 192.0f};
    const auto solved = engine.Solve(in);
    CHECK(solved.size() == engine.size());

    const SolvedNode *dialog = nullptr;
    const SolvedNode *hp = nullptr;
    for (const auto &s : solved) {
        if (s.node->id == "dialog_box") dialog = &s;
        if (s.node->id == "hp_bar") hp = &s;
    }
    CHECK(dialog != nullptr && hp != nullptr);
    if (dialog) {
        // Dialogue stays glued to the bottom of the expanded canvas.
        CHECK_NEAR(dialog->rect.bottom(), 192.0f - 12.0f, 0.01f);
        CHECK(dialog->rect.w >= 250.0f);
        CHECK(dialog->rect.x >= 0.0f);
    }
    if (hp) {
        CHECK_NEAR(hp->rect.x, 8.0f, 0.01f);
        CHECK_NEAR(hp->rect.y, 8.0f, 0.01f);
    }

    // UI scale must scale size and offsets, not the anchor ratio.
    in.ui_scale = 2.0f;
    const auto scaled = engine.Solve(in);
    for (const auto &s : scaled) {
        if (s.node->id == "hp_bar") {
            CHECK_NEAR(s.rect.x, 16.0f, 0.01f);
            CHECK_NEAR(s.rect.w, 208.0f, 0.01f);
        }
    }

    // Classic table anchors the dialogue box to the touch panel.
    LayoutEngine classic;
    CHECK(classic.Parse(LayoutEngine::DefaultClassicLayout(), &err));
    LayoutInput cin;
    cin.primary = RectF{0, 0, 256, 192};
    cin.secondary = RectF{0, 192, 256, 192};
    cin.combined = RectF{0, 0, 256, 384};
    bool found = false;
    for (const auto &s : classic.Solve(cin)) {
        if (s.node->id == "dialog_box") {
            found = true;
            CHECK(s.rect.y >= 192.0f);  // lower panel
        }
    }
    CHECK(found);

    // Malformed input is reported, not silently accepted.
    LayoutEngine bad;
    CHECK(!bad.Parse("hp_bar nowhere screen 0 0 0 0 0 0 0 0 1 0 0", &err));
    CHECK(!bad.Parse("hp_bar primary screen 0 0 0", &err));
}

// ---------------------------------------------------------------------------
static void TestWidescreen() {
    Section("widescreen camera and dual layout");
    CameraLens lens;
    lens.fovy_rad = FxAngleToRadians(0x2000);  // 45 degrees
    CHECK_NEAR(lens.fovy_rad * 180.0 / kPi, 45.0, 0.001);

    CameraLens wide = lens;
    wide.aspect = 16.0 / 9.0;
    CHECK_NEAR(wide.HorizontalFov() * 180.0 / kPi, 72.73, 0.1);
    CHECK_NEAR(wide.HorizontalStretch(), (16.0 / 9.0) / (4.0 / 3.0), 1e-9);

    // A 16:9 view must see scenery outside the 4:3 frustum while keeping the
    // same vertical extent and depth. Test at 100 units depth.
    const double depth = 300.0;
    const double half_h = std::tan(lens.fovy_rad * 0.5) * depth;
    const double classic_half_w = half_h * (4.0 / 3.0);
    const double wide_half_w = half_h * wide.aspect;
    CHECK(wide_half_w > classic_half_w);
    // Vertical extent is identical: this is the no-crop/no-stretch invariant.
    CHECK_NEAR(wide_half_w / wide.aspect, classic_half_w / (4.0 / 3.0), 1e-9);

    // Camera at the origin looking down -Z, so a view-space depth of `depth`
    // corresponds to world z = -depth.
    const Mat4 view = LookAtMatrix((const float[3]){0, 0, 0}, (const float[3]){0, 0, -1},
                                   (const float[3]){0, 1, 0});
    const Mat4 proj_classic = PerspectiveMatrix(lens);
    const Mat4 proj_wide = PerspectiveMatrix(wide);
    Frustum fc, fw;
    fc.FromViewProjection(Multiply(proj_classic, view));
    fw.FromViewProjection(Multiply(proj_wide, view));
    // Edge of the classic frustum (real additional scenery in wide mode).
    const float edge_x = static_cast<float>(classic_half_w * 0.98);
    const float edge_z = static_cast<float>(-depth);
    CHECK(fc.TestPoint(edge_x, 0.0f, edge_z));
    CHECK(fw.TestPoint(edge_x, 0.0f, edge_z));
    const float extra_x = static_cast<float>((classic_half_w + wide_half_w) * 0.5);
    CHECK(!fc.TestPoint(extra_x, 0.0f, edge_z));
    CHECK(fw.TestPoint(extra_x, 0.0f, edge_z));
    CHECK(fw.TestSphere(extra_x, 0.0f, edge_z, 10.0f));

    // Dual layout: 1920x1080 + 1240x1080 with a 40 px hinge gap.
    const RectF primary{0, 0, 1920, 1080};
    const RectF secondary{0, 0, 1240, 1080};
    const DualLayout layout =
        ComputeDualLayout(ScreenMode::Expanded, primary, secondary, 40.0f, true, true, 1.0f);
    CHECK(layout.has_secondary);
    CHECK(!layout.classic);
    CHECK_NEAR(layout.scale, 5.0f, 1e-6);  // floor(1080/192) == 5
    CHECK_NEAR(layout.canvas.w, (1920.0f + 40.0f + 1240.0f) / 5.0f, 1e-3);
    CHECK_NEAR(layout.canvas.h, 192.0f, 1e-6);
    CHECK_NEAR(layout.primary_slice.w, (1920.0f / 5.0f) / layout.canvas.w, 1e-5);
    CHECK_NEAR(layout.secondary_slice.x,
               (1920.0f / 5.0f + 40.0f / 5.0f) / layout.canvas.w, 1e-5);
    // Slices are contiguous apart from the hinge band, and never overlap.
    CHECK_NEAR(layout.primary_slice.x + layout.primary_slice.w + 40.0f / 5.0f / layout.canvas.w,
               layout.secondary_slice.x, 1e-5);
    CHECK(layout.secondary_slice.x + layout.secondary_slice.w <= 1.0001f);
    CHECK(ExpandedAspect(layout) > 2.9);  // ~2.94:1

    // Compact gap: no dead band, still no overlap.
    const DualLayout compact =
        ComputeDualLayout(ScreenMode::Expanded, primary, secondary, 40.0f, true, false, 1.0f);
    CHECK_NEAR(compact.secondary_slice.x, compact.primary_slice.w, 1e-5);
    CHECK_NEAR(compact.gap_band, 0.0f, 1e-6);

    // Integer scaling keeps DS pixels whole.
    for (const DualLayout *l : {&layout, &compact}) {
        CHECK_NEAR(l->primary_dst.h / 192.0f, std::floor(l->primary_dst.h / 192.0f), 1e-4);
        CHECK_NEAR(l->primary_dst.w, 1920.0f, 1e-3);
    }

    // Classic mode: two 4:3 screens, each with its own full slice.
    const DualLayout classic =
        ComputeDualLayout(ScreenMode::ClassicDs, primary, secondary, 0.0f, true, true, 1.0f);
    CHECK(classic.classic);
    CHECK_NEAR(classic.primary_dst.w / classic.primary_dst.h, 4.0 / 3.0, 1e-3);
    CHECK_NEAR(classic.secondary_dst.w / classic.secondary_dst.h, 4.0 / 3.0, 1e-3);
    CHECK_NEAR(classic.scale, 5.0f, 1e-6);

    // Touch round trip on the lower panel (both modes).
    float ds_x = 0, ds_y = 0;
    bool sub = false;
    // Centre of the secondary destination rect.
    const float cx = classic.secondary_dst.x + classic.secondary_dst.w * 0.5f;
    const float cy = classic.secondary_dst.y + classic.secondary_dst.h * 0.5f;
    CHECK(MapTouchToDs(classic, ScreenMode::ClassicDs, true, cx, cy, &ds_x, &ds_y, &sub));
    CHECK_NEAR(ds_x, 128.0f, 0.6);
    CHECK_NEAR(ds_y, 96.0f, 0.6);
    CHECK(sub);

    const float ex = layout.secondary_dst.x + layout.secondary_dst.w * 0.5f;
    const float ey = layout.secondary_dst.y + layout.secondary_dst.h * 0.5f;
    CHECK(MapTouchToDs(layout, ScreenMode::Expanded, true, ex, ey, &ds_x, &ds_y, &sub));
    CHECK_NEAR(ds_x, 128.0f, 0.8);
    CHECK_NEAR(ds_y, 96.0f, 0.8);
    // Outside the letterbox is not a touch.
    CHECK(!MapTouchToDs(classic, ScreenMode::ClassicDs, true, -50.0f, 10.0f, &ds_x, &ds_y, &sub));

    // True fullscreen bottom screen: the lower panel is filled by its own view
    // at the panel's aspect ratio, so nothing is stretched and nothing cut.
    CHECK(!classic.secondary_fullscreen);
    const DualLayout filled =
        ComputeDualLayout(ScreenMode::ClassicDs, primary, secondary, 0.0f, true, true, 1.0f, true);
    CHECK(filled.secondary_fullscreen);
    CHECK_NEAR(filled.secondary_dst.x, secondary.x, 1e-4);
    CHECK_NEAR(filled.secondary_dst.y, secondary.y, 1e-4);
    CHECK_NEAR(filled.secondary_dst.w, secondary.w, 1e-4);
    CHECK_NEAR(filled.secondary_dst.h, secondary.h, 1e-4);
    // The view matches the panel aspect, so one uniform scale fills it exactly.
    const float panel_aspect = secondary.w / secondary.h;
    CHECK_NEAR(filled.secondary_view.w / filled.secondary_view.h, panel_aspect, 1e-4);
    CHECK_NEAR(secondary.w / filled.secondary_view.w, secondary.h / filled.secondary_view.h,
               1e-4);
    // 1240x1080 is narrower than 4:3, so the view keeps the whole DS width and
    // gains height: the extra band is new scenery, never lost content.
    CHECK(filled.secondary_view.w >= 256.0f - 1e-4f);
    CHECK(filled.secondary_view.h >= 192.0f - 1e-4f);
    CHECK_NEAR(filled.secondary_view.w, 256.0f, 1e-4);
    CHECK(filled.secondary_view.h > 192.0f);
    // Centred on the DS screen.
    CHECK_NEAR(filled.secondary_view.x + filled.secondary_view.w * 0.5f, 128.0f, 1e-4);
    CHECK_NEAR(filled.secondary_view.y + filled.secondary_view.h * 0.5f, 96.0f, 1e-4);
    // The top screen keeps its native proportions.
    CHECK_NEAR(filled.primary_dst.w, classic.primary_dst.w, 1e-4);
    CHECK_NEAR(filled.primary_dst.h, classic.primary_dst.h, 1e-4);
    // The whole panel is the touch surface; its centre is the DS centre.
    CHECK(MapTouchToDs(filled, ScreenMode::ClassicDs, true, 0.0f, 0.0f, &ds_x, &ds_y, &sub));
    CHECK(MapTouchToDs(filled, ScreenMode::ClassicDs, true, 620.0f, 540.0f, &ds_x, &ds_y, &sub));
    CHECK_NEAR(ds_x, 128.0f, 0.6);
    CHECK_NEAR(ds_y, 96.0f, 0.6);
    CHECK(sub);
    // The band above the DS screen (letterbox before) now maps above it, so a
    // tap there is not silently swallowed as a corner of the screen.
    CHECK(MapTouchToDs(filled, ScreenMode::ClassicDs, true, 620.0f, 8.0f, &ds_x, &ds_y, &sub));
    CHECK(ds_y < 0.0f);

    // Camera: keep the 4:3 horizontal extent instead of squashing it, by opening
    // the vertical field of view for a panel that is not wide.
    const double base_fovy = FxAngleToRadians(0x2000);
    const double view_aspect = filled.secondary_view.w / filled.secondary_view.h;
    const double bottom_fovy = SecondaryViewFovy(base_fovy, view_aspect);
    CHECK(bottom_fovy > base_fovy);
    CHECK_NEAR(std::tan(bottom_fovy * 0.5) * view_aspect,
               std::tan(base_fovy * 0.5) * (4.0 / 3.0), 1e-6);
    // A panel wider than 4:3 keeps the vertical FOV and widens horizontally.
    CHECK_NEAR(SecondaryViewFovy(base_fovy, 2.0), base_fovy, 1e-9);
    const DualLayout wide_panel =
        ComputeDualLayout(ScreenMode::ClassicDs, primary, RectF{0.0f, 0.0f, 1600.0f, 720.0f},
                          0.0f, true, true, 1.0f, true);
    CHECK(wide_panel.secondary_view.w > 256.0f);
    CHECK_NEAR(wide_panel.secondary_view.h, 192.0f, 1e-4);
    CHECK_NEAR(wide_panel.secondary_view.w / wide_panel.secondary_view.h, 1600.0f / 720.0f,
               1e-4);

    // Expanded mode fills the panel the same way, with the same view.
    const DualLayout filled_expanded =
        ComputeDualLayout(ScreenMode::Expanded, primary, secondary, 40.0f, true, true, 1.0f, true);
    CHECK(filled_expanded.secondary_fullscreen);
    CHECK_NEAR(filled_expanded.secondary_dst.w, secondary.w, 1e-4);
    CHECK_NEAR(filled_expanded.secondary_dst.h, secondary.h, 1e-4);
    CHECK_NEAR(filled_expanded.secondary_view.w, filled.secondary_view.w, 1e-4);
    CHECK_NEAR(filled_expanded.secondary_view.h, filled.secondary_view.h, 1e-4);
    // With no second panel there is nothing to fill.
    const DualLayout single =
        ComputeDualLayout(ScreenMode::Expanded, primary, RectF{}, 0.0f, true, true, 1.0f, true);
    CHECK(!single.secondary_fullscreen);
    CHECK(single.secondary_view.empty());

    // Frustum AABB culling accepts objects straddling a plane.
    const float mn[3] = {-1000, -1000, -1000};
    const float mx[3] = {1000, 1000, 1000};
    CHECK(fw.TestAabb(mn, mx));
    const float far_mn[3] = {0, 0, 5000};
    const float far_mx[3] = {10, 10, 5010};
    CHECK(!fw.TestAabb(far_mn, far_mx));
}

// ---------------------------------------------------------------------------
static void TestTiming() {
    Section("frame pacing (no speed-up at high refresh)");
    FramePacer pacer(kDsRefreshHz);
    const uint64_t start = 1000;
    pacer.Reset(start);
    int frames = 0;
    // Simulate 10 seconds of a 120 Hz panel.
    const double hz = 120.0;
    for (int i = 1; i <= static_cast<int>(hz * 10); ++i) {
        const uint64_t now = start + static_cast<uint64_t>(i * (1e9 / hz));
        frames += pacer.Advance(now).logic_steps;
    }
    const int expected = static_cast<int>(std::floor(kDsRefreshHz * 10 - 0.5));
    CHECK(std::abs(frames - expected) <= 2);
    CHECK(frames < static_cast<int>(hz * 10));  // did not run at panel rate

    // A long stall must not fast-forward the game.
    FramePacer stall(kDsRefreshHz);
    stall.Reset(0);
    const auto step = stall.Advance(5ull * 1000000000ull);
    CHECK(step.logic_steps <= 3);
    CHECK(step.dropped);

    // Fractional alpha stays in [0,1).
    FramePacer fine(kDsRefreshHz);
    fine.Reset(0);
    fine.Advance(16666666ull);
    const auto s2 = fine.Advance(16666666ull * 2);
    CHECK(s2.alpha >= 0.0 && s2.alpha < 1.0);
}

// ---------------------------------------------------------------------------
static void TestManifestValidation() {
    Section("install manifest validation");
    const fs::path root = fs::temp_directory_path() / "hgport_install_test";
    fs::remove_all(root);
    fs::create_directories(root / "install" / "assets" / "data");
    fs::create_directories(root / "install" / "rom");
    {
        std::ofstream rom(root / "install" / "rom" / "base.nds", std::ios::binary);
        rom << "not a real rom";
    }
    {
        std::ofstream a(root / "install" / "assets" / "data" / "map.bin", std::ios::binary);
        a << "hello";
    }
    const std::string asset_sha = Sha256Hex("hello", 5);
    {
        std::ofstream m(root / "install" / "install-manifest.txt", std::ios::binary);
        m << "HGPORT-INSTALL 1\n";
        m << "release soulsilver-us\n";
        m << "rom_sha1 deadbeef\n";
        m << "rom_sha256 cafebabe\n";
        m << "rom_size 14\n";
        m << "asset_count 1\n";
        m << "narc_count 0\n";
        m << "asset 5 0 " << asset_sha << " data/map.bin\n";
        m << "end\n";
    }
    InstallStatus st = RomBootstrap::Validate(root.string(), false);
    CHECK(st.present);
    CHECK(st.intact);
    CHECK(st.release_id == "soulsilver-us");
    CHECK(st.assets == 1);

    st = RomBootstrap::Validate(root.string(), true);
    CHECK(st.intact);

    // Corrupt one byte: deep validation must notice, quick validation may not.
    {
        std::ofstream a(root / "install" / "assets" / "data" / "map.bin", std::ios::binary);
        a << "hellp";
    }
    st = RomBootstrap::Validate(root.string(), true);
    CHECK(!st.intact);
    CHECK(!st.error.empty());

    std::string err;
    CHECK(RomBootstrap::Reset(root.string(), &err));
    CHECK(!RomBootstrap::Validate(root.string(), false).present);
    fs::remove_all(root);
}

int main() {
    std::printf("HG/SS platform layer host tests\n");
    TestHashes();
    TestFnt();
    TestNarc();
    TestHeaderAndRejection();
    TestLayout();
    TestWidescreen();
    TestTiming();
    TestManifestValidation();
    std::printf("\n%d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
