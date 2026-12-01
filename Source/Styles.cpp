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
        add ("Hard House", "UK classic: offbeat open hats, driving claps, rolling 16th hats, tom fills and snare rolls into the drop (148 BPM)", 148, 50.0f, true, {
            L (D::kick,      "F...F...F...F..."),
            L (D::clap,      "....F.......F..3", "..........6.7.89"),
            L (D::snare,     "..............45", "........56677889"),
            L (D::closedHat, "6363636363636363"),
            L (D::openHat,   "..F...F...F...F."),
            L (D::rim,       "...4......4....."),
            L (D::percussion,".......4.......4", "............6789"),
            L (D::tom,       "................", "........5.6.7.89") });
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
        // Sam 28 Nov 2026: the groove from our "How to make Jungle Rollers" video (1.3M TikTok / 2.4M IG views), so the
        // drum videos can be made in AutoDrums. Anchors and ghosts sit so the "Jungle Rollers (Classic)" preset plays the
        // video's exact bar; RANDOM / higher AMOUNT bring in the low-weight extras. The video's chopped break has no lane
        // here (one-shots only); its offbeat ride is the open-hat lane. Kept out of the learned-rules targets on purpose.
        add ("Jungle Rollers Classic", "Kick on 1 + the & of 3, snare 2 + 4, ghosts on 8, 10, 16, 8th hats, ride on the offbeat (174 BPM)", 174, 50.0f, false, {
            L (D::kick,      "F.........9..2.."),
            L (D::snare,     "..1.F..4.4.1F.14"),
            L (D::closedHat, "7171717171717171"),
            L (D::openHat,   "..6...6...6...6."),
            L (D::percussion,".....1.......1..") });
        add ("UK Garage 4x4", "Garage house: 4x4 kick, heavy-swung hats, clap 2 + 4 with skippy ghosts", 130, 67.0f, true, {
            L (D::kick,      "F...F...F...F...", "............-.3."),
            L (D::clap,      "....F.......F...", "..............67"),
            L (D::snare,     ".......3..3....3", "...........5.678"),
            L (D::closedHat, "2727272727272727"),
            L (D::openHat,   "..8...8...8...8."),
            L (D::rim,       "...5.......5...."),
            L (D::shaker,    "3636363636363636"),
            L (D::percussion,"......3.......3.") });
        // Hard house family (Sam 28 Nov: "add hard house"). The donk / bounce plays on the TOM lane (a short pitched bass).
        add ("Hard Bounce", "The donk on the offbeat, bouncy 4x4, busy 16th percussion, rave rolls (150 BPM)", 150, 52.0f, true, {
            L (D::kick,      "F...F...F...F..."),
            L (D::clap,      "....F.......F..."),
            L (D::snare,     "................", "........45678999"),
            L (D::closedHat, "5757575757575757"),
            L (D::openHat,   "..F...F...F...F."),
            L (D::tom,       "..F...F3..F...F4", "..F...F...F.7899"),
            L (D::percussion,"6464646464646464", "............7899"),
            L (D::shaker,    "3333333333333333") });
        add ("Hard Dance / Trance", "Straight 4x4, offbeat hats, a crash on the 1 of each phrase, snare-roll builds (150 BPM)", 150, 50.0f, true, {
            L (D::kick,      "F...F...F...F...", "............-..."),
            L (D::clap,      "....F.......F..."),
            L (D::snare,     "................", "4.4.4.4.56789999"),
            L (D::closedHat, "3535353535353535"),
            L (D::openHat,   "..F...F...F...F."),
            L (D::percussion,"...4.......4....") });
        return v;
    }();
    return s;
}

juce::String learned;

const DrumLane styleLanes[] { D::kick, D::clap, D::snare, D::closedHat, D::openHat, D::rim, D::shaker, D::tom, D::percussion, D::crash };

float engineSwing (float pct) { return juce::jlimit (0.0f, DrumEngine::maxSwing, ((pct - 50.0f) / 50.0f) / 0.45f); }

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
            return false;   // 1 bar: no fill (it would be in every loop)
        default: return false;
    }
}

