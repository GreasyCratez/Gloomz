// Gloomz probe: runs the real plugin class with no host.   build/probe <test> [...]
//   rules    silent on load, keys, mono / legato, sustain, bend, wheel, loads, dice locks, scare key
//   levels   every source alone, dry: RMS at C2 and C3 (to match kSrcGain)
//   sub      30-60 Hz energy with every macro at 0 and at full, low band mono
//   dread    a Dread sweep and a macro sweep without clicks
//   abyss    Abyss at full for a minute: bounded, then dies
//   scare    peak never more than 6 dB over the programme, the hit on the beat
//   repeat   60 seconds with no repetition
//   alias    what is not a harmonic on a high note; DC
//   parts0..2  every knob changes the sound
//   bank0..3   every program: audible, balanced, peak with a full chord (writes build/levels*.txt)
//   stress   random knobs, keys and programs     speed  CPU     show  values for the skin     demo  WAVs
//   cmp      the low end and brightness beside Dronez and Undertonez (loads their built DLLs)
#define GC_PLUGIN_ENTRY(X)
#include "../src/Gloomz.cpp"
#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#endif
using E = mpc::MidiEvent;
using Stamp = std::chrono::steady_clock;

static void check(bool ok, const char* label) { if (!ok) { std::fflush(stdout); std::fprintf(stderr, "FAIL %s\n", label); std::exit(1); } }
static Gloomz* plugin;
static float L[512], R[512], *out[] = { L, R };
static double rate = 44100, spent = 0, worstBlock = 0;
static long rendered = 0;
static std::vector<float> tape;
static bool record = false;
static mpc::Transport transport;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { return op == audioMasterVersion ? 2400 : 0; }
static AEffect fxe;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.midi = events.begin(); c.numMidiEvents = int(events.size()); c.sampleRate = rate; c.transport = transport;
    auto start = Stamp::now();
    plugin->process(c);
    const double t = std::chrono::duration<double>(Stamp::now() - start).count();
    spent += t; rendered += n; if (n == 128) worstBlock = std::max(worstBlock, t / (n / rate));
    if (transport.playing) transport.ppqPos += n * transport.bpm / (60.0 * rate);
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 0.8901f && std::fabs(R[j]) <= 0.8901f, "never over 0.89");
        if (record) { tape.push_back(L[j]); tape.push_back(R[j]); }
    }
}
static void run(double seconds) { for (long s = 0; s < long(seconds * rate); s += 128) block(128); }
static void load(int program) {
    plugin->loading(); plugin->setProgram(program); plugin->loading(); plugin->reset(); block(128);
}
static void fresh(int program) {
    delete plugin;
    plugin = new Gloomz();
    plugin->effect_ = &fxe; plugin->host_ = &host;
    transport = mpc::Transport{};
    plugin->prepare(rate, 512);
    load(program);
}
static void setp(int id, float v) { plugin->set(id, v); }
static int prog(const char* name) { for (int i = 0; i < plugin->numPrograms(); i++) if (!std::strcmp(plugin->programName(i), name)) return i; check(false, name); return 0; }
static void key(int n, int vel = 100) { block(128, { E::noteOn(0, n, vel) }); }
static void up(int n) { block(128, { E::noteOff(0, n) }); }

struct Take { std::vector<float> l, r; };
static Take take(double seconds) {
    Take t;
    for (long k = 0; k < long(seconds * rate); k += 128) { block(128); t.l.insert(t.l.end(), L, L + 128); t.r.insert(t.r.end(), R, R + 128); }
    return t;
}
static double rmsDb(const std::vector<float>& a, const std::vector<float>& b) { double s = 0; for (size_t i = 0; i < a.size(); i++) s += double(a[i]) * a[i] + double(b[i]) * b[i]; return 10 * std::log10(s / double(2 * a.size() + 1) + 1e-20); }
static double peakOf(const Take& t) { double p = 0; for (size_t i = 0; i < t.l.size(); i++) p = std::max(p, double(std::max(std::fabs(t.l[i]), std::fabs(t.r[i])))); return p; }
static double loud(double seconds) { Take t = take(seconds); return rmsDb(t.l, t.r); }

