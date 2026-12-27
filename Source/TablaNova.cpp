#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

static const char* KNOB[] = {"Tune","Decay","Tone","Space","Trippy","Intensity","Humanize","Swing","Volume"};
static const char* PADS[2][12] = {
    {"Dha","Dhin","Na","Tin","Ge","Ke","Te","Tun","Kick","Snare","Bass","Rim"},
    {"Tha thom","Dhim","Nam","Din","Thom","Ki","Ta","Chapu","Kick","Snare","Bass","Rim"}};
static const char* PNAME[] = {"Teental","Keherwa","Dadra swing","Fill and roll","Club tabla",
    "Adi pulse","Korvai drive","Nam din flow","Chapu dance","Electro mridang"};
static const char* PAT[] = {"0110011003322110","0462.62304625.62","0.1.2.0.3.2.01.2","2.62.6220066.467","K.6.S.62K.K4S.67",
    "0..56.20.556.230","065065.0765.0650","4.2.3.5.4.2.3355","0.7.657.0.7.6577","K.5.S.6.K7K.S.56"};
static const char* FNAME[] = {"clean","temple","trippy","intense","human"};
// tune, decay, tone, space, trippy, intensity, humanize, swing, bpm
static const float FL[5][9] = {{.5f,.5f,.85f,.1f,0,.05f,.1f,0,90},{.42f,.75f,.65f,.6f,.05f,.05f,.35f,.1f,75},
    {.5f,.6f,.7f,.35f,.7f,.3f,.2f,0,110},{.55f,.35f,1,.1f,.15f,.75f,.15f,0,140},{.48f,.55f,.8f,.25f,0,.15f,.75f,.35f,100}};
static juce::String presetName(int i) { return juce::String(i + 1) + ". " + PNAME[i / 5] + ", " + FNAME[i % 5]; }

using Buf = std::vector<float>;
static void tone(Buf& d, double sr, double f, float a, double dec, double bend) {
    double p = 0;
    for (size_t i = 0; i < d.size(); ++i) {
        double t = i / sr, m = bend > 1 ? bend - (bend - 1) * std::exp(-t * 14) : 1 + (bend < 1 ? (1 / bend - 1) * std::exp(-t * 30) : 0);
        p += juce::MathConstants<double>::twoPi * f * m / sr;
        d[i] += a * (float)(std::sin(p) * std::exp(-t / dec));
    }
}
static void noise(Buf& d, double sr, float a, double dec, bool high) {
    juce::Random r(7); float l = 0;
    for (size_t i = 0; i < d.size(); ++i) {
        float x = r.nextFloat() * 2 - 1; l += .3f * (x - l);
        d[i] += a * (high ? x - l : l) * (float)std::exp(-(i / sr) / dec);
    }
}
struct Right { double f; std::vector<float> h; double dec; float n; };
struct Left { double f, dec, bend; float n, a; };
static std::array<Buf, 20> makeSounds(double sr) {
    const Right none{0,{},1,0}, na{330,{.15f,.7f,.5f,.25f},.16,.25f}, tin{330,{.6f,.5f,.15f},.3,.1f}, te{420,{.2f,.2f},.025,.8f}, tun{290,{1,.2f},.55,.05f};
    const Left no{0,1,1,0,0}, ge{92,.45,1.35,.04f,1.1f}, ke{180,.03,1,.7f,.2f}, th{105,.3,.85,.12f,1.1f};
    const std::pair<Right, Left> S[16] = {{na,ge},{tin,ge},{na,no},{tin,no},{none,ge},{none,ke},{te,no},{tun,no},
        {{262,{.5f,.6f,.4f},.12,.3f},th},{{262,{.8f,.5f,.2f},.35,.05f},th},{{392,{.3f,.8f,.5f,.3f},.2,.15f},no},{{262,{1,.5f,.25f,.1f},.4,.03f},no},
        {none,th},{{300,{.2f,.2f},.035,.7f},no},{{360,{.4f,.3f},.05,.9f},no},{{440,{.7f,.4f,.3f},.14,.35f},no}};
    std::array<Buf, 20> out;
    for (int n = 0; n < 16; ++n) {
        auto& d = out[n]; d.assign((size_t)(sr * 1.4), 0);
        const auto& r = S[n].first; const auto& l = S[n].second;
        for (size_t h = 0; h < r.h.size(); ++h) tone(d, sr, r.f * (h + 1), r.h[h], r.dec / (1 + h * .25), 1);
        if (r.f > 0) noise(d, sr, r.n, .008, true);
        if (l.f > 0) { tone(d, sr, l.f, l.a, l.dec, l.bend); noise(d, sr, l.n, .015, false); }
    }
    for (int n = 16; n < 20; ++n) out[n].assign((size_t)(sr * 1.5), 0);
    tone(out[16], sr, 48, 1, .22, .3); noise(out[16], sr, .2f, .004, true);
    tone(out[17], sr, 190, .6f, .07, .7); noise(out[17], sr, .9f, .09, true); tone(out[17], sr, 420, .3f, .05, 1);
    tone(out[18], sr, 55, 1, .6, .8); tone(out[18], sr, 110, .25f, .3, .8);
    tone(out[19], sr, 660, .8f, .03, 1); noise(out[19], sr, .5f, .005, true);
    for (auto& d : out) {
        float m = 0; for (float v : d) m = juce::jmax(m, std::abs(v));
        for (size_t i = 0; i < d.size(); ++i)
            d[i] *= .8f / (m > 0 ? m : 1) * juce::jmin(1.0f, i / 40.0f, (d.size() - i) / 400.0f);
    }
    return out;
}