// ── Learned (style_rules.json) ─────────────────────────────────────────────
// Body (kick / clap / snare): bar 1 is drawn from the per-step probabilities (anchors always; DENSITY scales the rest,
// AMOUNT jitters them), then copied to every bar, VARIATION re-drawing a few steps (the README's suggested algorithm).
// Velocities are the measured per-step means, so ghosts come out quiet by themselves.
static float learnedScale (const Params& p) { return 0.4f + 1.6f * juce::jlimit (0.0f, 1.0f, p.variation); }

// role: 0 = a normal lane, 1 = carries the backbeat (2 + 4 always), 2 = clap / snare left out of this pattern
static void generateLearnedLane (DrumEngine& e, const Params& p, DrumLane lane, int bars, int role)
{
    if (role == 2) return;
    const auto& ln = get (p.style).learned.lanes[(size_t) lane];
    juce::Random r ((juce::int64) p.seed * 7919 + (int) lane * 104729 + 29);
    const float dens = std::pow (juce::jlimit (0.0f, 1.5f, p.density / 0.72f), 1.3f);
    std::array<float, 16> pr {};
    for (int s = 0; s < 16; ++s)
    {
        const float base = ln.prob[(size_t) s];
        pr[(size_t) s] = ln.anchor[(size_t) s] ? 1.0f : juce::jlimit (0.0f, 1.0f, base * dens * (1.0f + (r.nextFloat() - 0.5f) * 2.0f * p.amount));
    }
    // AMOUNT: subtle = close to the most typical bar (steps that happen more often than not), wild = a free roll
    auto draw = [&] (int s)
    {
        const float q = pr[(size_t) s];
        if (r.nextFloat() < 0.15f + 0.85f * p.amount) return r.nextFloat() < q;
        return q >= 0.5f || r.nextFloat() < q * 0.15f;
    };
    std::array<bool, 16> bar1 {};
    for (int s = 0; s < 16; ++s)
    {
        const bool anchor = ln.anchor[(size_t) s] || (role == 1 && (s == 4 || s == 12));
        bar1[(size_t) s] = anchor ? p.density > 0.02f : draw (s);
    }
    for (int bar = 0; bar < bars; ++bar)
        for (int s = 0; s < 16; ++s)
        {
            bool on = bar1[(size_t) s];
            const bool anchor = ln.anchor[(size_t) s] || (role == 1 && (s == 4 || s == 12));
            if (bar > 0 && ! anchor && r.nextFloat() < p.variation * 0.25f) on = draw (s);
            if (! on) continue;
            const float v = ln.vel[(size_t) s] > 0.0f ? ln.vel[(size_t) s] : 0.7f;
            e.setStep (lane, bar * 16 + s, true, juce::jlimit (0.06f, 1.0f, v * (0.92f + 0.16f * r.nextFloat())));
        }
}

