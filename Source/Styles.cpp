#include "Styles.h"

namespace styles
{
const char* fillsName (int f)
{
    static const char* n[] = { "OFF", "EVERY 4", "EVERY 8", "AUTO" };
    return n[juce::jlimit (0, numFillModes - 1, f)];
}

namespace
{
// '.' = 0, '1'..'9' = 25..225 (9 = accented), 'F' = 255 anchor, '-' = drop the hit (fill maps only)
std::array<int, 16> w (const char* s)
{
    std::array<int, 16> a {};
    for (int i = 0; i < 16 && s[i] != 0; ++i)
    {
        const char c = s[i];
        a[(size_t) i] = c == 'F' ? 255 : c == '-' ? -1 : (c >= '0' && c <= '9') ? (c - '0') * 25 : 0;
    }
    return a;
}

LaneMap L (DrumLane lane, const char* body, const char* fill = nullptr)
{
    LaneMap m;
    m.lane = lane;
    m.body = w (body);
    if (fill != nullptr) { m.fill = w (fill); m.hasFill = true; }
    return m;
}

using D = DrumLane;
std::vector<StyleDef>& defs()
{
    static std::vector<StyleDef> s = []
    {
        std::vector<StyleDef> v;
        auto add = [&] (const char* name, const char* line, int bpm, float swing, bool crash, std::vector<LaneMap> lanes)
        {
            StyleDef d; d.name = name; d.line = line; d.bpm = bpm; d.swingPct = swing; d.crashAfterFill = crash; d.lanes = std::move (lanes);
            v.push_back (std::move (d));
        };
        add ("House", "4x4 kick, offbeat open hats, clap on 2 + 4", 124, 54.0f, true, {
            L (D::kick,      "F...F...F...F...", "............-..."),
            L (D::clap,      "....F.......F...", "..............5."),
            L (D::snare,     ".......2..3....2", "............5678"),
            L (D::closedHat, "2525252525252525"),
            L (D::openHat,   "..9...9...9...9.", "..............9."),
            L (D::rim,       "...3......4...2."),
            L (D::shaker,    "4747474747474747"),
            L (D::percussion,"...3...2..4...3."),
            L (D::tom,       "................", "..........4.6.78") });
        add ("Speed Garage", "4x4 with skippy snare ghosts and swung hats", 135, 57.0f, true, {
            L (D::kick,      "F...F...F...F.3.", "............-.-."),
            L (D::clap,      "....F.......F..."),
            L (D::snare,     "....7..4..4.7..4", "...........56789"),
            L (D::closedHat, "2727272727272727"),
            L (D::openHat,   "..9...9...9...9.", "..............9."),
            L (D::rim,       "...6.......6...."),
            L (D::shaker,    "3636363636363636"),
            L (D::percussion,".......3.......3") });
        add ("UK Garage 2-Step", "Kick on 1 and the & of 3, swung 16ths, ghost snares", 132, 60.0f, true, {
            L (D::kick,      "F..2...2..9...23", "..............--"),
            L (D::clap,      "....F.......F..."),
            L (D::snare,     ".2.2..3..3.2..3.", "..........4.5778"),
            L (D::closedHat, "2727272727272727"),
            L (D::openHat,   "..6...6...6...6.", "..............9."),
            L (D::rim,       "...5......5....3"),
            L (D::shaker,    ".4.4.4.4.4.4.4.4"),
            L (D::percussion,"..3.......3..3..") });
        add ("Tech House", "Rolling 4x4, percussion and a clap fill into bar 4 / 8", 126, 55.0f, true, {
            L (D::kick,      "F..2F...F..2F...", "............-..."),
            L (D::clap,      "....F.......F...", "...........6.7.8"),
            L (D::snare,     "..........3.....", "..............67"),
            L (D::closedHat, "2525252525252525"),
            L (D::openHat,   "..9...9...9...9."),
            L (D::rim,       "...7..3....7...3"),
            L (D::shaker,    "6363636363636363"),
            L (D::percussion,"..4..6.4..4..6.3", "..........5.6.78") });
        add ("Deep / Minimal", "Sparse and tight: rims, shaker, the odd ghost", 122, 54.0f, false, {
            L (D::kick,      "F...F...F...F...", "............-..."),
            L (D::clap,      "....8.......8..."),
            L (D::snare,     ".......2.......3"),
            L (D::closedHat, "..4...4...4...4."),
            L (D::openHat,   "..3.......3....."),
            L (D::rim,       "...5..3....5..3.", "...........4.567"),
            L (D::shaker,    "3.3.3.3.3.3.3.3."),
            L (D::percussion,"....3.....4...3.") });
        add ("Breaks", "Broken kick, snare on 2 + 4 with ghosts", 130, 52.0f, true, {
            L (D::kick,      "F.....4...9..3..", "..........-....."),
            L (D::clap,      "....3.......3..."),
            L (D::snare,     ".2..F..3.3..F.3.", "..........5.6789"),
            L (D::closedHat, "7373737373737373"),
            L (D::openHat,   "......5.......5."),
            L (D::percussion,"...3......3....."),
            L (D::tom,       "................", "............6.78") });
        add ("Jungle Rollers", "Rolling 2-step kick, snare on 2 + 4, busy ghost snares, shuffled hats (170 BPM)", 170, 55.0f, true, {
            L (D::kick,      "F.........8..3..", "..........-....."),
            L (D::snare,     ".3.3F.4..4.3F.43", ".........6.789F9"),
            L (D::clap,      "......2.......2."),
            L (D::closedHat, "6363636363636363"),
            L (D::openHat,   "..........5.....", "..............8."),
            L (D::shaker,    "4242424242424242"),
            L (D::percussion,"...3.......3....") });
        add ("Jungle Choppy Break", "Chopped-break style: kick, snare and ghosts all over, snare rushes into the switch", 170, 52.0f, true, {
            L (D::kick,      "F.4.......8..4..", "............-..-"),
            L (D::snare,     "..2.F..4.3.2F.45", "........6.789999"),
            L (D::clap,      "..........2....."),
            L (D::closedHat, "7.5.7.5.7.5.7.5.", "............7777"),
            L (D::openHat,   "......4.......4."),
            L (D::crash,     "3...3...3...3..."),
            L (D::percussion,".....3......3...") });
        add ("Jungle Steppers", "Half-time: one heavy snare on 3, sparse kick, space (170 BPM)", 170, 53.0f, true, {
            L (D::kick,      "F.........6.....", "..........-....."),
            L (D::snare,     ".......2F......3", "............6789"),
            L (D::closedHat, "5.5.5.5.5.5.5.5."),
            L (D::openHat,   "..............4."),
            L (D::percussion,"...3.......3...."),
            L (D::tom,       "................", "............5.67") });
        add ("Hard House", "Pounding 4x4 with the bouncing offbeat hat and snare rolls", 150, 50.0f, true, {
            L (D::kick,      "F...F...F...F..."),
            L (D::clap,      "....F.......F..."),
            L (D::snare,     "..............45", "........56677889"),
            L (D::closedHat, ".6.6.6.6.6.6.6.6"),
            L (D::openHat,   "..F...F...F...F."),
            L (D::rim,       "...4......4....."),
            L (D::percussion,".......4.......4") });
        add ("Afro House", "4x4 with clave rim, shaker 16ths and conga rhythms", 122, 56.0f, false, {
            L (D::kick,      "F...F...F...F..."),
            L (D::clap,      "....5.......5..."),
            L (D::closedHat, "..4...4...4...4."),
            L (D::openHat,   "......5.......5."),
            L (D::rim,       "8..8..8...8.8..."),
            L (D::shaker,    "8484848484848484"),
            L (D::percussion,"..7..6.7..7..6.3", "..........6.7889"),
            L (D::tom,       "...........5..6.", "............6.78") });
        add ("Disco / R&B", "4x4 kick, snare 2 + 4, open-hat tss and tom fills", 118, 52.0f, true, {
            L (D::kick,      "F...F...F...F..."),
            L (D::snare,     "....F.......F...", "............4.56"),
            L (D::clap,      "....6.......6..."),
            L (D::closedHat, "7575757575757575"),
            L (D::openHat,   "..9...9...9...9."),
            L (D::shaker,    "3333333333333333"),
            L (D::tom,       "................", "..........5.6789") });
        return v;
    }();
    return s;
}

juce::String learned;

const DrumLane styleLanes[] { D::kick, D::clap, D::snare, D::closedHat, D::openHat, D::rim, D::shaker, D::tom, D::percussion, D::crash };

float engineSwing (float pct) { return juce::jlimit (0.0f, 0.65f, ((pct - 50.0f) / 50.0f) / 0.45f); }

const LaneMap* mapFor (const StyleDef& d, DrumLane l)
{
    for (auto& m : d.lanes) if (m.lane == l) return &m;
    return nullptr;
}

bool laneTouched (const Params& p, DrumLane l) { return ! p.keep.test ((size_t) l) && (p.onlyLane < 0 || p.onlyLane == (int) l); }

float velocityFor (float level, juce::Random& r)
{
    // accents (>= 192) loud, normal hits in the middle, ghosts (< 128) clearly quieter
    const float v = level >= 192.0f ? 0.9f + 0.1f * r.nextFloat()
                  : level >= 128.0f ? 0.5f + 0.35f * (level - 128.0f) / 64.0f
                                    : 0.14f + 0.3f * juce::jlimit (0.0f, 1.0f, level / 128.0f);
    return juce::jlimit (0.05f, 1.0f, v * (0.95f + 0.1f * r.nextFloat()));
}
}

int numStyles() { return (int) defs().size(); }
const StyleDef& get (int s) { return defs()[(size_t) juce::jlimit (0, numStyles() - 1, s)]; }
juce::String learnedFrom() { return learned; }

bool isFillBar (int bar, int bars, int fills, bool* light)
{
    if (light != nullptr) *light = false;
    switch (fills)
    {
        case fills4: return bars >= 4 && (bar + 1) % 4 == 0;
        case fills8: return bars >= 8 && (bar + 1) % 8 == 0;
        case fillsAuto:
            if (bars >= 8) { if ((bar + 1) % 8 == 0) return true; if ((bar + 1) % 4 == 0) { if (light) *light = true; return true; } return false; }
            if (bars == 4) return bar == 3;
            if (bars == 2) { if (bar == 1) { if (light) *light = true; return true; } return false; }
            return false;
        default: return false;
    }
}

void generate (DrumEngine& e, const Params& p)
{
    const auto& def = get (p.style);
    const int bars = juce::jlimit (1, DrumEngine::maxBars, p.bars);
    const float T = 10.0f + (1.0f - juce::jlimit (0.0f, 1.0f, p.density)) * 230.0f;
    for (auto lane : styleLanes)
    {
        if (! laneTouched (p, lane)) continue;
        e.clearLaneSteps (lane);
        const auto* m = mapFor (def, lane);
        if (m == nullptr) continue;
        juce::Random r ((juce::int64) p.seed * 7919 + (int) lane * 104729 + 17);
        std::array<float, 16> chaos {};
        for (int bar = 0; bar < bars; ++bar)
        {
            if (bar == 0 || r.nextFloat() < p.variation)
                for (auto& c : chaos) c = r.nextFloat() * 2.0f - 1.0f;
            bool light = false;
            const bool fill = m->hasFill && isFillBar (bar, bars, p.fills, &light);
            for (int s = 0; s < 16; ++s)
            {
                int wt = m->body[(size_t) s];
                if (fill)
                {
                    const int f = m->fill[(size_t) s];
                    if (light && s < 12) {}
                    else if (f < 0) wt = 0;
                    else if (f > 0) wt = juce::jmax (wt, light ? (int) (f * 0.85f) : f);
                }
                if (wt <= 0) continue;
                const bool anchor = wt >= 255;
                const float level = anchor ? 255.0f : (float) wt + chaos[(size_t) s] * p.amount * 120.0f;
                const bool on = anchor ? p.density > 0.02f : level > T;
                if (on) e.setStep (lane, bar * 16 + s, true, velocityFor (level, r));
            }
        }
    }
    // crash on the bar after a fill
    if (def.crashAfterFill && p.fills != fillsOff && laneTouched (p, D::crash) && p.density > 0.3f)
        for (int bar = 0; bar < bars; ++bar)
            if (isFillBar (bar, bars, p.fills))
                e.setStep (D::crash, ((bar + 1) % bars) * 16, true, 0.7f);
}

void mutate (DrumEngine& e, const Params& p)
{
    const auto& def = get (p.style);
    juce::Random r ((juce::int64) p.seed * 31337 + 5);
    const int bars = juce::jlimit (1, DrumEngine::maxBars, p.bars);
    const int edits = 2 + (int) std::round (p.amount * 6.0f);
    for (int k = 0, tries = 0; k < edits && tries < 200; ++tries)
    {
        const auto& m = def.lanes[(size_t) r.nextInt ((int) def.lanes.size())];
        if (! laneTouched (p, m.lane)) continue;
        const int s = r.nextInt (16), bar = r.nextInt (bars), step = bar * 16 + s;
        const int wt = m.body[(size_t) s];
        if (wt >= 255) continue;   // never an anchor
        const bool on = e.getStep (m.lane, step).active;
        if (on) e.setStep (m.lane, step, false, 0.0f);
        else if (wt > 0 || r.nextFloat() < 0.15f * p.amount) e.setStep (m.lane, step, true, velocityFor ((float) juce::jmax (wt, 40), r));
        else continue;
        ++k;
    }
}

void applySwing (DrumEngine& e, int style, const std::bitset<DrumEngine::laneCount>& keep)
{
    const float sw = engineSwing (get (style).swingPct);
    for (int i = 0; i < DrumEngine::laneCount; ++i)
    {
        if (keep.test ((size_t) i)) continue;
        const auto l = (DrumLane) i;
        const bool swung = l == D::closedHat || l == D::openHat || l == D::shaker || l == D::rim || l == D::percussion || l == D::tom
                        || l == D::extra1 || l == D::extra2 || l == D::extra3 || l == D::extra4;
        e.setLaneSwing (l, swung ? sw : 0.0f);
    }
}

// style_rules.json: { "styles": { "<style name>": { "swing_pct": 58, "lanes": { "kick": { "body": [16], "fill": [16] } } } } }
// Lane values may be weights 0..255 or probabilities 0..1 (then x255; 1.0 = anchor). Fill -1 = drop.
// Lane names: kick clap snare closed_hat open_hat rim shaker tom perc crash. Unknown styles / lanes are ignored.
bool loadAnalysisRules (const juce::var& root, const juce::String& from);

bool loadRulesText (const juce::String& text, const juce::String& from)
{
    const auto root = juce::JSON::parse (text);
    return root.hasProperty ("styles") && loadAnalysisRules (root, from);
}

bool loadRules (const juce::File& json)
{
    if (! json.existsAsFile()) return false;
    const auto root = juce::JSON::parse (json);
    if (root.hasProperty ("lane_map") || root.hasProperty ("grid")) return loadAnalysisRules (root, json.getFullPathName());
    auto* st = root.getProperty ("styles", {}).getDynamicObject();
    if (st == nullptr) return false;
    static const std::pair<const char*, DrumLane> names[] { { "kick", D::kick }, { "clap", D::clap }, { "snare", D::snare },
        { "closed_hat", D::closedHat }, { "open_hat", D::openHat }, { "rim", D::rim }, { "shaker", D::shaker }, { "tom", D::tom },
        { "perc", D::percussion }, { "crash", D::crash } };
    auto toWeights = [] (const juce::var& a, std::array<int, 16>& out)
    {
        if (! a.isArray() || a.size() < 16) return false;
        bool prob = true;
        for (int i = 0; i < 16; ++i) if ((double) a[i] > 1.0) prob = false;
        for (int i = 0; i < 16; ++i)
        {
            const double v = a[i];
            out[(size_t) i] = v < 0.0 ? -1 : (int) std::round (juce::jlimit (0.0, 255.0, prob ? v * 255.0 : v));
        }
        return true;
    };
    int used = 0;
    for (auto& def : defs())
    {
        const auto s = st->getProperty (juce::Identifier (def.name));
        if (! s.isObject()) continue;
        if (s.hasProperty ("swing_pct")) def.swingPct = juce::jlimit (50.0f, 75.0f, (float) (double) s["swing_pct"]);
        if (auto* lanes = s.getProperty ("lanes", {}).getDynamicObject())
            for (auto& [n, l] : names)
            {
                const auto lv = lanes->getProperty (n);
                if (! lv.isObject()) continue;
                LaneMap* m = nullptr;
                for (auto& x : def.lanes) if (x.lane == l) m = &x;
                if (m == nullptr) { def.lanes.push_back ({ l }); m = &def.lanes.back(); }
                if (toWeights (lv["body"], m->body)) ++used;
                if (toWeights (lv["fill"], m->fill)) m->hasFill = true;
            }
    }
    if (used > 0) learned = json.getFullPathName();
    return used > 0;
}

// The loop-library analysis format (tools/README_style_rules.md): styles keyed tech_house / ukg_2step / ...,
// body.<lane>.prob[16] (+ anchors), swing.mpc_percent, fills.templates[] {applies_at, lane, action, steps, prob}.
// Probabilities become weights (anchors 255, else prob x 230), so DENSITY works as a probability threshold.
static int laneFromName (juce::String n)
{
    n = n.toLowerCase().removeCharacters ("_ -");
    if (n == "kick") return (int) D::kick;
    if (n == "clap") return (int) D::clap;
    if (n == "snare") return (int) D::snare;
    if (n == "closedhat" || n == "hat" || n == "hihat" || n == "ch") return (int) D::closedHat;
    if (n == "openhat" || n == "oh") return (int) D::openHat;
    if (n == "rim") return (int) D::rim;
    if (n == "shaker") return (int) D::shaker;
    if (n == "tom") return (int) D::tom;
    if (n == "perc" || n == "percussion") return (int) D::percussion;
    if (n == "crash" || n == "ride" || n == "cymbal") return (int) D::crash;
    return -1;
}

static double middleOf (const juce::var& v)
{
    if (v.isArray() && v.size() >= 3) return (double) v[1];
    if (v.isArray() && v.size() == 2) return 0.5 * ((double) v[0] + (double) v[1]);
    if (v.isObject()) { if (v.hasProperty ("median")) return v["median"]; if (v.hasProperty ("p50")) return v["p50"]; }
    return v.isDouble() || v.isInt() ? (double) v : 0.0;
}

bool loadAnalysisRules (const juce::var& root, const juce::String& from)
{
    auto* st = root.getProperty ("styles", {}).getDynamicObject();
    if (st == nullptr) return false;
    auto* laneMap = root.getProperty ("lane_map", {}).getDynamicObject();
    const std::pair<const char*, std::vector<const char*>> targets[] {
        { "house", { "House" } }, { "speed_garage", { "Speed Garage" } }, { "ukg_2step", { "UK Garage 2-Step" } },
        { "tech_house", { "Tech House" } }, { "deep_minimal", { "Deep / Minimal" } }, { "hard_house", { "Hard House" } },
        { "breaks_jungle", { "Breaks", "Jungle Rollers", "Jungle Choppy Break" } }, { "afro", { "Afro House" } } };
    int used = 0;
    for (auto& [key, names] : targets)
    {
        const auto sv = st->getProperty (key);
        if (! sv.isObject()) continue;
        for (auto* nm : names)
            for (auto& def : defs())
            {
                if (def.name != nm) continue;
                const auto sw = sv["swing"];
                if (sw.isObject() && sw.hasProperty ("mpc_percent"))
                    if (const double m = middleOf (sw["mpc_percent"]); m >= 50.0) def.swingPct = (float) juce::jlimit (50.0, 70.0, m);
                if (auto* body = sv["body"].getDynamicObject())
                    for (auto& prop : body->getProperties())
                    {
                        juce::String laneName = prop.name.toString();
                        if (laneMap != nullptr && laneMap->hasProperty (prop.name)) laneName = laneMap->getProperty (prop.name).toString();
                        const int li = laneFromName (laneName);
                        const auto prob = prop.value["prob"];
                        if (li < 0 || ! prob.isArray() || prob.size() < 16) continue;
                        LaneMap* m = nullptr;
                        for (auto& x : def.lanes) if ((int) x.lane == li) m = &x;
                        if (m == nullptr) { def.lanes.push_back ({ (DrumLane) li }); m = &def.lanes.back(); }
                        for (int i = 0; i < 16; ++i)
                        {
                            const double pr = prob[i];
                            m->body[(size_t) i] = pr >= 0.85 ? 255 : (int) std::round (juce::jlimit (0.0, 1.0, pr) * 230.0);
                        }
                        ++used;
                    }
                const auto tpl = sv["fills"]["templates"];
                if (tpl.isArray())
                {
                    for (auto& m : def.lanes) { m.fill.fill (0); m.hasFill = false; }
                    for (int k = 0; k < tpl.size(); ++k)
                    {
                        const auto t = tpl[k];
                        const double pr = t["prob"];
                        if (pr < 0.08) continue;
                        juce::String laneName = t["lane"].toString();
                        if (laneMap != nullptr && laneMap->hasProperty (juce::Identifier (laneName))) laneName = laneMap->getProperty (juce::Identifier (laneName)).toString();
                        const int li = laneFromName (laneName);
                        if (li < 0) continue;
                        LaneMap* m = nullptr;
                        for (auto& x : def.lanes) if ((int) x.lane == li) m = &x;
                        if (m == nullptr) { def.lanes.push_back ({ (DrumLane) li }); m = &def.lanes.back(); }
                        const bool add = t["action"].toString() == "add";
                        const auto steps = t["steps"];
                        for (int j = 0; j < steps.size(); ++j)
                        {
                            const int s = juce::jlimit (0, 15, (int) steps[j]);
                            if (add) m->fill[(size_t) s] = juce::jmax (m->fill[(size_t) s], (int) (150 + juce::jlimit (0.0, 1.0, pr) * 105.0));
                            else if (pr > 0.2) m->fill[(size_t) s] = -1;
                        }
                        m->hasFill = true;
                    }
                }
            }
    }
    if (used > 0) learned = from;
    return used > 0;
}

// ── Factory presets: starting points the dice vary ───────────────────────────
namespace
{
const Preset presets[] = {
    { "Classic 4x4",         0, 0.70f, 0.30f, 0.20f, 101, 8, fillsAuto, "909",    "The plain house groove: clap on 2 + 4, open hats on the off-beat.", 1 },
    { "Late Night Shuffle",  0, 0.62f, 0.45f, 0.35f, 233, 8, fillsAuto, "",       "Looser hats, a few ghost snares." },
    { "Peak Time",           0, 0.85f, 0.40f, 0.30f, 377, 8, fills4,    "punchy", "Busy top end and a fill every 4 bars." },
    { "Warehouse",           0, 0.55f, 0.25f, 0.15f, 512, 4, fillsAuto, "",       "Stripped back: kick, clap, hats." },

    { "Bassline Bounce",     1, 0.75f, 0.35f, 0.25f, 141, 8, fillsAuto, "garage", "Skippy ghosts under a 4x4 kick." },
    { "Organ Era",           1, 0.68f, 0.30f, 0.20f, 262, 8, fills8,    "",       "Classic late-90s swing." },
    { "Dark Speed",          1, 0.82f, 0.50f, 0.35f, 389, 8, fillsAuto, "",       "More snare rolls, more movement." },
    { "Dub Garage",          1, 0.58f, 0.30f, 0.20f, 431, 4, fillsAuto, "",       "Space between the hits." },

    { "Sunday 2-Step",       2, 0.68f, 0.35f, 0.25f, 151, 8, fillsAuto, "",       "Kick on 1 and the & of 3, ghosted snares." },
    { "Skippy Rims",         2, 0.75f, 0.45f, 0.30f, 277, 8, fillsAuto, "rim",    "Rims doing the skipping." },
    { "Shuffle Heavy",       2, 0.80f, 0.55f, 0.40f, 359, 8, fills4,    "",       "Heavier swing and more pickups." },
    { "Bare 2-Step",         2, 0.52f, 0.25f, 0.15f, 467, 4, fillsAuto, "",       "Just the bones of the groove." },

    { "Rolling Groove",      3, 0.72f, 0.35f, 0.25f, 163, 8, fillsAuto, "",       "Bongos and rims rolling under a 4x4." },
    { "Clap Roll Ending",    3, 0.70f, 0.30f, 0.20f, 281, 8, fills4,    "",       "A clap roll at the end of bar 4 and 8." },
    { "Percussive",          3, 0.85f, 0.45f, 0.35f, 397, 8, fillsAuto, "perc",   "Lots of percussion, busy shaker." },
    { "Minimal Tech",        3, 0.55f, 0.30f, 0.20f, 443, 8, fills8,    "",       "Fewer hits, more space." },

    { "Late Hours",          4, 0.62f, 0.30f, 0.20f, 173, 8, fillsAuto, "",       "Sparse rims and a soft clap." },
    { "Tight Minimal",       4, 0.72f, 0.40f, 0.30f, 293, 8, fills8,    "",       "Clicky and tight." },
    { "Deep Space",          4, 0.48f, 0.25f, 0.15f, 409, 8, fillsOff,  "",       "Almost nothing: kick, shaker, the odd rim." },

    { "Big Beat",            5, 0.72f, 0.35f, 0.30f, 181, 8, fillsAuto, "break",  "Broken kick, heavy snare." },
    { "Ghost Notes",         5, 0.82f, 0.50f, 0.40f, 307, 8, fillsAuto, "",       "More ghost snares in between." },
    { "Nu Skool",            5, 0.65f, 0.40f, 0.25f, 419, 4, fills4,    "",       "Tighter and punchier." },

    { "Video Game Roller",   6, 0.75f, 0.35f, 0.30f, 191, 8, fillsAuto, "",       "Rolling ghosts on the Video Game Jungle kit.", 2 },
    { "Night Racer",         6, 0.85f, 0.45f, 0.35f, 313, 8, fills4,    "",       "Busier, with a snare rush every 4 bars.", 2 },
    { "Liquid Roll",         6, 0.62f, 0.30f, 0.20f, 421, 8, fillsAuto, "",       "Lighter ghosts, smooth shuffle." },
    { "Dark Roller",         6, 0.80f, 0.40f, 0.30f, 557, 8, fills8,    "",       "Driving, one big rush into bar 1.", 2 },

    { "Cartridge Chop",      7, 0.80f, 0.50f, 0.45f, 211, 8, fillsAuto, "",       "Chopped-break feel from one-shots, ride on top.", 2 },
    { "Rush Hour",           7, 0.88f, 0.60f, 0.50f, 337, 8, fills4,    "",       "Snare rushes every 4 bars.", 2 },
    { "Edit Heavy",          7, 0.75f, 0.70f, 0.70f, 449, 8, fillsAuto, "",       "Every bar a different chop." },
    { "Tidy Break",          7, 0.65f, 0.30f, 0.20f, 563, 4, fillsAuto, "",       "The break idea, kept tidy." },

    { "Steppers",            8, 0.55f, 0.30f, 0.20f, 223, 8, fillsAuto, "",       "Half-time weight: kick, one snare, space.", 2 },
    { "Dub Steppers",        8, 0.45f, 0.25f, 0.15f, 347, 8, fills8,    "",       "Even sparser, tom fill into the switch." },
    { "Heavy Halftime",      8, 0.70f, 0.40f, 0.30f, 457, 8, fills4,    "",       "More hats and ghosts.", 2 },

    { "Bounce",              9, 0.75f, 0.30f, 0.20f, 197, 8, fillsAuto, "",       "The offbeat bounce hat and snare rolls." },
    { "Hard Rolls",          9, 0.85f, 0.45f, 0.30f, 331, 8, fills4,    "",       "A roll every 4 bars." },
    { "Hoover Era",          9, 0.65f, 0.30f, 0.20f, 433, 4, fillsAuto, "",       "Straight, hard, simple." },

    { "Clave Groove",        10, 0.72f, 0.35f, 0.25f, 211, 8, fillsAuto, "conga",  "Clave on the rim, congas answering." },
    { "Shaker Drive",        10, 0.82f, 0.45f, 0.35f, 337, 8, fillsAuto, "shaker", "Driving shaker 16ths." },
    { "Tribal",              10, 0.88f, 0.55f, 0.40f, 449, 8, fills4,    "",       "Toms and congas all over it." },

    { "Disco Floor",         11, 0.75f, 0.30f, 0.20f, 223, 8, fillsAuto, "",       "Open-hat tss and a tom fill into bar 1." },
    { "Slow Jam",            11, 0.55f, 0.30f, 0.20f, 347, 4, fillsAuto, "",       "Laid back, fewer hats." },
    { "Boogie",              11, 0.85f, 0.40f, 0.30f, 457, 8, fills4,    "",       "Busy shaker, fills every 4." },
};
}

int numPresets() { return (int) std::size (presets); }
const Preset& preset (int i) { return presets[juce::jlimit (0, numPresets() - 1, i)]; }
int presetIndexInStyle (int i)
{
    int n = 0;
    for (int k = 0; k < i; ++k) if (presets[k].style == presets[i].style) ++n;
    return n;
}
} // namespace styles