class Proc : public juce::AudioProcessor {
public:
    juce::AudioProcessorValueTreeState state;
    std::atomic<int> preset{0}, lastPad{0}, hitCount{0}, capState{0}; // 0 none, 1 armed, 2 capturing, 3 ready
    std::atomic<unsigned> uiHits{0};
    std::atomic<bool> playOn{false}, recOn{false}, clearReq{false}, loopOn{false}, reverse{false};
    std::atomic<float> stretch{1};
    std::atomic<int> snap{2}; // half steps: 4 = 1/8, 2 = 1/16, 1 = 1/32

    static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
        juce::AudioProcessorValueTreeState::ParameterLayout p;
        const float def[] = {.5f,.5f,.85f,.1f,0,.05f,.1f,0,.75f};
        for (int i = 0; i < 9; ++i)
            p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{KNOB[i], 1}, KNOB[i], 0.0f, 1.0f, def[i]));
        p.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"bpm", 1}, "BPM (without host)", 60.0f, 180.0f, 90.0f));
        p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"bars", 1}, "Bars", juce::StringArray{"4 bars","8 bars","16 bars"}, 1));
        p.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"speed", 1}, "Time", juce::StringArray{"Half time","Normal time","Double time"}, 1));
        return p;
    }
    Proc() : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo(), true)),
             state(*this, nullptr, "TablaNova", layout()) {}

    void set(const char* id, float v) {
        auto* p = state.getParameter(id); p->setValueNotifyingHost(p->convertTo0to1(v));
    }
    void loadPreset(int i) {
        preset = i;
        for (int k = 0; k < 8; ++k) set(KNOB[k], FL[i % 5][k]);
        set("bpm", FL[i % 5][8]); clearReq = true;
    }
    float get(const char* id) const { return state.getRawParameterValue(id)->load(); }

    void prepareToPlay(double rate, int) override {
        sr = rate; snd = makeSounds(sr);
        for (auto& v : voices) v.data = nullptr;
        delay.assign((size_t)(sr * 2), 0); wr = 0;
        cap.assign((size_t)(sr * 130), 0); capLen = capPos = 0; capState = 0; loopOn = false;
        reverb.setSampleRate(sr); reverb.reset(); clock = 0; lastHalf = -1;
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

    void processBlock(juce::AudioBuffer<float>& out, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals nd; out.clear();
        const float decay = get("Decay"), tn = get("Tone"), trip = get("Trippy"), inten = get("Intensity"), hum = get("Humanize"),
                    swing = get("Swing"), vol = get("Volume"), space = get("Space");
        const float speeds[] = {.5f, 1, 2}; const float speed = speeds[(int)get("speed")];
        const int total = 64 << (int)get("bars"); // steps: 64, 128, 256
        double bpm = get("bpm"); bool host = false; double ppq = 0;
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; host = pos->getIsPlaying(); }
        }
        const bool playing = host || playOn;
        const double inc = bpm * 4 * speed / 60.0 / sr;
        if (host) clock = juce::jmax(0.0, ppq * 4 * speed);
        if (!playing) { clock = 0; lastHalf = -1; if (capState == 1 || capState == 2) capState = 0; }
        if (clearReq.exchange(false)) mine.fill(0);

        unsigned taps = uiHits.exchange(0);
        for (const auto m : midi) { auto msg = m.getMessage(); int n = msg.getNoteNumber() - 36; if (msg.isNoteOn() && n >= 0 && n < 12) taps |= 1u << n; }
        for (int i = 0; i < 12; ++i) if (taps & (1u << i)) {
            hit(i, .9f, 0, decay, trip, hum);
            if (recOn && playing) { const int q = snap; const long long k = std::llround(clock * 2 / q) * q; mine[(size_t)(k % (total * 2))] |= (uint16_t)(1 << i); }
        }

        auto* L = out.getWritePointer(0); auto* R = out.getWritePointer(1);
        const float g = 1 + inten * 4, norm = std::tanh(g);
        const float cut = 1 - std::exp(-juce::MathConstants<float>::twoPi * juce::jmin(500 * std::pow(36.0f, tn), (float)sr * .45f) / (float)sr);
        int capFrom = 0;
        for (int s = 0; s < out.getNumSamples(); ++s) {
            if (playing) {
                const long long half = (long long)std::floor(clock * 2);
                if (half != lastHalf) { lastHalf = half; onHalf((int)(half % (total * 2)), bpm * speed, decay, trip, hum, inten, swing); }
                clock += inc;
            }
            if (startCap) { startCap = false; capState = 2; capFrom = s; }
            float x = 0;
            for (auto& v : voices) if (v.data != nullptr) {
                if (v.wait > 0) { --v.wait; continue; }
                const int i = (int)v.pos;
                if (i + 1 >= v.len || v.gain < .0005f) { v.data = nullptr; continue; }
                x += (v.data[i] + (v.data[i + 1] - v.data[i]) * (float)(v.pos - i)) * v.gain;
                v.pos += v.inc; if (v.pos > sr * .04) v.gain *= v.fall;
            }
            if (inten > .05f) x = std::tanh(x * g) / norm;
            low += cut * (x - low); x = low;
            // wobbling echo for Trippy
            lfo += .3 / sr; if (lfo >= 1) lfo -= 1;
            const double dt = sr * (juce::jmin(1.8, 45.0 / bpm) + trip * .006 * std::sin(lfo * juce::MathConstants<double>::twoPi));
            double rd = wr - dt; while (rd < 0) rd += (double)delay.size();
            const float echo = delay[(size_t)rd % delay.size()];
            delay[(size_t)wr] = x * trip * .7f + echo * trip * .65f; wr = (wr + 1) % (int)delay.size();
            L[s] = R[s] = (x + echo) * vol;
        }
        juce::Reverb::Parameters rp; rp.roomSize = .6f; rp.wetLevel = space * .5f; rp.dryLevel = .7f; rp.width = 1;
        reverb.setParameters(rp); reverb.processStereo(L, R, out.getNumSamples());

        if (capState == 2) for (int s = capFrom; s < out.getNumSamples() && capPos < capLen; ++s) cap[(size_t)capPos++] = .5f * (L[s] + R[s]);
        if (capState == 2 && capPos >= capLen) capState = 3;
        if (loopOn && capState == 3) {
            out.clear();
            for (int s = 0; s < out.getNumSamples(); ++s) L[s] = R[s] = grain(loopPos++);
        } else loopPos = 0;
    }
    // overlap-add: stretches the captured loop and keeps its pitch
    float grain(long long t) const {
        const float f = stretch; const int W = 4096; float y = 0;
        for (int k = 0; k < 2; ++k) {
            const long long u = t + k * W / 2; const int ph = (int)(u % W);
            long long src = (long long)((u - ph) / f) + ph; src %= capLen;
            if (reverse) src = capLen - 1 - src;
            y += cap[(size_t)src] * (.5f - .5f * std::cos(juce::MathConstants<float>::twoPi * ph / W));
        }
        return y;
    }
    int loopLength() const { return (int)(capLen * stretch.load()); }
    double rate() const { return sr; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Tabla Nova"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& m) override {
        auto t = state.copyState(); t.setProperty("preset", preset.load(), nullptr);
        if (auto x = t.createXml()) copyXmlToBinary(*x, m);
    }
    void setStateInformation(const void* d, int n) override {
        if (auto x = getXmlFromBinary(d, n)) { auto t = juce::ValueTree::fromXml(*x); preset = juce::jlimit(0, 49, (int)t.getProperty("preset", 0)); state.replaceState(t); }
    }
