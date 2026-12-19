#pragma once
// CLEANMIX PRO - the single parameter table behind PRO mode (JUCE-free).
// SIMPLE mode produces a ProSettings through SimpleMapping.h; PRO mode reads it from the host parameters.
#include <array>
#include <map>
#include <string>
#include <vector>

namespace cmp
{
enum class PKind { Float, Bool, Choice };

struct PSpec
{
    std::string id, en, ru, unit, group;
    PKind kind = PKind::Float;
    float min = 0, max = 1, def = 0, centre = 0;   // centre > 0 gives a logarithmic-feeling skew (midpoint value)
    std::vector<std::string> choices;
};

constexpr int kMaxPro = 128;

struct DynIdx { int on, freq, q, thr, ratio, att, rel, range; };
struct MbIdx  { int on, thr, ratio, att, rel, makeup; };

class ProLayout
{
public:
    static const ProLayout& get() { static const ProLayout l; return l; }
    const std::vector<PSpec>& specs() const { return list; }
    int count() const { return (int) list.size(); }
    int index (const std::string& id) const { auto it = byId.find (id); return it == byId.end() ? -1 : it->second; }

    int hpfOn, hpfFreq, hpfSlope, lpfOn, lpfFreq, lpfSlope;
    int bandOn[8], bandFreq[8], bandQ[8], bandGain[8];
    DynIdx mud, harsh;
    int mbX1, mbX2; MbIdx mb[3];
    int stWidth, stMid, stSide, stBassOn, stBassFreq;

private:
    ProLayout()
    {
        const std::vector<std::string> slopes { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" };
        hpfOn = b ("hpf_on", "High-pass", "ФВЧ", "EQ", false);
        hpfFreq = f ("hpf_freq", "HPF freq", "ФВЧ частота", "Hz", "EQ", 20, 500, 30, 80);
        hpfSlope = c ("hpf_slope", "HPF slope", "ФВЧ наклон", "EQ", slopes, 0);
        lpfOn = b ("lpf_on", "Low-pass", "ФНЧ", "EQ", false);
        lpfFreq = f ("lpf_freq", "LPF freq", "ФНЧ частота", "Hz", "EQ", 1000, 20000, 18000, 8000);
        lpfSlope = c ("lpf_slope", "LPF slope", "ФНЧ наклон", "EQ", slopes, 0);

        const float bf[8] = { 60, 150, 400, 1000, 2500, 5000, 10000, 14000 };
        for (int i = 0; i < 8; ++i)
        {
            const std::string n = std::to_string (i + 1);
            bandOn[i]   = b ("b" + n + "_on", "Band " + n, "Полоса " + n, "EQ", true);
            bandFreq[i] = f ("b" + n + "_freq", "Freq " + n, "Частота " + n, "Hz", "EQ", 20, 20000, bf[i], 1000);
            bandQ[i]    = f ("b" + n + "_q", "Q " + n, "Q " + n, "", "EQ", 0.1f, 18, i == 0 || i == 7 ? 0.71f : 1.0f, 1.0f);
            bandGain[i] = f ("b" + n + "_gain", "Gain " + n, "Усиление " + n, "dB", "EQ", -18, 18, 0);
        }
        mud   = dyn ("mud",   "Mud",    "Мутность",   300, 1.2f, -30, 2.5f, 15, 150, 6, false);
        harsh = dyn ("harsh", "Harsh",  "Резкость",  4500, 1.0f, -30, 2.5f,  5, 100, 6, false);

        mbX1 = f ("mb_x1", "Crossover 1", "Кроссовер 1", "Hz", "Multiband", 60, 800, 200, 200);
        mbX2 = f ("mb_x2", "Crossover 2", "Кроссовер 2", "Hz", "Multiband", 1000, 10000, 3000, 3000);
        const char* bn[3] = { "Low", "Mid", "High" }; const char* br[3] = { "НЧ", "СЧ", "ВЧ" };
        for (int i = 0; i < 3; ++i)
        {
            const std::string p = "mb" + std::to_string (i + 1) + "_";
            const std::string e = bn[i], r = br[i];
            mb[i].on     = b (p + "on", e + " band", "Полоса " + r, "Multiband", false);
            mb[i].thr    = f (p + "thr", e + " thresh", r + " порог", "dB", "Multiband", -60, 0, -20);
            mb[i].ratio  = f (p + "ratio", e + " ratio", r + " ratio", ":1", "Multiband", 1, 20, 2, 4);
            mb[i].att    = f (p + "att", e + " attack", r + " атака", "ms", "Multiband", 0.5f, 200, 20, 20);
            mb[i].rel    = f (p + "rel", e + " release", r + " релиз", "ms", "Multiband", 10, 1500, 150, 150);
            mb[i].makeup = f (p + "makeup", e + " makeup", r + " усиление", "dB", "Multiband", -12, 12, 0);
        }
        stWidth    = f ("st_width", "Width", "Ширина", "%", "Stereo", 0, 200, 100);
        stMid      = f ("st_mid", "Mid gain", "Усиление Mid", "dB", "Stereo", -12, 12, 0);
        stSide     = f ("st_side", "Side gain", "Усиление Side", "dB", "Stereo", -12, 12, 0);
        stBassOn   = b ("st_bass_on", "Mono bass", "Моно-бас", "Stereo", false);
        stBassFreq = f ("st_bass_freq", "Mono below", "Моно ниже", "Hz", "Stereo", 40, 400, 120, 120);
    }

    DynIdx dyn (const std::string& p, const std::string& e, const std::string& r, float fr, float q, float thr, float ratio, float att, float rel, float range, bool on)
    {
        DynIdx d; const std::string k = p + "_", g = "Dynamic";
        d.on    = b (k + "on", e + " (dynamic EQ)", r + " (дин. EQ)", g, on);
        d.freq  = f (k + "freq", e + " freq", r + " частота", "Hz", g, 40, 16000, fr, 1000);
        d.q     = f (k + "q", e + " Q", r + " Q", "", g, 0.3f, 8, q, 1.5f);
        d.thr   = f (k + "thr", e + " thresh", r + " порог", "dB", g, -70, 0, thr);
        d.ratio = f (k + "ratio", e + " ratio", r + " ratio", ":1", g, 1, 10, ratio, 3);
        d.att   = f (k + "att", e + " attack", r + " атака", "ms", g, 0.5f, 200, att, 20);
        d.rel   = f (k + "rel", e + " release", r + " релиз", "ms", g, 10, 1500, rel, 150);
        d.range = f (k + "range", e + " range", r + " диапазон", "dB", g, 0, 18, range);
        return d;
    }
    int add (PSpec s) { const int i = (int) list.size(); byId[s.id] = i; list.push_back (std::move (s)); return i; }
    int f (std::string id, std::string en, std::string ru, std::string unit, std::string g, float mn, float mx, float df, float centre = 0)
    { PSpec s; s.id = id; s.en = en; s.ru = ru; s.unit = unit; s.group = g; s.min = mn; s.max = mx; s.def = df; s.centre = centre; return add (s); }
    int b (std::string id, std::string en, std::string ru, std::string g, bool df)
    { PSpec s; s.id = id; s.en = en; s.ru = ru; s.group = g; s.kind = PKind::Bool; s.max = 1; s.def = df ? 1.f : 0.f; return add (s); }
    int c (std::string id, std::string en, std::string ru, std::string g, std::vector<std::string> ch, int df)
    { PSpec s; s.id = id; s.en = en; s.ru = ru; s.group = g; s.kind = PKind::Choice; s.choices = ch; s.max = (float) ch.size() - 1; s.def = (float) df; return add (s); }

    std::vector<PSpec> list; std::map<std::string, int> byId;
};

struct ProSettings
{
    std::array<float, kMaxPro> v {};
    ProSettings() { const auto& l = ProLayout::get(); for (int i = 0; i < l.count(); ++i) v[(size_t) i] = l.specs()[(size_t) i].def; }
    float& operator[] (int i) { return v[(size_t) i]; }
    float  operator[] (int i) const { return v[(size_t) i]; }
    bool operator== (const ProSettings& o) const { return v == o.v; }
};
static_assert (kMaxPro >= 100, "kMaxPro too small for the layout; checked at runtime in ProLayout users");
} // namespace cmp
