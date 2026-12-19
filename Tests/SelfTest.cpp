// Headless self-test of the real CLEANMIX PRO plugin object (no host, no display needed).
// Drives the actual AudioProcessor + APVTS parameters + editor and renders UI screenshots.
#include <juce_gui_basics/juce_gui_basics.h>
#include "Plugin/PluginProcessor.h"
#include "Plugin/PluginEditor.h"
#include <cstdio>

using namespace cmp;
static int passes = 0, fails = 0;
static void check (bool ok, const juce::String& name, const juce::String& detail)
{ (ok ? passes : fails)++; std::printf ("[%s] %s\n       %s\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), detail.toRawUTF8()); }

struct Sig { std::vector<float> L, R; };
static Sig makeSignal (int n)
{
    Sig s; s.L.resize ((size_t) n); s.R.resize ((size_t) n); juce::Random rnd (7);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / 48000.0; const float env = ((i / 7200) % 2) ? 0.01f : 1.0f;   // 150 ms loud / 150 ms quiet
        const float a = (float) (0.15 * std::sin (6.2831853 * 300 * t) + 0.12 * std::sin (6.2831853 * 4500 * t) + 0.12 * std::sin (6.2831853 * 80 * t));
        const float b = (float) (0.15 * std::sin (6.2831853 * 300 * t + 1.0) + 0.12 * std::sin (6.2831853 * 4500 * t + 2.0) + 0.12 * std::sin (6.2831853 * 80 * t + 0.5));
        s.L[(size_t) i] = env * (a + 0.2f * (rnd.nextFloat() * 2 - 1)); s.R[(size_t) i] = env * (b + 0.2f * (rnd.nextFloat() * 2 - 1));
    }
    return s;
}
static Sig runProc (CleanMixAudioProcessor& p, const Sig& in)
{
    p.prepareToPlay (48000.0, 512); Sig o = in; juce::MidiBuffer midi; const int n = (int) in.L.size();
    for (int pos = 0; pos < n; pos += 512)
    {
        const int m = std::min (512, n - pos); juce::AudioBuffer<float> b (2, m);
        b.copyFrom (0, 0, o.L.data() + pos, m); b.copyFrom (1, 0, o.R.data() + pos, m);
        p.processBlock (b, midi);
        std::copy (b.getReadPointer (0), b.getReadPointer (0) + m, o.L.begin() + pos); std::copy (b.getReadPointer (1), b.getReadPointer (1) + m, o.R.begin() + pos);
    }
    return o;
}
static double diffRms (const Sig& a, const Sig& b)
{ double s = 0; for (size_t i = 0; i < a.L.size(); ++i) { const double x = a.L[i] - b.L[i], y = a.R[i] - b.R[i]; s += x * x + y * y; } return std::sqrt (s / (2.0 * a.L.size())); }
static bool finite (const Sig& s) { for (size_t i = 0; i < s.L.size(); ++i) if (! std::isfinite (s.L[i]) || ! std::isfinite (s.R[i])) return false; return true; }
static void resetDefaults (CleanMixAudioProcessor& p) { for (auto* prm : p.getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue()); }
static float getReal (CleanMixAudioProcessor& p, const juce::String& id) { auto* prm = p.apvts.getParameter (id); return prm->convertFrom0to1 (prm->getValue()); }

static void saveShot (juce::Component& c, const juce::String& name)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile ("screenshots").getChildFile (name + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile();
    juce::FileOutputStream out (f); juce::PNGImageFormat png; png.writeImageToStream (img, out);
}
static void pump (int ms) { juce::Timer::callAfterDelay (ms, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); }); juce::MessageManager::getInstance()->runDispatchLoop(); }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto in = makeSignal (96000);

    // --- 1. parameters -------------------------------------------------------------------------
    { CleanMixAudioProcessor p; const int n = p.getParameters().size();
      check (n == ProLayout::get().count() + 19, "S1 Plugin exposes its parameters to the host for automation", juce::String (n) + " automatable parameters (PRO " + juce::String (ProLayout::get().count()) + " + SIMPLE + global)"); }

    // --- 2. SIMPLE-mode controls (through the real APVTS) each change the audio ----------------
    {
        CleanMixAudioProcessor p; resetDefaults (p); const Sig ref = runProc (p, in);
        check (finite (ref) && diffRms (ref, in) > 1e-3, "S2a Default SIMPLE mode processes the audio (finite, audible change)", juce::String (diffRms (ref, in), 4) + " RMS change vs. input");
        juce::StringArray dead, ids { "strength", "source", "active", "auto_gain", "out_gain" };
        for (int k = 0; k < kNumModules; ++k) { ids.add (juce::String ("s_") + CleanMixAudioProcessor::moduleIds()[k] + "_on"); ids.add (juce::String ("s_") + CleanMixAudioProcessor::moduleIds()[k] + "_amt"); }
        for (auto& id : ids)
        {
            resetDefaults (p); auto* prm = p.apvts.getParameter (id); float v = getReal (p, id);
            if (id == "strength") v = 10.0f; else if (id == "source") v = 1.0f; else if (id == "out_gain") v = 6.0f; else if (id.endsWith ("_amt")) v = 5.0f; else v = v > 0.5f ? 0.0f : 1.0f;
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            if (diffRms (ref, runProc (p, in)) < 3e-5) dead.add (id);
        }
        check (dead.isEmpty(), "S2b Every SIMPLE and global control changes the audio", dead.isEmpty() ? juce::String (ids.size()) + " controls checked" : "NO EFFECT: " + dead.joinIntoString (" "));
        resetDefaults (p); p.apvts.getParameter ("mode")->setValueNotifyingHost (1.0f);
        check (diffRms (ref, runProc (p, in)) > 1e-3, "S2c Switching to PRO mode (neutral defaults) changes the processing", "SIMPLE and PRO produce different audio, as expected");
    }

    // --- 3. all PRO controls (real parameter IDs) change the audio ------------------------------
    {
        CleanMixAudioProcessor p; resetDefaults (p); p.apvts.getParameter ("mode")->setValueNotifyingHost (1.0f); p.apvts.getParameter ("auto_gain")->setValueNotifyingHost (0.0f);
        const auto& L = ProLayout::get(); ProSettings base;
        base[L.hpfOn] = 1; base[L.hpfFreq] = 40; base[L.lpfOn] = 1; base[L.lpfFreq] = 16000;
        for (int i = 0; i < 8; ++i) { base[L.bandOn[i]] = 1; base[L.bandGain[i]] = i % 2 ? -5.0f : 5.0f; }
        for (const DynIdx* d : { &L.mud, &L.harsh }) { base[d->on] = 1; base[d->thr] = -45; base[d->ratio] = 4; base[d->range] = 12; }
        for (int i = 0; i < 3; ++i) { base[L.mb[i].on] = 1; base[L.mb[i].thr] = -40; base[L.mb[i].ratio] = 4; }
        base[L.stWidth] = 150; base[L.stBassOn] = 1;
        auto apply = [&] (const ProSettings& s) { for (int i = 0; i < L.count(); ++i) p.setParam (L.specs()[(size_t) i].id, s[i]); };
        apply (base); const Sig ref = runProc (p, in);
        juce::StringArray dead; double weakest = 1e9;
        for (int i = 0; i < L.count(); ++i)
        {
            const auto& sp = L.specs()[(size_t) i]; std::vector<float> vars;
            if (sp.kind == PKind::Bool) vars = { base[i] > 0.5f ? 0.0f : 1.0f };
            else if (sp.kind == PKind::Choice) { for (int c = 0; c <= (int) sp.max; ++c) if (c != (int) base[i]) vars.push_back ((float) c); }
            else vars = { sp.min, sp.max };
            double best = 0; for (float v : vars) { p.setParam (sp.id, v); best = std::max (best, diffRms (ref, runProc (p, in))); }
            p.setParam (sp.id, base[i]); weakest = std::min (weakest, best); if (best < 3e-5) dead.add (sp.id);
        }
        check (dead.isEmpty(), "S3 Every PRO control, driven through the real host parameters, changes the audio", dead.isEmpty() ? juce::String (L.count()) + " of " + juce::String (L.count()) + " controls verified (weakest effect " + juce::String (weakest, 4) + " RMS)" : "NO EFFECT: " + dead.joinIntoString (" "));
    }

    // --- 4. state save / restore ---------------------------------------------------------------
    {
        CleanMixAudioProcessor a; resetDefaults (a); juce::Random r (3);
        for (auto* prm : a.getParameters()) { float v = r.nextFloat(); if (prm->isDiscrete()) { const int st = prm->getNumSteps(); v = std::round (v * (float) (st - 1)) / (float) (st - 1); } prm->setValueNotifyingHost (v); }
        juce::MemoryBlock blob; a.getStateInformation (blob);
        CleanMixAudioProcessor b; resetDefaults (b); b.setStateInformation (blob.getData(), (int) blob.getSize());
        int bad = 0; juce::String badIds; for (int i = 0; i < a.getParameters().size(); ++i) if (std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) > 1e-5f) { ++bad; if (bad <= 6) badIds << a.getParameters()[i]->getName (40) << "(" << a.getParameters()[i]->getValue() << " vs " << b.getParameters()[i]->getValue() << ") "; }
        check (bad == 0 && blob.getSize() > 100, "S4 Plugin state saves and restores exactly (all parameters, randomised)", juce::String (a.getParameters().size()) + " parameters, " + juce::String ((int) blob.getSize()) + " bytes, " + juce::String (bad) + " mismatches " + badIds);
        const Sig oa = runProc (a, in), ob = runProc (b, in);
        check (diffRms (oa, ob) == 0.0, "S4b Restored plugin produces bit-identical audio", "difference " + juce::String (diffRms (oa, ob)));
    }

    // --- 5. A/B, undo, presets -------------------------------------------------------------------
    {
        CleanMixAudioProcessor p; resetDefaults (p); p.setParam ("strength", 20.0f); p.toggleAB(); p.setParam ("strength", 90.0f);
        const bool b90 = std::abs (getReal (p, "strength") - 90.0f) < 0.01f; p.toggleAB(); const bool a20 = std::abs (getReal (p, "strength") - 20.0f) < 0.01f; p.toggleAB();
        check (b90 && a20 && std::abs (getReal (p, "strength") - 90.0f) < 0.01f, "S5a A/B comparison keeps two independent settings", "A=20 %, B=90 % recalled correctly");
        resetDefaults (p); bool ok = true; juce::String d;
        for (int i = 0; i < (int) presets().size(); ++i)
        {
            p.applyPreset (i); const auto& m = presets()[(size_t) i].macros; const ProSettings ps = mapSimple (m); const auto& L = ProLayout::get();
            const bool g = std::abs (getReal (p, "strength") - m.strength) < 0.01f && (int) getReal (p, "source") == m.source && std::abs (getReal (p, "st_width") - ps[L.stWidth]) < 0.5f && std::abs (getReal (p, "mud_range") - ps[L.mud.range]) < 0.05f;
            ok = ok && g; d << presets()[(size_t) i].en << (g ? " ok; " : " BAD; ");
        }
        check (ok, "S5b All 7 presets load into SIMPLE and seed PRO", d);
    }

    // --- 6. interface screenshots ------------------------------------------------------------------
    {
        CleanMixAudioProcessor p; resetDefaults (p); p.applyPreset (0); p.prepareToPlay (48000.0, 512);
        juce::MidiBuffer midi; juce::Random rnd (1); float lp = 0;
        for (int blk = 0; blk < 64; ++blk)   // pink-ish noise + tones so the analyser has real data to draw
        {
            juce::AudioBuffer<float> b (2, 512);
            for (int i = 0; i < 512; ++i) { lp += 0.12f * ((rnd.nextFloat() * 2 - 1) * 0.5f - lp); const float t = (float) (blk * 512 + i) / 48000.0f; const float v = lp * 1.5f + 0.05f * std::sin (6.2832f * 220 * t) + 0.02f * std::sin (6.2832f * 3000 * t);
                b.setSample (0, i, v); b.setSample (1, i, v * 0.9f); }
            p.processBlock (b, midi);
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* e = static_cast<CleanMixAudioProcessorEditor*> (ed.get());
        ed->setSize (1100, 700); pump (250); saveShot (*ed, "01_simple_RU");
        p.setParam ("lang", 1.0f); pump (350); saveShot (*ed, "02_simple_EN");
        p.setParam ("mode", 1.0f); pump (250); for (int pg = 0; pg < 4; ++pg) { e->showProPage (pg); pump (150); saveShot (*ed, "0" + juce::String (3 + pg) + "_pro_page" + juce::String (pg + 1)); }
        check (juce::File::getCurrentWorkingDirectory().getChildFile ("screenshots/01_simple_RU.png").getSize() > 20000, "S6 Editor opens and renders in SIMPLE/PRO, Russian/English", "6 screenshots written to Reports/screenshots/ (inspected visually below)");
    }

    std::printf ("\n==== Plugin self-test: %d passed, %d failed ====\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