private:
    struct Voice { const float* data = nullptr; int len = 0, wait = 0; double pos = 0, inc = 1; float gain = 0, fall = 1; };
    std::array<Voice, 48> voices; int next = 0;
    std::array<Buf, 20> snd; std::array<uint16_t, 512> mine{};
    Buf delay, cap; int wr = 0, capLen = 0, capPos = 0; bool startCap = false;
    double sr = 44100, clock = 0, lfo = 0; long long lastHalf = -1, loopPos = 0; float low = 0;
    juce::Reverb reverb; juce::Random rng;

    void hit(int pad, float vel, int wait, float decay, float trip, float hum) {
        const int set_ = preset / 25; const int i = pad < 8 ? set_ * 8 + pad : 16 + pad - 8;
        float semi = (get("Tune") - .5f) * 24 + (rng.nextFloat() - .5f) * hum * .5f;
        if (rng.nextFloat() < trip * .15f) semi += rng.nextBool() ? 12.0f : 7.0f;
        auto& v = voices[(size_t)(next++ % 48)];
        v = {snd[(size_t)i].data(), (int)snd[(size_t)i].size(), wait, 0, std::pow(2.0, semi / 12.0),
             vel * (1 - rng.nextFloat() * hum * .45f), (float)std::exp(-1.0 / (sr * (.03 + decay * decay * 1.4)))};
        lastPad = pad; ++hitCount;
    }
    void onHalf(int h, double tempo, float decay, float trip, float hum, float inten, float swing) {
        const double stepLen = sr * 15 / tempo;
        for (int p = 0; p < 12; ++p) if (mine[(size_t)h] & (1 << p)) hit(p, .9f, 0, decay, trip, hum);
        const int step = h / 2, s = step % 16, bar = step / 16, d = preset / 25;
        if (h % 2 != 0) { if (s % 2 != 0 && rng.nextFloat() < inten * .35f) hit(d == 0 ? 6 : 5, .3f + inten * .3f, 0, decay, trip, hum); return; }
        if (h == 0 && capState == 1) { capLen = juce::jmin((int)cap.size(), (int)(stepLen * (64 << (int)get("bars")))); capPos = 0; startCap = true; }
        char c = PAT[preset / 5][s];
        if (bar % 4 == 3 && s >= 12) c = (d == 0 ? "6725" : "5657")[s - 12];
        else if (bar % 2 == 1 && s == 14 && c == '.') c = '6';
        if (c == '.') return;
        const int pad = c == 'K' ? 8 : c == 'S' ? 9 : c == 'B' ? 10 : c - '0';
        const int wait = (int)((s % 2 ? swing * stepLen * .35 : 0) + rng.nextFloat() * hum * .018 * sr);
        hit(pad, s % 4 ? .7f : .95f, wait, decay, trip, hum);
    }
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit Editor(Proc& pr) : AudioProcessorEditor(pr), p(pr) {
        auto& lf = getLookAndFeel();
        const juce::Colour ink(0xff47200c), accent(0xffb9480f), pale(0xffffe4ae);
        lf.setColour(juce::Slider::rotarySliderFillColourId, accent);
        lf.setColour(juce::Slider::thumbColourId, ink);
        lf.setColour(juce::Slider::textBoxTextColourId, ink);
        lf.setColour(juce::Label::textColourId, ink);
        lf.setColour(juce::TextButton::buttonColourId, pale);
        lf.setColour(juce::TextButton::buttonOnColourId, accent);
        lf.setColour(juce::TextButton::textColourOffId, ink);
        lf.setColour(juce::ComboBox::backgroundColourId, pale);
        lf.setColour(juce::ComboBox::textColourId, ink);
        lf.setColour(juce::PopupMenu::backgroundColourId, pale);
        lf.setColour(juce::PopupMenu::textColourId, ink);
        lf.setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);

        for (int i = 0; i < 50; ++i) presets.addItem(presetName(i), i + 1);
        presets.setSelectedId(p.preset + 1, juce::dontSendNotification);
        presets.onChange = [this] { p.loadPreset(presets.getSelectedId() - 1); p.playOn = true; play.setToggleState(true, juce::dontSendNotification); labelPads(); };
        addAndMakeVisible(presets);
        const char* ids[] = {"bars", "speed"};
        for (int i = 0; i < 2; ++i) {
            auto* c = static_cast<juce::AudioParameterChoice*>(p.state.getParameter(ids[i]));
            combo[i].addItemList(c->choices, 1); addAndMakeVisible(combo[i]);
            comboAtt[i] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(p.state, ids[i], combo[i]);
        }
        snap.addItemList({"Snap 1/8", "Snap 1/16", "Snap 1/32"}, 1); snap.setSelectedId(p.snap == 4 ? 1 : p.snap == 2 ? 2 : 3, juce::dontSendNotification);
        snap.onChange = [this] { p.snap = 4 >> (snap.getSelectedId() - 1); }; addAndMakeVisible(snap);
        fit.addItemList({"Fit 1x", "Stretch 2x", "Squeeze 1/2"}, 1); fit.setSelectedId(1, juce::dontSendNotification);
        fit.onChange = [this] { const float f[] = {1, 2, .5f}; p.stretch = f[fit.getSelectedId() - 1]; }; addAndMakeVisible(fit);

        for (int i = 0; i < 10; ++i) {
            const char* id = i < 9 ? KNOB[i] : "bpm";
            knob[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            knob[i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 16);
            name[i].setText(i < 9 ? KNOB[i] : "BPM", juce::dontSendNotification);
            name[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(knob[i]); addAndMakeVisible(name[i]);
            att[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state, id, knob[i]);
        }
        for (int i = 0; i < 12; ++i) { pad[i].onStateChange = [this, i] { const bool d = pad[i].isDown(); if (d && !held[i]) p.uiHits |= 1u << i; held[i] = d; }; addAndMakeVisible(pad[i]); }
        labelPads();
        juce::TextButton* b[] = {&play, &rec, &clear, &resample, &loop, &rev, &save};
        const char* t[] = {"Play", "Record my hits", "Clear hits", "Resample loop", "Play resample", "Reverse", "Save WAV"};
        for (int i = 0; i < 7; ++i) { b[i]->setButtonText(t[i]); addAndMakeVisible(*b[i]); }
        for (auto* x : {&play, &rec, &loop, &rev}) x->setClickingTogglesState(true);
        play.setToggleState(p.playOn, juce::dontSendNotification);
        rec.setToggleState(p.recOn, juce::dontSendNotification);
        loop.setToggleState(p.loopOn, juce::dontSendNotification);
        rev.setToggleState(p.reverse, juce::dontSendNotification);
        play.onClick = [this] { p.playOn = play.getToggleState(); };
        rec.onClick = [this] { p.recOn = rec.getToggleState(); };
        clear.onClick = [this] { p.clearReq = true; };
        resample.onClick = [this] { p.loopOn = false; loop.setToggleState(false, juce::dontSendNotification); p.playOn = true; play.setToggleState(true, juce::dontSendNotification); p.capState = 1; };
        loop.onClick = [this] { p.loopOn = loop.getToggleState(); };
        rev.onClick = [this] { p.reverse = rev.getToggleState(); };
        save.onClick = [this] { saveWav(); };
        setSize(760, 640); startTimerHz(30);
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xfff8c56a));
        g.setColour(juce::Colour(0xff47200c)); g.setFont(juce::Font(juce::FontOptions("Georgia", 32.0f, juce::Font::bold)));
        g.drawText("Tabla Nova", 16, 8, 240, 40, juce::Justification::left);
        const bool m = p.preset >= 25;
        const juce::Point<float> left(250, 155), right(510, 155);
        if (m) { g.setColour(juce::Colour(0xff8d3f14)); g.fillRoundedRectangle(250, 70, 260, 170, 50); }
        for (auto c : {left, right}) {
            const float r = c == left ? 90.0f : 76.0f;
            const float k[] = {1.12f, 1.0f, .82f, .4f}; const juce::uint32 col[] = {0xff6b3413, 0xffd9a868, 0xfff6dfb4, 0xff2b160c};
            for (int i = 0; i < 4; ++i) { g.setColour(juce::Colour(col[i])); const float w = r * k[i] * (m ? .7f : 1.0f), h = r * k[i]; g.fillEllipse(c.x - w, c.y - h, w * 2, h * 2); }
        }
        if (flash > 0) {
            const int n = p.lastPad;
            const bool leftOnly = n == 8 || n == 10 || (!m && (n == 4 || n == 5)) || (m && n == 4);
            const bool both = !leftOnly && ((!m && n < 2) || (m && n < 2));
            g.setColour(juce::Colour(0xffff5a00).withAlpha(flash));
            const float s = 20 + (1 - flash) * 50;
            if (leftOnly || both) g.drawEllipse(left.x - s / 2, left.y + 20 - s / 2, s, s, 6);
            if (!leftOnly) g.drawEllipse(right.x - s / 2, right.y + 35 - s / 2, s, s, 6);
            g.setColour(juce::Colour(0xff47200c)); g.setFont(20.0f);
            g.drawText(PADS[m ? 1 : 0][n], 280, 245, 200, 24, juce::Justification::centred);
        }
    }
    void resized() override {
        presets.setBounds(270, 14, 260, 30); combo[0].setBounds(536, 14, 90, 30); combo[1].setBounds(632, 14, 112, 30);
        play.setBounds(16, 275, 90, 30); rec.setBounds(114, 275, 130, 30); snap.setBounds(252, 275, 110, 30); clear.setBounds(370, 275, 100, 30);
        for (int i = 0; i < 12; ++i) pad[i].setBounds(16 + (i % 6) * 122, 315 + (i / 6) * 52, 118, 48);
        for (int i = 0; i < 10; ++i) { const int x = 16 + (i % 5) * 146, y = 425 + (i / 5) * 84; name[i].setBounds(x, y, 140, 16); knob[i].setBounds(x, y + 14, 140, 68); }
        resample.setBounds(16, 598, 130, 30); loop.setBounds(154, 598, 130, 30); rev.setBounds(292, 598, 90, 30); fit.setBounds(390, 598, 120, 30); save.setBounds(518, 598, 110, 30);
    }