// Fills from the measured move rates: bars 2 and 6 (the response bars) get at most one move, the fill bars (4 / 8,
// per the FILLS setting) up to two, each rolled at its net rate (phrase-end minus an ordinary bar) times the VARIATION
// scale (0 = 0.4x, 0.25 = ~0.8x measured, 1 = 2x). Then the small per-step boosts for kick / clap / snare.
static void applyLearnedFills (DrumEngine& e, const Params& p, int bars)
{
    const auto& L = get (p.style).learned;
    juce::Random r ((juce::int64) p.seed * 4241 + 77);
    const float base = learnedScale (p);
    auto touched = [&] (DrumLane l) { return ! p.keep.test ((size_t) l) && (p.onlyLane < 0 || p.onlyLane == (int) l); };
    auto backbeat = [&] (int bar) { return e.getStep (D::clap, bar * 16 + 4).active || e.getStep (D::clap, bar * 16 + 12).active ? D::clap : D::snare; };
    for (int bar = 1; bar < bars; ++bar)
    {
        bool light = false;
        int where = -1;
        float scale = base;
        if (p.fills != fillsOff && isFillBar (bar, bars, p.fills, &light))
        {
            where = bars >= 8 ? ((bar + 1) % 8 == 0 ? wBar8of8 : wBar4of8) : wPhrase4;
            if (light) scale *= 0.8f;
        }
        else if (bar % 4 == 1) { where = wBar2; scale *= 0.7f; }
        if (where < 0) continue;
        const int b0 = bar * 16;
        int moves = 0;
        const int maxMoves = where == wBar2 ? 1 : 2;
        std::array<int, numFillMoves> order {};
        for (int i = 0; i < numFillMoves; ++i) order[(size_t) i] = i;
        for (int i = numFillMoves - 1; i > 0; --i) std::swap (order[(size_t) i], order[(size_t) r.nextInt (i + 1)]);
        // the most typical moves get the first roll (stable sort keeps the shuffle among equal rates)
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return L.rate[(size_t) where][(size_t) a] > L.rate[(size_t) where][(size_t) b]; });
        // a real fill bar always gets at least one move (pass 2 takes the most typical one), whatever VARIATION is
        for (int pass = 0; pass < (where == wBar2 ? 1 : 2); ++pass)
        for (int mv : order)
        {
            if (moves >= maxMoves || (pass == 1 && moves > 0)) break;
            if (mv == fmGapLastBeat && get (p.style).keepBuiltInFills && where != wBar2) continue;   // keep the snare rush
            const float rate = L.rate[(size_t) where][(size_t) mv] * scale;
            if (rate <= 0.0f || (pass == 0 && r.nextFloat() >= rate)) continue;
            const auto bb = backbeat (bar);
            switch (mv)
            {
                case fmClapSnareLastBeat:  if (touched (bb)) e.setStep (bb, b0 + 13 + r.nextInt (3), true, 0.72f); break;
                case fmClapSnare15or16:    if (touched (bb)) e.setStep (bb, b0 + 14 + r.nextInt (2), true, 0.78f); break;
                case fmClapSnareRoll:      if (touched (D::snare)) for (int s = 12; s < 16; ++s) e.setStep (D::snare, b0 + s, true, 0.45f + 0.15f * (float) (s - 12)); break;
                case fmClapSnareRollLong:  if (touched (D::snare)) for (int s = 8; s < 16; ++s) e.setStep (D::snare, b0 + s, true, 0.3f + 0.09f * (float) (s - 8)); break;
                case fmSnarePickup16:      if (touched (D::snare)) e.setStep (D::snare, b0 + 15, true, 0.6f); break;
                case fmKickRemovedBeat4:   if (touched (D::kick)) for (int s = 12; s < 16; ++s) e.setStep (D::kick, b0 + s, false, 0.0f); break;
                case fmKickRemoved2ndHalf: if (touched (D::kick)) for (int s = 8; s < 16; ++s) e.setStep (D::kick, b0 + s, false, 0.0f); break;
                case fmKickAddedLastBeat:  if (touched (D::kick)) e.setStep (D::kick, b0 + 13 + r.nextInt (3), true, 0.75f); break;
                case fmOpenHatAdded:       if (touched (D::openHat)) e.setStep (D::openHat, b0 + 2 + 4 * r.nextInt (4), true, 0.8f); break;
                case fmOpenHatLastBeat:    if (touched (D::openHat)) e.setStep (D::openHat, b0 + 14, true, 0.85f); break;
                case fmHatRoll:            if (touched (D::closedHat)) for (int s = 12; s < 16; ++s) e.setStep (D::closedHat, b0 + s, true, 0.5f + 0.1f * (float) (s - 12)); break;
                case fmPercRoll:           if (touched (D::percussion)) for (int s = 12; s < 16; ++s) e.setStep (D::percussion, b0 + s, true, 0.5f + 0.12f * (float) (s - 12)); break;
                case fmGapLastBeat:        // the drop-out: everything stops for the last beat
                    for (int l = 0; l < DrumEngine::laneCount; ++l)
                        if ((DrumLane) l != D::crash && touched ((DrumLane) l))
                            for (int s = 12; s < 16; ++s) e.setStep ((DrumLane) l, b0 + s, false, 0.0f);
                    break;
                default: break;
            }
            ++moves;
            if (mv == fmGapLastBeat) break;
        }
        for (int l = 0; l < DrumEngine::laneCount; ++l)
        {
            const auto& bo = L.boost[(size_t) where][(size_t) l];
            if (! bo.on || ! touched ((DrumLane) l)) continue;
            for (int s = 0; s < 16; ++s)
            {
                if (r.nextFloat() < juce::jmax (0.0f, bo.add[(size_t) s]) * scale * 0.6f)
                    e.setStep ((DrumLane) l, b0 + s, true, bo.addVel[(size_t) s] > 0.0f ? bo.addVel[(size_t) s] : 0.6f);
                if (s != 0 && r.nextFloat() < juce::jmax (0.0f, bo.remove[(size_t) s]) * scale * 0.6f)
                    e.setStep ((DrumLane) l, b0 + s, false, 0.0f);
            }
        }
    }
}