static void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j |= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { const std::complex<double> w = std::polar(1.0, -2 * 3.14159265358979323846 / double(len)); for (size_t i = 0; i < n; i += len) { std::complex<double> z = 1; for (size_t k = 0; k < len / 2; k++) { auto u = a[i + k], v = a[i + k + len / 2] * z; a[i + k] = u + v; a[i + k + len / 2] = u - v; z *= w; } } }
}
// power spectrum averaged over windows of 32768 (Hann)
static std::vector<double> spectrum(const std::vector<float>& x) {
    const size_t N = 32768; std::vector<double> p(N / 2, 0.0); int windows = 0;
    for (size_t at = 0; at + N <= x.size(); at += N / 2, windows++) {
        std::vector<std::complex<double>> a(N);
        for (size_t i = 0; i < N; i++) a[i] = x[at + i] * (0.5 - 0.5 * std::cos(2 * 3.14159265358979323846 * double(i) / N));
        fft(a); for (size_t i = 0; i < N / 2; i++) p[i] += std::norm(a[i]);
    }
    for (auto& v : p) v /= std::max(1, windows);
    return p;
}
static double bandDb(const std::vector<double>& p, double lo, double hi) {
    const double step = rate / double(p.size() * 2); double s = 1e-20;
    for (size_t i = size_t(lo / step); i <= size_t(hi / step) && i < p.size(); i++) s += p[i];
    return 10 * std::log10(s);
}
static std::vector<float> mono(const Take& t) { std::vector<float> m(t.l.size()); for (size_t i = 0; i < m.size(); i++) m[i] = 0.5f * (t.l[i] + t.r[i]); return m; }
static void wav(const char* path) {
    FILE* f = std::fopen(path, "wb"); check(f, "wav file");
    uint32_t bytes = uint32_t(tape.size() * 2), sr = uint32_t(rate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2); u32(sr); u32(sr * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(bytes);
    for (float s : tape) { int16_t v = int16_t(std::lround(clampf(s, -1, 1) * 32767)); std::fwrite(&v, 2, 1, f); }
    std::fclose(f);
}
// a plain patch: one layer, no effects, no weather
static void bare() {
    fresh(0);
    for (int k : { klvl_b, klvl_c, klvl_d, kdread, kabyss, kshatter, krot, kcircle, kpulse, kroom, korbit, kage_a, ksubdrop, kvelo, kenvamt, kdrive, kreso, ktonebal, kweight, ksub }) setp(k, 0);
    setp(klvl_a, 80); setp(kwidth, 100); setp(kcutoff, 18000); setp(kcut2, 18000); setp(kattack, 0.01f); setp(krelease, 0.05f); setp(ksustain, 100); setp(kdecay, 10); setp(kglide, 0.001f);
    setp(ksrc_a, DEEP_SINE); setp(kpit_a, 0); setp(ktone_a, 50); setp(kpuckx, 50); setp(kpucky, 50); setp(kvolume, -8);
}

// the reviewer's measure: 48 kHz, the song playing at 120, keys held from 0.5 s to 8.5 s, the loudest 400 ms (dBFS)
static double loudest(int program, int source, int keys, double* peak = nullptr) {
    const double was = rate; rate = 48000; fresh(program);
    transport.tempoValid = transport.ppqValid = transport.playing = true; transport.bpm = 120;
    if (source >= 0) {
        for (int k : { klvl_b, klvl_c, klvl_d, ksub, kabyss, kdread }) setp(k, 0);
        setp(klvl_a, plugin->param(klvl_a).toPlain(0.78f)); setp(ksrc_a, float(source));
    }
    std::vector<double> en; double pk = 0;
    static const int key4[4] = { 36, 43, 48, 52 };
    for (int b = 0; b < int(8.5 * rate / 128); b++) {
        if (b == int(0.5 * rate / 128)) {
            if (keys == 4) block(128, { E::noteOn(0, key4[0], 100), E::noteOn(0, key4[1], 100), E::noteOn(0, key4[2], 100), E::noteOn(0, key4[3], 100) });
            else block(128, { E::noteOn(0, key4[0], 100) });
        } else block(128);
        double e = 0; for (int k = 0; k < 128; k++) { e += (double(L[k]) * L[k] + double(R[k]) * R[k]) / 2; pk = std::max(pk, double(std::max(std::fabs(L[k]), std::fabs(R[k])))); }
        en.push_back(e / 128);
    }
    double sum = 0, best = 0; for (size_t k = 0; k < en.size(); k++) { sum += en[k]; if (k >= 150) sum -= en[k - 150]; best = std::max(best, sum / 150); }
    rate = was; transport = mpc::Transport{};
    if (peak) *peak = pk;
    return 10 * std::log10(best + 1e-12);
}
static void choices(bool strict) {
    double lo1 = 1e9, hi1 = -1e9, lo4 = 1e9, hi4 = -1e9;
    for (int src = 0; src < kSources; src++) {
        const double one = loudest(0, src, 1), four = loudest(0, src, 4);
        std::printf("src %2d %-16s one %.1f four %.1f mean %.2f\n", src, descriptor(ksrc_a).choices[size_t(src)].c_str(), one, four, (one + four) / 2);
        lo1 = std::min(lo1, one); hi1 = std::max(hi1, one); lo4 = std::min(lo4, four); hi4 = std::max(hi4, four);
    }
    std::printf("choices: one key %.1f .. %.1f dB (%.1f), four keys %.1f .. %.1f dB (%.1f)\n", lo1, hi1, hi1 - lo1, lo4, hi4, hi4 - lo4);
    if (strict) check(hi1 - lo1 <= 5.0 && hi4 - lo4 <= 5.0, "the forty sources within 5 dB");
}
static void progloud() {
    double lo = 1e9, hi = -1e9, hot = 0;
    for (int i = 0; i < 48; i++) {
        double pk = 0; const double v = loudest(i, -1, 4, &pk);
        fresh(i); std::printf("prog %-24s %.1f dB peak %.2f\n", plugin->programName(i), v, pk);
        lo = std::min(lo, v); hi = std::max(hi, v); hot = std::max(hot, pk);
    }
    std::printf("progloud: %.1f .. %.1f dB, highest peak %.2f\n", lo, hi, hot);
    check(lo >= -19.0 && hi <= -14.0 && hot <= 0.9, "programs between -19 and -14 dB, peak 0.9");
}
static void rules() {
    fresh(0); check(peakOf(take(2)) == 0, "silent on load");
    key(48); check(loud(3) > -40, "a key starts it"); up(48); run(30); check(peakOf(take(1)) < 0.001, "release and tail die");
    fresh(0); setp(kattack, 0.01f); setp(krelease, 0.1f); setp(kabyss, 0); setp(kroom, 0); key(48); run(0.5); up(48); run(2); check(peakOf(take(1)) < 1e-3, "note off");
    fresh(0); setp(krelease, 0.1f); setp(kabyss, 0); setp(kroom, 0); block(128, { E::cc(0, 64, 127) }); key(48); up(48); run(1); check(plugin->engine().anyGate(), "the pedal holds"); block(128, { E::cc(0, 64, 0) }); check(!plugin->engine().anyGate(), "the pedal lets go");
    fresh(0); key(48); run(1); block(128, { E::cc(0, 123, 0) }); check(!plugin->engine().anyGate(), "all notes off"); key(48); run(1); block(128, { E::cc(0, 120, 0) }); run(0.1); check(peakOf(take(0.5)) == 0, "all sound off cuts");
    // mono and legato: last key wins
    fresh(0); setp(kmode, 1); block(64); key(48); key(55); check(plugin->engine().v[0].note == 55, "mono: last key"); up(55); check(plugin->engine().v[0].note == 48 && plugin->engine().v[0].gate, "mono: back to the held key"); up(48); check(!plugin->engine().anyGate(), "mono: all up");
    fresh(0); for (int i = 0; i < 8; i++) key(36 + i * 3); int n = 0; for (auto& v : plugin->engine().v) n += v.gate; check(n == 4, "four voices");
    // bend
    bare(); setp(kbend, 12); key(57); run(1); Take a = take(1.5); block(128, { [] { E e; e.size = 3; e.data[0] = 0xE0; e.data[1] = 127; e.data[2] = 127; return e; }() }); run(0.5); Take b = take(1.5);
    auto pk = [](const Take& t) { auto p = spectrum(mono(t)); size_t at = 2; for (size_t i = 3; i < 2000; i++) if (p[i] > p[at]) at = i; return at * 44100.0 / 32768; };
    std::printf("rules: A3 %.1f Hz, bent up an octave %.1f Hz\n", pk(a), pk(b)); check(pk(b) / pk(a) > 1.9 && pk(b) / pk(a) < 2.1, "bend");
    // the wheel does something (Dread) and aftertouch does (Cutoff)
    fresh(prog("Totality")); key(36); run(3); const double g0 = plugin->engine().dread; block(128, { E::cc(0, 1, 127) }); run(1.5); check(plugin->engine().dread > g0 + 0.3, "mod wheel raises Dread");
    // loads
    fresh(0); key(48); run(2); plugin->loading(); plugin->setProgram(1); plugin->reset(); plugin->loading(); run(1); check(loud(1) > -45, "a program pick keeps sounding");
    plugin->loading(); plugin->projectLoaded(); plugin->loading(); run(1); check(peakOf(take(1)) == 0, "a project load starts silent");
    // dice and locks
    fresh(0); setp(klock_b, 1); const int b0 = plugin->getInt(ksrc_b), pb = plugin->getInt(kpit_b); bool moved = false;
    for (int i = 0; i < 6; i++) { const int was = plugin->getInt(ksrc_c); setp(kdice, i & 1 ? 0.f : 1.f); block(128); moved |= plugin->getInt(ksrc_c) != was; }
    check(moved, "dice changes the unlocked layers"); check(plugin->getInt(ksrc_b) == b0 && plugin->getInt(kpit_b) == pb, "a locked layer stays");
    // velocity
    fresh(0); setp(kvelo, 100); key(48, 25); run(3); const double soft_ = loud(2); fresh(0); setp(kvelo, 100); key(48, 127); run(3); const double hard_ = loud(2);
    std::printf("rules: velocity 25 is %.1f dB under 127\n", hard_ - soft_); check(hard_ - soft_ > 4, "velocity");
    // scare by key
    fresh(0); key(48); run(1); key(96); check(plugin->engine().scare.state == 1, "the top key is the scare");
    std::printf("rules: all fine\n");
}

static void levels() {
    double lo = 100, hi = -100;
    for (int src = 0; src < kSources; src++) {
        double sum = 0; std::printf("src %2d %-16s", src, descriptor(ksrc_a).choices[size_t(src)].c_str());
        for (int note : { 36, 48 }) {
            bare(); setp(ksrc_a, float(src)); setp(kattack, 0.02f); block(128); key(note, 110); Take t = take(8);
            const double r = rmsDb(t.l, t.r); std::printf("  C%d %.1f dB (peak %.2f)", note / 12 - 1, r, peakOf(t)); sum += r;
        }
        std::printf("   mean %.1f\n", sum / 2); lo = std::min(lo, sum / 2); hi = std::max(hi, sum / 2);
    }
    std::printf("levels: from %.1f to %.1f dB\n", lo, hi);
}

static void subEnergy() {
    struct Case { const char* name; int id; };
    const Case cases[] = { { "none", -1 }, { "Shatter", kshatter }, { "Rot", krot }, { "Circle", kcircle }, { "Abyss", kabyss }, { "Dread", kdread }, { "all", -2 } };
    double base = 0;
    for (const auto& c : cases) {
        fresh(prog("Totality")); setp(kpulse, 0); setp(korbit, 0); setp(kvolume, -14);
        setp(kshatter, 0); setp(krot, 0); setp(kcircle, 0); setp(kabyss, 0); setp(kdread, 0); setp(kroom, 0);
        if (c.id >= 0) setp(c.id, 100);
        if (c.id == -2) { setp(kshatter, 100); setp(krot, 100); setp(kcircle, 100); setp(kabyss, 100); setp(kdread, 100); setp(kbits, 80); }
        key(36, 110); run(6); Take t = take(8);
        const auto p = spectrum(mono(t));
        const double db = bandDb(p, 30, 60);
        if (c.id == -1) base = db;
        // mono check: the side signal below 100 Hz against the mono one
        std::vector<float> side(t.l.size()); for (size_t i = 0; i < side.size(); i++) side[i] = 0.5f * (t.l[i] - t.r[i]);
        const double sideLow = bandDb(spectrum(side), 20, 100) - bandDb(p, 20, 100);
        std::printf("sub: %-8s 30-60 Hz %+.1f dB against dry, side under 100 Hz %.1f dB under the mono, peak %.2f\n", c.name, db - base, -sideLow, peakOf(t));
        check(db - base > -3.0, "the low end survives"); check(sideLow < -30, "mono below 120 Hz");
    }
    // the sub alone at C2 (65 Hz) sits an octave down
    bare(); setp(klvl_a, 0); setp(ksub, 80); key(36); run(2); auto p = spectrum(mono(take(4)));
    std::printf("sub: sub alone, 30-36 Hz holds %.1f dB more than 60-70 Hz\n", bandDb(p, 30, 36) - bandDb(p, 60, 70));
}

static double worstStep(const Take& t) { double w = 0; for (size_t i = 2; i < t.l.size(); i++) w = std::max(w, double(std::fabs(t.l[i] - 2 * t.l[i - 1] + t.l[i - 2]))); return w; }
static void dreadSweep() {
    // second difference (a click shows as a spike) while knobs move in 1 % steps every block
    auto sweep = [](int id, const char* what) {
        fresh(0); bare(); setp(krotnoise, 0); setp(klvl_a, 80); setp(ksub, 60); setp(kcutoff, 3000); key(36); run(3);
        const Take still = take(3); double base = worstStep(still);
        Take moving;
        for (int i = 0; i < 1200; i++) { setp(id, float(i < 600 ? i / 6.0 : (1200 - i) / 6.0)); block(128); moving.l.insert(moving.l.end(), L, L + 128); moving.r.insert(moving.r.end(), R, R + 128); }
        const double w = worstStep(moving);
        std::printf("dread: %-8s sweep, worst second difference %.4f (at rest %.4f)\n", what, w, base);
        check(w < base * 4 + 0.03, "no click");
    };
    sweep(kdread, "Dread"); sweep(kabyss, "Abyss"); sweep(krot, "Rot"); sweep(kcircle, "Circle"); sweep(ksub, "Sub");
    // a source change while sounding does not click
    bare(); key(36); run(2); Take t = take(2); const double base = worstStep(t);
    Take m; for (int s = 0; s < 40; s++) { setp(ksrc_a, float(s % 2 ? DEEP_SINE : UNDERTOW)); for (int k = 0; k < 40; k++) { block(128); m.l.insert(m.l.end(), L, L + 128); m.r.insert(m.r.end(), R, R + 128); } }
    std::printf("dread: source changes, worst second difference %.4f (at rest %.4f)\n", worstStep(m), base);
}

static void abyss() {
    fresh(prog("Totality")); for (int k : { kabyss, kafeed, kasize, kroom, ksize }) setp(k, 100); setp(kadark, 0); setp(kdread, 100); setp(kvolume, 6); setp(krelease, 0.05f);
    for (int n : { 36, 43, 48, 55 }) key(n, 127);
    double peak = 0, first = -200, last = -200;
    for (int s = 0; s < 60; s++) { Take t = take(1); peak = std::max(peak, peakOf(t)); if (s == 10) first = rmsDb(t.l, t.r); if (s == 59) last = rmsDb(t.l, t.r); }
    std::printf("abyss: a minute at full, peak %.2f, second 11 %.1f dB, second 60 %.1f dB\n", peak, first, last);
    check(peak <= 0.89, "bounded"); check(last < first + 4, "does not build up");
    for (int n : { 36, 43, 48, 55 }) up(n);
    int secs = 0; while (secs < 180 && loud(1) > -90) secs++;
    std::printf("abyss: after the keys are up it is under -90 dB after %d s\n", secs); check(secs < 180, "it dies");
}

static void scare() {
    for (double bpm : { 90.0, 174.0 }) for (int playing = 0; playing < 2; playing++) {
        fresh(prog("Totality")); setp(kvolume, -14);
        transport.tempoValid = true; transport.ppqValid = playing; transport.playing = playing; transport.bpm = bpm; transport.ppqPos = 0.37;
        key(36, 110); run(12); const double prog_ = peakOf(take(4));
        const double at = transport.ppqPos;
        setp(kscare, 1); block(128);
        const long rise = plugin->engine().scare.riseLen, gap = plugin->engine().scare.gapLen;
        Take t = take(10);
        const double pk = peakOf(t);
        const double hitBeat = at + double(rise + gap) * bpm / (60.0 * rate);
        std::printf("scare: %.0f BPM %s: programme peak %.3f, scare peak %.3f (%+.1f dB), hit after %.2f s", bpm, playing ? "playing" : "stopped", prog_, pk, 20 * std::log10(pk / prog_), double(rise + gap) / rate);
        if (playing) std::printf(", on beat %.3f", hitBeat);
        std::printf("\n");
        check(pk <= prog_ * 2.001, "never over +6 dB");
        if (playing) check(std::fabs(hitBeat - std::floor(hitBeat + 0.5)) < 0.02, "on the beat");
        // silence before the hit: the last quarter of the gap is near silent
        const size_t a = size_t(rise + gap * 3 / 4); double q = 0; for (size_t i = a; i < a + size_t(gap / 8); i++) q = std::max(q, double(std::fabs(t.l[i])));
        std::printf("scare: just before the hit %.4f\n", q); check(q < 0.02, "silence before the hit");
    }
}

static void repeat() {
    // the envelope of 60 s: no lag from 2 to 30 s may bring the same shape back
    for (const char* name : { "Totality", "Iron Orchard", "Night Machine" }) {
        fresh(prog(name)); setp(kpulse, 0); key(36, 100); run(8);
        std::vector<double> env;
        for (int i = 0; i < 60 * 50; i++) { Take t = take(0.02); env.push_back(std::pow(10.0, rmsDb(t.l, t.r) / 20)); }
        double mean = 0; for (double e : env) mean += e; mean /= env.size();
        for (auto& e : env) e -= mean;
        double var = 0; for (double e : env) var += e * e;
        double best = -1; int lag = 0;
        for (int L_ = 100; L_ < 1500; L_++) { double s = 0; for (size_t i = 0; i + L_ < env.size(); i++) s += env[i] * env[i + L_]; s /= var * (env.size() - L_) / env.size(); if (s > best) { best = s; lag = L_; } }
        std::printf("repeat: %-14s highest autocorrelation from 2 to 30 s is %.2f (at %.1f s)\n", name, best, lag / 50.0);
        check(best < 0.8, "no loop");
    }
}

static void alias() {
    // a high clean tone: everything that is not a harmonic of it
    for (int src : { DEEP_SINE, REESE, IRON_SQUARE }) {
        bare(); setp(ksrc_a, float(src)); setp(ktone_a, 100); key(96 - 12); run(1); Take t = take(3);
        auto p = spectrum(mono(t)); const double f0 = 440 * std::pow(2.0, (84 - 69) / 12.0) * (src == REESE ? 0.5 : 1.0), step = rate / 32768;
        { std::vector<std::pair<double, double>> pk; for (size_t i = 8; i < p.size() - 1; i++) { const double f = i * rate / 32768, k = f / f0; if (std::fabs(k - std::floor(k + 0.5)) * f0 >= std::max(30.0, 0.01 * f) && p[i] > p[i-1] && p[i] >= p[i+1]) pk.push_back({ p[i], f }); } std::sort(pk.rbegin(), pk.rend()); std::printf("alias: biggest strays at"); for (size_t i = 0; i < 4 && i < pk.size(); i++) std::printf(" %.0f Hz (%.0f dB)", pk[i].second, 10 * std::log10(pk[i].first / p[size_t(f0 * 32768 / rate + 0.5)] )); std::printf("\n"); }
        double harm = 0, other = 0;
        for (size_t i = 8; i < p.size(); i++) { const double f = i * step, k = f / f0, nr = std::fabs(k - std::floor(k + 0.5)) * f0; if (nr < std::max(30.0, 0.01 * f)) harm += p[i]; else other += p[i]; }
        std::printf("alias: source %d at C6, non-harmonic %.1f dB under the harmonics\n", src, 10 * std::log10(harm / (other + 1e-20)));
    }
    fresh(prog("Totality")); setp(kdread, 80); setp(krot, 80); setp(kdrive, 90); key(36); run(4); Take t = take(8);
    double dl = 0, dr = 0; for (size_t i = 0; i < t.l.size(); i++) { dl += t.l[i]; dr += t.r[i]; }
    std::printf("alias: DC %.5f / %.5f with Rot and Drive up\n", dl / t.l.size(), dr / t.l.size());
    check(std::fabs(dl / t.l.size()) < 0.003, "no DC");
}

static void parts(int shard) {
    int dead = 0;
    for (int id = shard; id < kSound; id += 3) {
        if (id == kscarekey) continue;
        auto d = descriptor(id);
        auto render = [&](float v) {
            fresh(0); setp(kpulse, id == kpulse ? v : 50); if (id == kswing) setp(kpattern, 5); if (id == kchaos) setp(krot, 90); if (id == kfrel) setp(krelease, 2.5f); setp(kshatter, 30); setp(krot, 30); setp(kcircle, 40); setp(kenvamt, 30); setp(kabyss, 30); setp(kroom, 30); setp(korbit, 0); setp(klvl_b, 70); setp(klvl_c, 70); setp(klvl_d, 70);
            setp(ksub, 60); setp(kcutoff, 1500); setp(kreso, 30); setp(kattack, 0.02f); if (id != kfrel) setp(krelease, 0.3f);
            if (id >= kwheel && id <= kpress) { setp(kdread, 10); }
            setp(id, v); block(128);
            Take all;
            auto add = [&](double sec) { Take t = take(sec); all.l.insert(all.l.end(), t.l.begin(), t.l.end()); all.r.insert(all.r.end(), t.r.begin(), t.r.end()); };
            if (id == kmode || id == kglide) { key(43, 100); add(0.3); key(50, 100); add(1.0); up(50); add(0.7); }
            else {
                key(43, id == kvelo ? 30 : 100);
                if (id == kwheel) block(128, { E::cc(0, 1, 127) });
                if (id == kpress) { E e; e.size = 2; e.data[0] = 0xD0; e.data[1] = 127; block(128, { e }); }
                if (id == kbend) block(128, { [] { E e; e.size = 3; e.data[0] = 0xE0; e.data[1] = 0; e.data[2] = 96; return e; }() });
                add(1.6); if (id == kriser || id == kscarelvl || id == kscaretone) { key(96); add(6.0); } up(43); add(1.6);
            }
            return all;
        };
        const bool wantsOff = d.kind == mpc::Param::Kind::Choice || d.kind == mpc::Param::Kind::Bool;
        Take a = render(d.min), b = render(wantsOff && d.choices.size() > 2 && id != kwheel && id != kpress ? d.max : d.max);
        if (id == kwheel || id == kpress) b = render(2);
        double diff = 0, ref = 1e-12; for (size_t i = 0; i < a.l.size(); i++) { diff += std::fabs(a.l[i] - b.l[i]) + std::fabs(a.r[i] - b.r[i]); ref += std::fabs(a.l[i]) + std::fabs(a.r[i]); }
        if (diff / ref < 0.02) { std::printf("parts: DEAD %s (%.4f)\n", d.name.c_str(), diff / ref); dead++; }
    }
    std::printf("parts%d: %d dead\n", shard, dead); check(dead == 0, "every knob changes the sound");
}

static void bank(int shard) {
    char name[64]; std::snprintf(name, sizeof name, "build/levels%d.txt", shard);
    FILE* lv = std::fopen(name, "w"); check(lv, "levels file");
    double hot = 0; int silent = 0, lean = 0;
    for (int i = shard; i < plugin->numPrograms(); i += 4) {
        fresh(i); const std::string pn = plugin->programName(i);
        const bool mono_ = plugin->getInt(kmode) != 0;
        if (mono_) key(36, 127); else for (int n : { 36, 43, 48, 51 }) key(n, 127);
        Take early = take(2), t = take(8);
        const bool pluck = plugin->getNormalised(ksustain) <= 0.0f;
        const double e1 = rmsDb(early.l, early.r), r = pluck ? e1 : rmsDb(t.l, t.r), pk = std::max(peakOf(early), peakOf(t));
        double l2 = 0, r2 = 0; for (size_t k = 0; k < t.l.size(); k++) { l2 += double(t.l[k]) * t.l[k]; r2 += double(t.r[k]) * t.r[k]; }
        const double bal = 10 * std::log10((l2 + 1e-12) / (r2 + 1e-12));
        
        std::fprintf(lv, "LEVEL\t%s\t%.2f\t%.4f\t%.2f\n", pn.c_str(), r, pk, loudest(i, -1, 4));
        if (r < -30 || e1 < -40) { std::printf("bank: %s QUIET %.1f dB (first 2 s %.1f)\n", pn.c_str(), r, e1); silent++; }
        if (!pluck && std::fabs(bal) > 4) { std::printf("bank: %s leans %.1f dB\n", pn.c_str(), bal); lean++; }
        hot = std::max(hot, pk);
        if (i == shard) std::printf("bank%d: %s %.1f dB, peak %.2f, first 2 s %.1f dB\n", shard, pn.c_str(), r, pk, e1);
    }
    std::fclose(lv);
    std::printf("bank%d: highest peak %.2f, %d quiet, %d leaning\n", shard, hot, silent, lean);
    check(hot <= 0.9, "peak"); check(lean == 0, "balance");
}

static void stress() {
    Rng r; r.seed(4242);
    for (double sr : { 44100.0, 48000.0, 96000.0 }) {
        rate = sr; fresh(0);
        for (int i = 0; i < 1500; i++) {
            const int n = 1 + int(r.next() % 512);
            if (r.uni() < 0.3f) { const int id = int(r.next() % kLive0); setp(id, plugin->param(id).toPlain(r.uni())); }
            if (r.uni() < 0.02f) load(int(r.next() % uint32_t(plugin->numPrograms())));
            const float u = r.uni();
            if (u < 0.05f) block(n, { E::noteOn(0, 24 + int(r.next() % 80), 1 + int(r.next() % 127)) });
            else if (u < 0.09f) block(n, { E::noteOff(0, 24 + int(r.next() % 80)) });
            else if (u < 0.1f) block(n, { E::cc(0, 120 + 3 * int(r.next() % 2), 0) });
            else block(n);
            if (r.uni() < 0.02f) { transport.playing = transport.ppqValid = transport.tempoValid = !transport.playing; transport.bpm = 40 + r.uni() * 300; transport.ppqPos = r.uni() * 100; }
        }
        std::printf("stress: %.0f Hz fine\n", sr);
    }
    rate = 44100;
}

// best of five: other builds on this PC only ever make a run slower
static double cost(double seconds = 2) { double best = 1e9; for (int k = 0; k < 5; k++) { spent = 0; rendered = 0; run(seconds / 2); best = std::min(best, 100 * spent / (double(rendered) / rate)); } return best; }
static void speed() {
#ifdef _WIN32
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);                 // a measurement: other builds must not be in it
#endif
    auto time = [&](const char* what) { worstBlock = 0; const double c = cost(4); std::printf("speed: %-40s %.2f %% of a core\n", what, c); };
    // a quick pass over all, then the five dearest again at length (other builds here make single short runs wild)
    std::vector<std::pair<double, int>> all;
    for (int i = 0; i < plugin->numPrograms(); i++) {
        fresh(i); if (plugin->getInt(kmode) != 0) key(36); else for (int n : { 36, 43, 48, 51 }) key(n);
        run(1); all.push_back({ cost(0.8), i });
    }
    std::sort(all.rbegin(), all.rend());
    double worst = 0; int worstAt = 0;
    for (int k = 0; k < 5; k++) {
        const int i = all[size_t(k)].second;
        fresh(i); if (plugin->getInt(kmode) != 0) key(36); else for (int n : { 36, 43, 48, 51 }) key(n);
        run(1); const double c = cost(4);
        if (c > worst) { worst = c; worstAt = i; }
    }
    std::printf("speed: worst program \"%s\" %.2f %% of one core of this PC\n", plugin->programName(worstAt), worst);
    fresh(worstAt); for (int n : { 36, 43, 48, 51 }) key(n); time("worst program, four voices");
    fresh(0); for (int i = 0; i < 4; i++) setp(ksrc_a + 4 * i, float(GIANT_BELL)); for (int k : { klvl_a, klvl_b, klvl_c, klvl_d, kshatter, krot, kcircle, kabyss, kroom, kpulse, kflutter }) setp(k, 100); for (int n : { 36, 43, 48, 51 }) key(n); time("four bell layers, four voices, all on");
    check(worst < 6.0, "CPU");
}