private:
    void labelPads() { for (int i = 0; i < 12; ++i) pad[i].setButtonText(PADS[p.preset / 25][i]); }
    void timerCallback() override {
        const int n = p.hitCount; if (n != seen) { seen = n; flash = 1; } else flash = juce::jmax(0.0f, flash - .12f);
        resample.setButtonText(p.capState == 1 || p.capState == 2 ? "Capturing..." : "Resample loop");
        save.setEnabled(p.capState == 3); loop.setEnabled(p.capState == 3);
        repaint(0, 55, getWidth(), 215);
    }
    void saveWav() {
        chooser = std::make_unique<juce::FileChooser>("Save loop", juce::File(), "*.wav");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [this](const juce::FileChooser& fc) {
                auto f = fc.getResult(); if (f == juce::File() || p.capState != 3) return;
                juce::AudioBuffer<float> b(1, p.loopLength());
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample(0, i, p.grain(i));
                f.deleteFile(); auto os = f.createOutputStream(); if (os == nullptr) return;
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(os.get(), p.rate(), 1, 24, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples()); }
            });
    }
    Proc& p;
    juce::ComboBox presets, combo[2], snap, fit;
    juce::Slider knob[10]; juce::Label name[10];
    juce::TextButton pad[12], play, rec, clear, resample, loop, rev, save; bool held[12] = {};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att[10];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAtt[2];
    std::unique_ptr<juce::FileChooser> chooser;
    int seen = 0; float flash = 0;
};

juce::AudioProcessorEditor* Proc::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Proc(); }