void generate (DrumEngine& e, const Params& p)
{
    const auto& def = get (p.style);
    const int bars = juce::jlimit (1, DrumEngine::maxBars, p.bars);
    const float T = 10.0f + (1.0f - juce::jlimit (0.0f, 1.0f, p.density)) * 230.0f;
    const auto& L2 = def.learned;
    // learned clap / snare: one of them carries 2 + 4 (picked by how often each is there), the other joins at its presence
    int roleClap = 0, roleSnare = 0;
    if (L2.on && L2.lanes[(size_t) D::clap].on && L2.lanes[(size_t) D::snare].on)
    {
        juce::Random rb ((juce::int64) p.seed * 2713 + 3);
        const float pc = L2.lanes[(size_t) D::clap].presence, ps = L2.lanes[(size_t) D::snare].presence;
        const bool clapLeads = rb.nextFloat() < pc / (pc + ps);
        (clapLeads ? roleClap : roleSnare) = 1;
        int& other = clapLeads ? roleSnare : roleClap;
        other = rb.nextFloat() < (clapLeads ? ps : pc) * juce::jlimit (0.3f, 1.3f, p.density / 0.72f) ? 0 : 2;
    }
    for (auto lane : styleLanes)
    {
        if (! laneTouched (p, lane)) continue;
        e.clearLaneSteps (lane);
        if (L2.on && L2.lanes[(size_t) lane].on)
        {
            generateLearnedLane (e, p, lane, bars, lane == D::clap ? roleClap : lane == D::snare ? roleSnare : 0);
            if (const auto* fm = mapFor (def, lane); def.keepBuiltInFills && fm != nullptr && fm->hasFill)
                for (int bar = 0; bar < bars; ++bar)
                {
                    bool light = false;
                    if (! isFillBar (bar, bars, p.fills, &light)) continue;
                    juce::Random fr ((juce::int64) p.seed * 131 + bar * 17 + (int) lane);
                    for (int s = light ? 12 : 0; s < 16; ++s)
                    {
                        const int f = fm->fill[(size_t) s];
                        if (f < 0) e.setStep (lane, bar * 16 + s, false, 0.0f);
                        else if (f > 0) e.setStep (lane, bar * 16 + s, true, velocityFor ((float) (light ? f * 0.85f : f), fr));
                    }
                }
            continue;
        }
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
                bool fillHit = false;   // a fill's notes always play (else low DENSITY hides the fill: Speed Garage, 30 Nov)
                if (fill)
                {
                    const int f = m->fill[(size_t) s];
                    if (light && s < 12) {}
                    else if (f < 0) wt = 0;
                    else if (f > 0) { wt = juce::jmax (wt, light ? (int) (f * 0.85f) : f); fillHit = true; }
                }
                if (wt <= 0) continue;
                const bool anchor = wt >= 255;
                const float level = anchor ? 255.0f : (float) wt + chaos[(size_t) s] * p.amount * 120.0f;
                const bool on = anchor ? p.density > 0.02f : (fillHit || level > T);
                if (on) e.setStep (lane, bar * 16 + s, true, velocityFor (level, r));
            }
        }
    }
    if (L2.on) applyLearnedFills (e, p, bars);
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
    // A few small changes to the groove, each made in every bar (fill bars left alone) so you hear it in the loop.
    // (It used to change single steps in random bars: in an 8-bar pattern you rarely noticed. Sam, 1 Dec.)
    const int edits = 3 + (int) std::round (p.amount * 5.0f);
    for (int k = 0, tries = 0; k < edits && tries < 300; ++tries)
    {
        const auto& m = def.lanes[(size_t) r.nextInt ((int) def.lanes.size())];
        if (! laneTouched (p, m.lane)) continue;
        const int s = r.nextInt (16);
        const int wt = m.body[(size_t) s];
        if (wt >= 255) continue;   // never an anchor
        const bool on = e.getStep (m.lane, s).active;
        if (! on && ! (wt > 0 || r.nextFloat() < 0.25f)) continue;
        const float vel = velocityFor ((float) juce::jmax (wt, 60), r);
        for (int bar = 0; bar < bars; ++bar)
        {
            if (bars > 1 && isFillBar (bar, bars, p.fills)) continue;
            if (on) e.setStep (m.lane, bar * 16 + s, false, 0.0f);
            else e.setStep (m.lane, bar * 16 + s, true, vel);
        }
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
    // Kick / clap / snare come from the file. Hats, shaker, perc and rim keep the built-in maps (their transcription is
    // low confidence: closed hat vs shaker ~60 %) but take the learned swing. Afro isn't in the file (too few loops);
    // Jungle Rollers Classic is the winning video's exact bar and Jungle Steppers is half-time: both stay built-in.
    const std::pair<const char*, std::vector<const char*>> targets[] {
        { "house", { "House" } }, { "speed_garage", { "Speed Garage" } }, { "ukg_2step", { "UK Garage 2-Step" } },
        { "ukg_4x4", { "UK Garage 4x4" } }, { "tech_house", { "Tech House" } }, { "deep_minimal", { "Deep / Minimal" } },
        { "hard_house", { "Hard House", "Hard Bounce", "Hard Dance / Trance" } }, { "breaks_jungle", { "Breaks", "Jungle Rollers", "Jungle Choppy Break" } } };
    static const char* moveNames[numFillMoves] { "clapsnare_added_last_beat", "clapsnare_on_15_or_16", "clapsnare_roll", "clapsnare_roll_long",
        "snare_pickup_16", "kick_removed_beat4", "kick_removed_2nd_half", "kick_added_last_beat", "openhat_added", "openhat_added_last_beat",
        "hat_roll", "perc_roll", "gap_last_beat" };
    static const char* whereNames[numWhere] { "bar2", "phrase_end_4", "bar4_of_8", "bar8_of_8" };
    auto num = [] (const juce::var& v, float dflt)
    {
        return (v.isDouble() || v.isInt() || v.isInt64()) ? (float) (double) v : dflt;
    };
    auto rates = [&] (const juce::var& sv, std::array<std::array<float, numFillMoves>, numWhere>& out)
    {
        for (auto& w : out) w.fill (-1.0f);   // -1 = not measured
        const auto fr = sv["fills"]["feature_rates"];
        for (int m = 0; m < numFillMoves; ++m)
        {
            const auto net = fr[moveNames[m]]["net"];
            if (! net.isObject()) continue;
            for (int w = 0; w < numWhere; ++w) out[(size_t) w][(size_t) m] = num (net[whereNames[w]], -1.0f);
        }
    };
    int used = 0;
    for (auto& [key, names] : targets)
    {
        const auto sv = st->getProperty (key);
        if (! sv.isObject()) continue;
        Learned L;
        L.on = true;
        L.from = key;
        if (auto* body = sv["body"].getDynamicObject())
            for (auto ln : { D::kick, D::clap, D::snare })
            {
                const char* nm = ln == D::kick ? "kick" : ln == D::clap ? "clap" : "snare";
                const auto b = body->getProperty (nm);
                if (! b["prob"].isArray() || b["prob"].size() < 16) continue;
                auto& lane = L.lanes[(size_t) ln];
                lane.on = true;
                lane.presence = juce::jlimit (0.3f, 1.0f, num (b["presence"], 1.0f));
                juce::Array<int> anchors;
                if (b["anchors"].isArray()) for (int i = 0; i < b["anchors"].size(); ++i) anchors.add ((int) b["anchors"][i]);
                for (int s = 0; s < 16; ++s)
                {
                    // the file's rates are over every loop; a lane that's there plays its steps prob / presence of the time
                    // kick: relative to its downbeat (the 2-step kick on the & of 3 is there whenever there's a kick at all)
                    const float kickNorm = juce::jmax (0.5f, num (b["prob"][0], 1.0f));
                    lane.prob[(size_t) s] = juce::jlimit (0.0f, 1.0f, num (b["prob"][s], 0.0f) / (ln == D::kick ? kickNorm : lane.presence));
                    lane.vel[(size_t) s] = b["vel"].isArray() ? num (b["vel"][s], -1.0f) : -1.0f;
                    lane.anchor[(size_t) s] = anchors.contains (s) || lane.prob[(size_t) s] >= 0.85f
                                              || (ln == D::kick && s == 0 && lane.prob[0] >= 0.7f);   // every style starts on the 1
                }
                if (b.hasProperty ("from_style")) L.from << " (" << nm << " from " << b["from_style"].toString() << ")";
            }
        const auto sw = sv["swing"];
        if (sw.isObject())
        {
            const auto rr = sw["random_range_plugin_param"];
            if (rr.isArray() && rr.size() == 2) { L.swingRange[0] = num (rr[0], 0.0f); L.swingRange[1] = num (rr[1], 0.0f); }
        }
        // fill moves: own rates; 8-bar positions from the pooled style when missing, then from phrase_end_4
        rates (sv, L.rate);
        const auto from8 = sv["fills"]["bar8_from_style"].toString();
        if (from8.isNotEmpty() && st->hasProperty (juce::Identifier (from8)))
        {
            std::array<std::array<float, numFillMoves>, numWhere> pooled;
            rates (st->getProperty (juce::Identifier (from8)), pooled);
            for (int w : { (int) wBar4of8, (int) wBar8of8 })
                for (int m = 0; m < numFillMoves; ++m)
                    if (L.rate[(size_t) w][(size_t) m] < 0.0f) L.rate[(size_t) w][(size_t) m] = pooled[(size_t) w][(size_t) m];
        }
        for (int w : { (int) wBar4of8, (int) wBar8of8 })
            for (int m = 0; m < numFillMoves; ++m)
                if (L.rate[(size_t) w][(size_t) m] < 0.0f) L.rate[(size_t) w][(size_t) m] = L.rate[wPhrase4][(size_t) m] * (w == wBar8of8 ? 1.2f : 1.0f);
        for (auto& w : L.rate) for (auto& v : w) v = juce::jmax (0.0f, v);
        // bar 4 of an 8-bar pattern is also the end of a 4-bar phrase: it gets at least the phrase-end rates
        for (int m = 0; m < numFillMoves; ++m)
            L.rate[wBar4of8][(size_t) m] = juce::jmax (L.rate[wBar4of8][(size_t) m], L.rate[wPhrase4][(size_t) m]);
        // per-step boosts (kick / clap / snare)
        const auto sb = sv["fills"]["step_boost"];
        for (int w = 0; w < numWhere; ++w)
        {
            auto wv = sb[whereNames[w]];
            if (! wv.isObject() && w >= wBar4of8) wv = sb["phrase_end_4"];
            if (! wv.isObject()) continue;
            for (auto ln : { D::kick, D::clap, D::snare })
            {
                const auto lv = wv[ln == D::kick ? "kick" : ln == D::clap ? "clap" : "snare"];
                if (! lv["add"].isArray() || lv["add"].size() < 16) continue;
                auto& bo = L.boost[(size_t) w][(size_t) ln];
                bo.on = true;
                for (int s = 0; s < 16; ++s)
                {
                    bo.add[(size_t) s] = num (lv["add"][s], 0.0f);
                    bo.remove[(size_t) s] = lv["remove"].isArray() ? num (lv["remove"][s], 0.0f) : 0.0f;
                    bo.addVel[(size_t) s] = lv["add_vel"].isArray() ? num (lv["add_vel"][s], -1.0f) : -1.0f;
                }
            }
        }
        for (auto* nm : names)
            for (auto& def : defs())
                if (def.name == nm)
                {
                    def.learned = L;
                    // jungle: the learned kick, swing and fill rates; the ghost-heavy snare / clap writing stays built-in
                    // (breaks_jungle pools 130 BPM breaks with jungle, and its clap / snare split is noisy)
                    if (def.name.startsWith ("Jungle")) def.learned.lanes[(size_t) D::snare].on = def.learned.lanes[(size_t) D::clap].on = false;
                    // the bounce keeps its own kick; hard dance / trance stays straight and keeps its snare-roll builds
                    if (def.name == "Hard Bounce") def.learned.lanes[(size_t) D::kick].on = false;
                    if (def.name == "Hard Dance / Trance") def.learned.lanes[(size_t) D::snare].on = false;
                    if (def.name.startsWith ("Hard")) def.keepBuiltInFills = true;
                    def.keepBuiltInFills = def.name.startsWith ("Jungle");
                    if (sw.isObject() && def.name != "Hard Dance / Trance")
                        if (const double m = middleOf (sw["mpc_percent"]); m >= 50.0) def.swingPct = (float) juce::jlimit (50.0, 70.0, m);
                    ++used;
                }
    }
    if (used > 0) learned = from;
    return used > 0;
}