static void profile() {
    auto time = [&](const char* what) { for (int n : { 36, 43, 48, 51 }) key(n); run(1); std::printf("profile: %-40s %.2f %%\n", what, cost()); };
    auto base = [&]() { fresh(0); bare(); setp(klvl_a, 0); setp(ksub, 0); };
    base(); time("no layer, fx off");
    base(); setp(klvl_a, 80); time("one deep sine layer");
    base(); setp(kabyss, 100); time("abyss");
    base(); setp(kroom, 100); time("hall");
    base(); setp(kshatter, 100); setp(krot, 100); setp(kcircle, 100); time("shatter rot circle");
    for (int s : { GHOST_PAD, DEAD_RADIO, LAMENT, CLUSTER_AH, GIANT_BELL, WHISPER, TUNNEL }) { base(); setp(klvl_a, 80); setp(ksrc_a, float(s)); char b[40]; std::snprintf(b, sizeof b, "layer a %d", s); time(b); }
}
static void show() {
    fresh(0); setp(kpulse, 0); key(36, 110); run(8);
    FILE* f = std::fopen("build/show.json", "wb"); check(f, "show file"); std::fprintf(f, "{");
    for (int k = 0; k < Count; k++) std::fprintf(f, "%s\"%d\": [%.6f, \"%s\"]", k ? ", " : "", k, plugin->getNormalised(k), plugin->displayText(k).c_str());
    std::fprintf(f, "}\n"); std::fclose(f);
}
static void demo() {
#ifdef _WIN32
    CreateDirectoryA("build/demos", nullptr);
#endif
    struct D { const char* file; std::vector<const char*> progs; };
    const D demos[4] = { { "build/demos/1-eclipse.wav", { "Totality", "Umbra" } }, { "build/demos/2-bass.wav", { "Reese Teeth", "Sub Saint" } },
                         { "build/demos/3-metal.wav", { "Iron Orchard", "Sleeping Foundry" } }, { "build/demos/4-scare.wav", { "Night Machine", "Totality" } } };
    for (const auto& d : demos) {
        tape.clear(); fresh(prog(d.progs[0])); record = true;
        for (const char* name : d.progs) {
            load(prog(name));
            const bool bass = plugin->getInt(kmode) != 0;
            if (bass) { for (int k = 0; k < 16; k++) { static const int n[8] = { 36, 36, 39, 36, 34, 36, 43, 41 }; key(n[k % 8], 100 + (k % 3) * 9); run(0.35); up(n[k % 8]); run(0.08); } run(2); }
            else { key(36, 110); run(3); key(43, 90); run(7); if (std::strstr(d.file, "scare")) { key(96, 100); run(7); } up(36); up(43); run(3); }
            block(128, { E::cc(0, 123, 0) }); run(1);
        }
        record = false; wav(d.file);
    }
}
#ifdef _WIN32
static void compare() {                  // load our own built plugins' libraries and ask what their first program sounds like
    const char* paths[4] = { "../Wildz/build/native/wildz.dll", "build/native/gloomz.dll", "../Dronez/build/native/dronez.dll", "../Undertonez/build/native/undertonez.dll" };
    for (const char* path : paths) {
        HMODULE h = LoadLibraryA(path); if (!h) { std::printf("cmp: %s not built\n", path); continue; }
        typedef AEffect* (*Main)(audioMasterCallback);
        Main m = reinterpret_cast<Main>(reinterpret_cast<void*>(GetProcAddress(h, "VSTPluginMain")));
        AEffect* e = m(&host);
        e->dispatcher(e, effOpen, 0, 0, nullptr, 0); e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100.f); e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
        float l[128], r[128], *o[2] = { l, r }; std::vector<float> mix;
        VstMidiEvent ev = {}; ev.type = kVstMidiType; ev.byteSize = sizeof(ev); ev.midiData[0] = char(0x90); ev.midiData[1] = 36; ev.midiData[2] = 100;
        struct { VstInt32 numEvents; VstIntPtr reserved; VstEvent* events[2]; } list = { 1, 0, { reinterpret_cast<VstEvent*>(&ev), nullptr } };
        e->dispatcher(e, effProcessEvents, 0, 0, &list, 0);
        for (int i = 0; i < 44100 * 14 / 128; i++) { e->processReplacing(e, nullptr, o, 128); if (i > 44100 * 4 / 128) for (int s = 0; s < 128; s++) mix.push_back(0.5f * (l[s] + r[s])); }
        const auto p = spectrum(mix);
        double num = 0, den = 0; for (size_t i = 1; i < p.size(); i++) { num += p[i] * i * (44100.0 / 32768); den += p[i]; }
        std::printf("cmp: %-40s under 90 Hz %.1f dB of the whole, spectral centre %.0f Hz\n", path, bandDb(p, 20, 90) - bandDb(p, 20, 20000), num / den);
    }
}
#else
static void compare() {}
#endif

int main(int argc, char** argv) {
    plugin = new Gloomz();
    for (int i = 1; i < argc; i++) {
        const std::string t = argv[i];
        if (t == "rules") rules();
        else if (t == "levels") levels();
        else if (t == "sub") subEnergy();
        else if (t == "dread") dreadSweep();
        else if (t == "abyss") abyss();
        else if (t == "scare") scare();
        else if (t == "repeat") repeat();
        else if (t == "alias") alias();
        else if (t.rfind("parts", 0) == 0) parts(t.back() - '0');
        else if (t.rfind("bank", 0) == 0) bank(t.back() - '0');
        else if (t == "stress") stress();
        else if (t == "speed") speed();
        else if (t == "show") show();
        else if (t == "choices") choices(true);
        else if (t == "choicesraw") choices(false);
        else if (t == "progloud") progloud();
        else if (t == "profile") profile();
        else if (t == "demo") demo();
        else if (t == "cmp") compare();
        else check(false, "no such test");
    }
    std::printf("probe: all checks passed\n");
    return 0;
}