// ── Factory presets: starting points the dice vary ───────────────────────────
namespace
{
const Preset presets[] = {
    { "Classic 4x4",         0, 0.52f, 0.10f, 0.05f, 101, 8, fillsAuto, "909",    "The plain house groove: clap on 2 + 4, open hats on the off-beat.", 1 },
    { "Late Night Shuffle",  0, 0.45f, 0.15f, 0.08f, 233, 8, fillsAuto, "",       "Looser hats, a few ghost snares." },
    { "Peak Time",           0, 0.68f, 0.15f, 0.08f, 377, 8, fills4,    "punchy", "Busy top end and a fill every 4 bars." },
    { "Warehouse",           0, 0.35f, 0.08f, 0.05f, 512, 4, fillsAuto, "",       "Stripped back: kick, clap, hats." },

    { "Bassline Bounce",     1, 0.58f, 0.14f, 0.07f, 141, 8, fillsAuto, "garage", "Skippy ghosts under a 4x4 kick." },
    { "Organ Era",           1, 0.51f, 0.12f, 0.06f, 262, 8, fills8,    "",       "Classic late-90s swing." },
    { "Dark Speed",          1, 0.65f, 0.20f, 0.10f, 389, 8, fillsAuto, "",       "More snare rolls, more movement." },
    { "Dub Garage",          1, 0.41f, 0.12f, 0.06f, 431, 4, fillsAuto, "",       "Space between the hits." },

    { "Sunday 2-Step",       2, 0.51f, 0.14f, 0.07f, 151, 8, fillsAuto, "",       "Kick on 1 and the & of 3, ghosted snares." },
    { "Skippy Rims",         2, 0.66f, 0.18f, 0.03f, 277, 8, fillsAuto, "rim",    "Rims doing the skipping." },
    { "Shuffle Heavy",       2, 0.78f, 0.22f, 0.05f, 359, 8, fills4,    "",       "Heavier swing and more pickups." },
    { "Bare 2-Step",         2, 0.42f, 0.10f, 0.02f, 467, 4, fillsAuto, "",       "Just the bones of the groove." },

    { "Rolling Groove",      3, 0.55f, 0.14f, 0.07f, 163, 8, fillsAuto, "",       "Bongos and rims rolling under a 4x4." },
    { "Clap Roll Ending",    3, 0.53f, 0.12f, 0.06f, 281, 8, fills4,    "",       "A clap roll at the end of bar 4 and 8." },
    { "Percussive",          3, 0.68f, 0.18f, 0.10f, 397, 8, fillsAuto, "perc",   "Lots of percussion, busy shaker." },
    { "Minimal Tech",        3, 0.38f, 0.12f, 0.06f, 443, 8, fills8,    "",       "Fewer hits, more space." },

    { "Late Hours",          4, 0.55f, 0.12f, 0.06f, 173, 8, fillsAuto, "",       "Sparse rims and a soft clap." },
    { "Tight Minimal",       4, 0.62f, 0.16f, 0.09f, 293, 8, fills8,    "",       "Clicky and tight." },
    { "Deep Space",          4, 0.48f, 0.10f, 0.04f, 409, 8, fillsOff,  "",       "Almost nothing: kick, shaker, the odd rim." },

    { "Big Beat",            5, 0.78f, 0.21f, 0.08f, 181, 8, fillsAuto, "break",  "Broken kick, heavy snare." },
    { "Ghost Notes",         5, 0.74f, 0.30f, 0.20f, 307, 8, fillsAuto, "",       "More ghost snares in between." },
    { "Nu Skool",            5, 0.64f, 0.24f, 0.12f, 419, 4, fills4,    "",       "Tighter and punchier." },

    { "Jungle Rollers (Classic)", 12, 0.75f, 0.15f, 0.10f, 101, 4, fillsOff, "", "The groove from our most-watched video, on the jungle kit.", 2 },
    { "Video Game Roller",   6, 0.67f, 0.21f, 0.15f, 191, 8, fillsAuto, "",       "Rolling ghosts on the Video Game Jungle kit.", 2 },
    { "Night Racer",         6, 0.77f, 0.27f, 0.17f, 313, 8, fills4,    "",       "Busier, with a snare rush every 4 bars.", 2 },
    { "Liquid Roll",         6, 0.54f, 0.18f, 0.10f, 421, 8, fillsAuto, "",       "Lighter ghosts, smooth shuffle." },
    { "Dark Roller",         6, 0.72f, 0.24f, 0.15f, 557, 8, fills8,    "",       "Driving, one big rush into bar 1.", 2 },

    { "Cartridge Chop",      7, 0.72f, 0.30f, 0.23f, 211, 8, fillsAuto, "",       "Chopped-break feel from one-shots, ride on top.", 2 },
    { "Rush Hour",           7, 0.80f, 0.36f, 0.25f, 337, 8, fills4,    "",       "Snare rushes every 4 bars.", 2 },
    { "Edit Heavy",          7, 0.67f, 0.42f, 0.35f, 449, 8, fillsAuto, "",       "Every bar a different chop." },
    { "Tidy Break",          7, 0.57f, 0.18f, 0.10f, 563, 4, fillsAuto, "",       "The break idea, kept tidy." },

    { "Steppers",            8, 0.47f, 0.18f, 0.10f, 223, 8, fillsAuto, "",       "Half-time weight: kick, one snare, space.", 2 },
    { "Dub Steppers",        8, 0.42f, 0.15f, 0.07f, 347, 8, fills8,    "",       "Even sparser, tom fill into the switch." },
    { "Heavy Halftime",      8, 0.62f, 0.24f, 0.15f, 457, 8, fills4,    "",       "More hats and ghosts.", 2 },

    { "Pumping Classic",     9, 0.58f, 0.12f, 0.06f, 197, 8, fillsAuto, "",       "Offbeat hats, driving claps, a roll into bar 1.", 3 },
    { "Hard Rolls",          9, 0.68f, 0.18f, 0.09f, 331, 8, fills4,    "",       "A snare roll every 4 bars.", 3 },
    { "Hoover Era",          9, 0.48f, 0.12f, 0.06f, 433, 4, fillsAuto, "",       "Straight, hard, simple." },
    { "Tidy Trax",           9, 0.63f, 0.16f, 0.09f, 709, 8, fills8,    "",       "Rolling hats, tom fill into the drop.", 3 },

    { "Donk",               14, 0.58f, 0.12f, 0.06f, 719, 8, fillsAuto, "",       "The donk on every offbeat, bouncy 4x4.", 3 },
    { "Rave Bounce",        14, 0.71f, 0.18f, 0.10f, 727, 8, fills4,    "",       "Busier percussion, rave rolls every 4 bars.", 3 },
    { "Scouse House",       14, 0.53f, 0.14f, 0.07f, 733, 8, fills8,    "",       "Bounce with a big roll at bar 8.", 3 },

    { "Hard Trance Build",  15, 0.55f, 0.12f, 0.06f, 739, 8, fillsAuto, "",       "Crash on the 1, a snare-roll build into each phrase.", 3 },
    { "Hard Dance Drive",   15, 0.68f, 0.16f, 0.09f, 743, 8, fills4,    "",       "Driving, a build every 4 bars.", 3 },
    { "Euphoric",           15, 0.62f, 0.10f, 0.04f, 751, 8, fills8,    "",       "Lighter hats, one long build at bar 8.", 1 },

    { "Clave Groove",        10, 0.55f, 0.14f, 0.07f, 211, 8, fillsAuto, "conga",  "Clave on the rim, congas answering." },
    { "Shaker Drive",        10, 0.65f, 0.18f, 0.10f, 337, 8, fillsAuto, "shaker", "Driving shaker 16ths." },
    { "Tribal",              10, 0.71f, 0.22f, 0.12f, 449, 8, fills4,    "",       "Toms and congas all over it." },

    { "Disco Floor",         11, 0.58f, 0.12f, 0.06f, 223, 8, fillsAuto, "",       "Open-hat tss and a tom fill into bar 1." },
    { "Slow Jam",            11, 0.38f, 0.12f, 0.06f, 347, 4, fillsAuto, "",       "Laid back, fewer hats." },
    { "Garage House",        13, 0.55f, 0.14f, 0.09f, 601, 8, fillsAuto, "",       "Heavy-swung hats over a 4x4, clap ghosts.", 1 },
    { "Late 90s Shuffle",    13, 0.65f, 0.18f, 0.10f, 613, 8, fills4,    "garage", "Busier, fills every 4." },
    { "Boogie",              11, 0.68f, 0.16f, 0.09f, 457, 8, fills4,    "",       "Busy shaker, fills every 4." },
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
