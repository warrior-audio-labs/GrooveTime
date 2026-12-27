#include "plugin.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <mutex>
#include <osdialog.h>
extern "C" {
#include "miniz.h"

// Standard module-menu shortcut fallback for keyboard/RackAccess users.
// RackAccess normally handles Command+Enter (Control+Enter on macOS); if its
// key hook is inactive or throws while building a menu, Rack's own key
// dispatch reaches the module widget and opens the same context menu.
static bool warriorIsModuleMenuKey(int key, int mods, int action) {
	if (action != GLFW_PRESS || (key != GLFW_KEY_ENTER && key != GLFW_KEY_KP_ENTER))
		return false;
	int m = mods & RACK_MOD_MASK;
	if (m == RACK_MOD_CTRL)
		return true;
#if defined ARCH_MAC
	if (m == GLFW_MOD_CONTROL)
		return true;
#endif
	return false;
}

}

namespace {

static constexpr int kOutputs = 3;
static constexpr int kGrooveSteps = 16;
static constexpr int kMaxQueue = 64;
static constexpr float kMinBpm = 30.f;
static constexpr float kMaxBpm = 300.f;
static constexpr float kDefaultBpm = 120.f;
static constexpr float kPulseSeconds = 0.005f;
static constexpr float kPulseVolts = 10.f;

enum RateIndex {
	RATE_16TH = 0,
	RATE_8TH,
	RATE_32ND,
	RATE_32ND_TRIPLET,
	RATE_16TH_TRIPLET,
	RATE_8TH_TRIPLET,
	RATE_COUNT
};

static const char* rateLabels[RATE_COUNT] = {
	"16th",
	"8th",
	"32nd",
	"32nd triplet",
	"16th triplet",
	"8th triplet"
};

// Pulses per quarter note (PPQ). Step interval = (60/BPM) / ppq.
static const float ratePpq[RATE_COUNT] = {
	4.f,  // 16th
	2.f,  // 8th
	8.f,  // 32nd
	12.f, // 32nd triplet
	6.f,  // 16th triplet
	3.f   // 8th triplet
};

struct GrooveTemplate {
	const char* name;
	float offsets[kGrooveSteps]; // fraction of one step interval, 0..0.5
};

static void fillConst(float* t, float v) {
	for (int i = 0; i < kGrooveSteps; i++) t[i] = v;
}
static void fillAlternating(float* t, float even, float odd) {
	for (int i = 0; i < kGrooveSteps; i++) t[i] = (i % 2 == 0) ? even : odd;
}
static void fillPattern4(float* t, float a, float b, float c, float d) {
	float p[4] = {a, b, c, d};
	for (int i = 0; i < kGrooveSteps; i++) t[i] = p[i % 4];
}

static std::array<GrooveTemplate, 26> makeGrooves() {
	std::array<GrooveTemplate, 26> g{};
	int n = 0;
	auto add = [&](const char* name) -> float* {
		g[n].name = name;
		fillConst(g[n].offsets, 0.f);
		return g[n++].offsets;
	};
	// 0 MPC Swing
	{ float* t = add("MPC Swing"); fillAlternating(t, 0.f, 0.25f); }
	// 1 MPC60
	{ float* t = add("MPC60"); fillAlternating(t, 0.f, 0.28f); }
	// 2 MPC3000
	{ float* t = add("MPC3000"); fillAlternating(t, 0.f, 0.33f); }
	// 3 Garage 2-Step
	{ float* t = add("Garage 2-Step"); fillAlternating(t, 0.f, 0.38f); /* off 16ths late, slight variation */ for(int i=1;i<16;i+=4) t[i]=0.30f; }
	// 4 Triplet Shuffle
	{ float* t = add("Triplet Shuffle"); fillAlternating(t, 0.f, 0.333f); }
	// 5 Dubstep
	{ float* t = add("Dubstep"); fillAlternating(t, 0.f, 0.10f); }
	// 6 Reggae
	{ float* t = add("Reggae"); fillAlternating(t, 0.f, 0.30f); for(int i=1;i<16;i+=4) t[i]=0.22f; }
	// 7 Cumbia
	{ float* t = add("Cumbia"); fillPattern4(t, 0.f, 0.12f, 0.06f, 0.10f); }
	// 8 Boom-Bap
	{ float* t = add("Boom-Bap"); fillAlternating(t, 0.f, 0.38f); }
	// 9 G-Funk
	{ float* t = add("G-Funk"); fillAlternating(t, 0.f, 0.42f); }
	// 10 Neo-Soul / Lo-Fi (odd 16ths cycle 0.40,0.34,0.36,0.30)
	{ float* t = add("Neo-Soul / Lo-Fi"); float v[4]={0.40f,0.34f,0.36f,0.30f}; for(int k=0;k<8;k++){t[k*2]=0.f; t[k*2+1]=v[k%4];} }
	// 11 Electro
	{ float* t = add("Electro"); fillAlternating(t, 0.f, 0.30f); }
	// 12 Chicago House
	{ float* t = add("Chicago House"); fillAlternating(t, 0.f, 0.18f); }
	// 13 Deep House
	{ float* t = add("Deep House"); fillAlternating(t, 0.f, 0.24f); }
	// 14 Detroit Techno
	{ float* t = add("Detroit Techno"); fillAlternating(t, 0.f, 0.10f); }
	// 15 Acid House
	{ float* t = add("Acid House"); fillAlternating(t, 0.f, 0.20f); }
	// 16 Disco Shuffle (8th grid: offbeat 8ths late = 16th steps 2,6,10,14)
	{ float* t = add("Disco Shuffle"); fillConst(t, 0.f); t[2]=0.35f; t[6]=0.35f; t[10]=0.35f; t[14]=0.35f; }
	// 17 Jungle (odd 16ths cycle 0.45,0.30,0.40,0.35)
	{ float* t = add("Jungle"); float v[4]={0.45f,0.30f,0.40f,0.35f}; for(int k=0;k<8;k++){t[k*2]=0.f; t[k*2+1]=v[k%4];} }
	// 18 Liquid DnB
	{ float* t = add("Liquid DnB"); fillAlternating(t, 0.f, 0.15f); }
	// 19 Trap (odd 16ths cycle 0.12,0.24)
	{ float* t = add("Trap"); fillAlternating(t, 0.f, 0.18f); t[3]=0.24f; t[7]=0.24f; t[11]=0.24f; t[15]=0.24f; t[1]=0.12f; t[5]=0.12f; t[9]=0.12f; t[13]=0.12f; }
	// 20 Grime
	{ float* t = add("Grime"); fillAlternating(t, 0.f, 0.12f); }
	// 21 Speed Garage
	{ float* t = add("Speed Garage"); fillAlternating(t, 0.f, 0.26f); }
	// 22 Amapiano (odd 16ths cycle 0.28,0.18,0.24,0.20)
	{ float* t = add("Amapiano"); float v[4]={0.28f,0.18f,0.24f,0.20f}; for(int k=0;k<8;k++){t[k*2]=0.f; t[k*2+1]=v[k%4];} }
	// 23 Afrobeat
	{ float* t = add("Afrobeat"); fillAlternating(t, 0.f, 0.20f); }
	// 24 Phonk
	{ float* t = add("Phonk"); fillAlternating(t, 0.f, 0.34f); }
	// 25 Footwork (odd 16ths cycle 0.44,0.22,0.44,0.30)
	{ float* t = add("Footwork"); float v[4]={0.44f,0.22f,0.44f,0.30f}; for(int k=0;k<8;k++){t[k*2]=0.f; t[k*2+1]=v[k%4];} }
	return g;
}

static const std::array<GrooveTemplate, 26> kGrooves = makeGrooves();

static inline float clampf(float v, float lo, float hi) {
	return std::fmin(hi, std::fmax(lo, v));
}
static inline bool gtIsFinite(float v) {
	return std::isfinite(v);
}
static inline float safeParam(float v, float def, float lo, float hi) {
	if (!gtIsFinite(v)) return def;
	return clampf(v, lo, hi);
}

struct PendingPulse {
	float timeLeft = 0.f;
	bool active = false;
};

struct OutputEngine {
	float phase = 0.f; // 0..1 within one step
	int stepIndex = 0; // counts steps for groove table
	dsp::PulseGenerator pulse;
	std::array<PendingPulse, kMaxQueue> queue{};

	void reset() {
		phase = 0.f;
		stepIndex = 0;
		pulse.reset();
		for (auto& p : queue) p.active = false;
	}

	void schedule(float delaySeconds) {
		// delaySeconds may be 0 -> fire immediately
		if (delaySeconds <= 0.f) {
			pulse.trigger(kPulseSeconds);
			return;
		}
		// find free slot
		for (auto& p : queue) {
			if (!p.active) {
				p.active = true;
				p.timeLeft = delaySeconds;
				return;
			}
		}
		// queue full: drop newest (the one we're trying to add) - documented
	}

	void process(float dt) {
		for (auto& p : queue) {
			if (!p.active) continue;
			p.timeLeft -= dt;
			if (p.timeLeft <= 0.f) {
				p.active = false;
				pulse.trigger(kPulseSeconds);
			}
		}
	}
};

static std::string readFileBytes(const std::string& path, bool& ok) {
	ok = false;
	FILE* f = std::fopen(path.c_str(), "rb");
	if (!f) return {};
	std::fseek(f, 0, SEEK_END);
	long sz = std::ftell(f);
	if (sz < 0 || sz > (1 << 20)) { std::fclose(f); return {}; } // 1MB cap
	std::fseek(f, 0, SEEK_SET);
	std::string data;
	data.resize((size_t)sz);
	if (sz > 0 && std::fread(&data[0], 1, (size_t)sz, f) != (size_t)sz) {
		std::fclose(f);
		return {};
	}
	std::fclose(f);
	ok = true;
	return data;
}

static bool gzipDecompress(const std::string& in, std::string& out) {
	if (in.size() < 2) return false;
	const unsigned char* b = (const unsigned char*)in.data();
	size_t n = in.size();
	if (!(b[0] == 0x1f && b[1] == 0x8b)) {
		// Not gzip; maybe plain XML
		out = in;
		return true;
	}
	// Minimal gzip header parse (RFC 1952)
	if (n < 18) return false;
	if (b[2] != 8) return false; // deflate only
	unsigned char flg = b[3];
	size_t pos = 10;
	// FEXTRA
	if (flg & 0x04) {
		if (pos + 2 > n) return false;
		size_t xlen = (size_t)b[pos] | ((size_t)b[pos + 1] << 8);
		pos += 2 + xlen;
	}
	// FNAME
	if (flg & 0x08) {
		while (pos < n && b[pos] != 0) pos++;
		if (pos >= n) return false;
		pos++;
	}
	// FCOMMENT
	if (flg & 0x10) {
		while (pos < n && b[pos] != 0) pos++;
		if (pos >= n) return false;
		pos++;
	}
	// FHCRC
	if (flg & 0x02) {
		if (pos + 2 > n) return false;
		pos += 2;
	}
	if (pos + 8 > n) return false; // header + trailer
	size_t deflateSize = n - pos - 8; // exclude 8-byte trailer
	const unsigned char* deflateData = b + pos;

	size_t outCapacity = 256 * 1024;
	std::string result;
	result.resize(outCapacity);
	size_t inSize = deflateSize;
	size_t outSize = outCapacity;
	int flags = TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF;
	tinfl_decompressor decomp;
	tinfl_init(&decomp);
	tinfl_status st = tinfl_decompress(&decomp, deflateData, &inSize, (mz_uint8*)&result[0], (mz_uint8*)&result[0], &outSize, flags);
	if (st == TINFL_STATUS_HAS_MORE_OUTPUT) {
		// grow and continue in a loop
		// Need to restart with larger buffer; simplest: use heap helper by copying to a vector approach
		// Fallback: use tinfl_decompress_mem_to_heap-like manual loop
		// Restart with bigger buffer
		result.resize(1024 * 1024);
		outSize = result.size();
		inSize = deflateSize;
		tinfl_init(&decomp);
		st = tinfl_decompress(&decomp, deflateData, &inSize, (mz_uint8*)&result[0], (mz_uint8*)&result[0], &outSize, flags);
	}
	if (st != TINFL_STATUS_DONE) return false;
	result.resize(outSize);
	out.swap(result);
	return true;
}

static bool parseFloatAttr(const std::string& tag, const char* key, float& value) {
	std::string needle = std::string(key) + "=\"";
	size_t p = tag.find(needle);
	if (p == std::string::npos) return false;
	p += needle.size();
	size_t e = tag.find('"', p);
	if (e == std::string::npos) return false;
	std::string s = tag.substr(p, e - p);
	try {
		size_t idx = 0;
		float v = std::stof(s, &idx);
		if (idx == 0) return false;
		value = v;
		return std::isfinite(value);
	} catch (...) {
		return false;
	}
}


struct AgrResult {
	bool ok = false;
	std::string name;
	float offsets[kGrooveSteps]{};
	std::string error;
};

static AgrResult parseAgr(const std::string& xml) {
	AgrResult r;
	// Confirm it looks like a groove/Ableton doc
	if (xml.find("<Groove") == std::string::npos && xml.find("<Ableton") == std::string::npos) {
		r.error = "Not an Ableton groove file.";
		return r;
	}
	// Read TimingAmount (0-100). Also accept <TimingAmount Value="..."> or attribute.
	float timingAmount = 100.f;
	{
		// Try <TimingAmount Value="100" ... /> or <TimingAmount> <Manual Value="100"/>
		size_t p = xml.find("<TimingAmount");
		if (p != std::string::npos) {
			size_t end = xml.find('>', p);
			if (end != std::string::npos) {
				std::string tag = xml.substr(p, end - p + 1);
				float v = 100.f;
				if (parseFloatAttr(tag, "Value", v)) timingAmount = v;
				else {
					// look for <Manual Value="..."> nearby
					size_t w = xml.find("<Manual", end);
					size_t lim = xml.find("</TimingAmount>", end);
					if (lim == std::string::npos) lim = end + 400;
					if (w != std::string::npos && w < lim) {
						size_t we = xml.find('>', w);
						if (we != std::string::npos) {
							std::string mtag = xml.substr(w, we - w + 1);
							if (parseFloatAttr(mtag, "Value", v)) timingAmount = v;
						}
					}
				}
			}
		}
	}
	timingAmount = clampf(timingAmount, 0.f, 100.f) / 100.f;

	// Collect MidiNoteEvent times (beats relative to clip start)
	struct NoteEv { float time = 0.f; };
	std::vector<NoteEv> notes;
	size_t pos = 0;
	while (true) {
		size_t p = xml.find("<MidiNoteEvent", pos);
		if (p == std::string::npos) break;
		size_t end = xml.find("/>", p);
		size_t end2 = xml.find(">", p);
		size_t e = (end != std::string::npos && (end2 == std::string::npos || end <= end2)) ? end + 2 : (end2 != std::string::npos ? end2 + 1 : std::string::npos);
		if (e == std::string::npos) break;
		std::string tag = xml.substr(p, e - p);
		float t = 0.f;
		if (parseFloatAttr(tag, "Time", t) && std::isfinite(t) && t >= 0.f) {
			NoteEv ev; ev.time = t; notes.push_back(ev);
		}
		pos = e;
		if (notes.size() > 4096) break;
	}

	if (notes.empty()) {
		// Try KeyTrack/NoteEvents alternative format with TimeOffset
		pos = 0;
		while (true) {
			size_t p = xml.find("TimeOffset=\"", pos);
			if (p == std::string::npos) break;
			// backtrack to tag start
			size_t ts = xml.rfind('<', p);
			size_t te = xml.find('>', p);
			if (ts != std::string::npos && te != std::string::npos) {
				std::string tag = xml.substr(ts, te - ts + 1);
				float t = 0.f;
				if (parseFloatAttr(tag, "TimeOffset", t) && std::isfinite(t)) {
					NoteEv ev; ev.time = t; notes.push_back(ev);
				}
			}
			pos = p + 12;
			if (notes.size() > 4096) break;
		}
	}

	if (notes.empty()) {
		r.error = "No groove note events found.";
		return r;
	}

	// Determine grid step in beats. Default 1/16 note = 0.25 beats.
	// If events look like they sit on 1/8 grid, adapt. Heuristic: median positive interval.
	std::vector<float> times;
	times.reserve(notes.size());
	for (auto& n : notes) times.push_back(n.time);
	std::sort(times.begin(), times.end());
	float grid = 0.25f; // 16th note in beats
	{
		std::vector<float> gaps;
		for (size_t i = 1; i < times.size(); i++) {
			float g = times[i] - times[i - 1];
			if (g > 0.01f && g < 2.0f) gaps.push_back(g);
		}
		if (!gaps.empty()) {
			std::sort(gaps.begin(), gaps.end());
			float med = gaps[gaps.size() / 2];
			// snap to nearest common grid
			float candidates[] = {0.125f, 0.25f, 1.f/3.f, 0.5f, 1.0f};
			float best = 0.25f; float bestD = 999.f;
			for (float c : candidates) { float d = std::fabs(med - c); if (d < bestD) { bestD = d; best = c; } }
			if (bestD < 0.08f) grid = best;
		}
	}

	// Build 16-entry offset table (fractions of a step).
	// For each note: ideal = round(time/grid)*grid; offsetBeats = time - ideal;
	// stepIndex = round(time/grid) mod 16; offsetFrac = clamp(offsetBeats / grid, -0.5, 0.5)
	float accum[kGrooveSteps] = {};
	int counts[kGrooveSteps] = {};
	for (auto& n : notes) {
		float idealIndex = std::round(n.time / grid);
		float ideal = idealIndex * grid;
		float offsetBeats = n.time - ideal;
		int idx = ((int)idealIndex % kGrooveSteps + kGrooveSteps) % kGrooveSteps;
		float frac = clampf(offsetBeats / grid, -0.5f, 0.5f);
		accum[idx] += frac;
		counts[idx] += 1;
	}
	for (int i = 0; i < kGrooveSteps; i++) {
		float v = (counts[i] > 0) ? (accum[i] / (float)counts[i]) : 0.f;
		// apply timing amount, keep only positive delays (late). Negative -> 0.
		v = v * timingAmount;
		if (v < 0.f) v = 0.f;
		if (v > 0.5f) v = 0.5f;
		r.offsets[i] = v;
	}

	// Name: try Groove Name or clip name, fallback to filename handled by caller
	{
		size_t p = xml.find("<Name");
		if (p != std::string::npos) {
			// <Name><EffectiveName Value="..." or <UserName Value="
			size_t lim = xml.find("</Name>", p);
			if (lim == std::string::npos) lim = p + 800;
			size_t v = xml.find("Value=\"", p);
			if (v != std::string::npos && v < lim) {
				size_t ve = v + 7;
				size_t vend = xml.find('"', ve);
				if (vend != std::string::npos) {
					std::string nm = xml.substr(ve, vend - ve);
					if (!nm.empty()) r.name = nm;
				}
			}
		}
	}
	r.ok = true;
	return r;
}

static std::string basenameNoExt(const std::string& path) {
	size_t s = path.find_last_of("/\\");
	std::string f = (s == std::string::npos) ? path : path.substr(s + 1);
	size_t d = f.find_last_of('.');
	if (d != std::string::npos) f = f.substr(0, d);
	return f.empty() ? std::string("Loaded Groove") : f;
}

} // namespace

struct GrooveTime;
struct BpmParamQuantity : ParamQuantity {
	float getDisplayValue() override;
};

struct GrooveTime : Module {
	std::recursive_mutex dataMutex;
	enum ParamId {
		RUN_BUTTON_PARAM,
		RESET_BUTTON_PARAM,
		BPM_KNOB_PARAM,
		SWING_KNOB_PARAM,
		RATE_1_PARAM,
		RATE_2_PARAM,
		RATE_3_PARAM,
		GROOVE_AMOUNT_1_PARAM,
		GROOVE_AMOUNT_2_PARAM,
		GROOVE_AMOUNT_3_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT,
		RUN_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		CLOCK1_OUTPUT,
		CLOCK2_OUTPUT,
		CLOCK3_OUTPUT,
		RUN_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	bool running = true;
	int grooveType = 0; // 0..25 built-in, 26 = custom loaded
	bool customLoaded = false;
	std::string customName;
	float customOffsets[kGrooveSteps]{};

	// Runtime
	dsp::SchmittTrigger runButtonTrigger;
	dsp::SchmittTrigger runInputTrigger;
	dsp::SchmittTrigger resetButtonTrigger;
	dsp::SchmittTrigger clockInputTrigger;

	OutputEngine outs[kOutputs];

	// Clock-in measurement
	float clockInInterval = 0.f;
	float clockInTimer = 0.f;
	bool clockInHasInterval = false;
	bool clockInIntervalArmed = false;

	// Status for menu (last load error/info) - not persisted
	std::string lastGrooveStatus;

	GrooveTime() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);

		configButton(RUN_BUTTON_PARAM, "Run");
		configButton(RESET_BUTTON_PARAM, "Reset");

		auto* bpm = configParam<BpmParamQuantity>(BPM_KNOB_PARAM, kMinBpm, kMaxBpm, kDefaultBpm, "BPM", " BPM");
		bpm->snapEnabled = true;

		configParam(SWING_KNOB_PARAM, 0.f, 100.f, 0.f, "Swing", "%");

		configSwitch(RATE_1_PARAM, 0.f, (float)(RATE_COUNT - 1), (float)RATE_16TH, "Clock 1 Rate", {
			rateLabels[0], rateLabels[1], rateLabels[2], rateLabels[3], rateLabels[4], rateLabels[5]
		});
		configSwitch(RATE_2_PARAM, 0.f, (float)(RATE_COUNT - 1), (float)RATE_16TH, "Clock 2 Rate", {
			rateLabels[0], rateLabels[1], rateLabels[2], rateLabels[3], rateLabels[4], rateLabels[5]
		});
		configSwitch(RATE_3_PARAM, 0.f, (float)(RATE_COUNT - 1), (float)RATE_16TH, "Clock 3 Rate", {
			rateLabels[0], rateLabels[1], rateLabels[2], rateLabels[3], rateLabels[4], rateLabels[5]
		});

		configParam(GROOVE_AMOUNT_1_PARAM, 0.f, 100.f, 100.f, "Clock 1 Groove Amount", "%");
		configParam(GROOVE_AMOUNT_2_PARAM, 0.f, 100.f, 100.f, "Clock 2 Groove Amount", "%");
		configParam(GROOVE_AMOUNT_3_PARAM, 0.f, 100.f, 100.f, "Clock 3 Groove Amount", "%");

		configInput(CLOCK_INPUT, "Clock Input");
		configInput(RUN_INPUT, "Run Input");

		configOutput(CLOCK1_OUTPUT, "Clock 1 Output");
		configOutput(CLOCK2_OUTPUT, "Clock 2 Output");
		configOutput(CLOCK3_OUTPUT, "Clock 3 Output");
		configOutput(RUN_OUTPUT, "Run Output");

		resetEngines();
	}

	void resetEngines() {
		for (int i = 0; i < kOutputs; i++) outs[i].reset();
		clockInInterval = 0.f;
		clockInTimer = 0.f;
		clockInHasInterval = false;
		clockInIntervalArmed = false;
		clockInputTrigger.reset();
		runInputTrigger.reset();
		runButtonTrigger.reset();
		resetButtonTrigger.reset();
	}

	int rateParamId(int index) const {
		if (index == 0) return RATE_1_PARAM;
		if (index == 1) return RATE_2_PARAM;
		return RATE_3_PARAM;
	}
	int amountParamId(int index) const {
		if (index == 0) return GROOVE_AMOUNT_1_PARAM;
		if (index == 1) return GROOVE_AMOUNT_2_PARAM;
		return GROOVE_AMOUNT_3_PARAM;
	}
	int clockOutputId(int index) const {
		if (index == 0) return CLOCK1_OUTPUT;
		if (index == 1) return CLOCK2_OUTPUT;
		return CLOCK3_OUTPUT;
	}

	const float* currentGrooveTable() const {
		if (grooveType == (int)kGrooves.size() && customLoaded) {
			return customOffsets;
		}
		int idx = grooveType;
		if (idx < 0 || idx >= (int)kGrooves.size()) idx = 0;
		return kGrooves[idx].offsets;
	}

	std::string currentGrooveName() const {
		if (grooveType == (int)kGrooves.size() && customLoaded) {
			return customName.empty() ? std::string("Loaded .agr Groove") : customName;
		}
		int idx = grooveType;
		if (idx < 0 || idx >= (int)kGrooves.size()) idx = 0;
		return kGrooves[idx].name;
	}

	float effectiveBpmDisplay() {
		return effectiveBpm();
	}

	float effectiveBpm() {
		float knob = safeParam(params[BPM_KNOB_PARAM].getValue(), kDefaultBpm, kMinBpm, kMaxBpm);
		if (inputs[CLOCK_INPUT].isConnected() && clockInHasInterval && clockInInterval > 0.0001f) {
			float measured = 60.f / clockInInterval;
			if (gtIsFinite(measured)) return clampf(measured, kMinBpm, kMaxBpm);
		}
		return knob;
	}

	void onReset() override {
		Module::onReset();
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		running = true;
		grooveType = 0;
		customLoaded = false;
		customName.clear();
		for (int i = 0; i < kGrooveSteps; i++) customOffsets[i] = 0.f;
		lastGrooveStatus.clear();
		resetEngines();
	}

	void onSampleRateChange() override {
		// keep runtime stable; reset pending to avoid long stale delays
		for (int i = 0; i < kOutputs; i++) {
			for (auto& p : outs[i].queue) p.active = false;
			outs[i].pulse.reset();
		}
	}

	json_t* dataToJson() override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "running", json_boolean(running));
		json_object_set_new(rootJ, "grooveType", json_integer(grooveType));
		if (customLoaded) {
			json_t* cg = json_object();
			json_object_set_new(cg, "name", json_string(customName.c_str()));
			json_t* arr = json_array();
			for (int i = 0; i < kGrooveSteps; i++) {
				json_array_append_new(arr, json_real(customOffsets[i]));
			}
			json_object_set_new(cg, "offsets", arr);
			json_object_set_new(rootJ, "customGroove", cg);
		}
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		Module::dataFromJson(rootJ);
		// Defaults
		running = true;
		grooveType = 0;
		customLoaded = false;
		customName.clear();
		for (int i = 0; i < kGrooveSteps; i++) customOffsets[i] = 0.f;

		if (!rootJ) {
			resetEngines();
			lastGrooveStatus.clear();
			return;
		}

		json_t* rj = json_object_get(rootJ, "running");
		if (rj && json_is_boolean(rj)) running = json_boolean_value(rj);

		json_t* gj = json_object_get(rootJ, "grooveType");
		if (gj && json_is_number(gj)) grooveType = (int)json_integer_value(gj);

		json_t* cj = json_object_get(rootJ, "customGroove");
		if (cj && json_is_object(cj)) {
			json_t* nj = json_object_get(cj, "name");
			if (nj && json_is_string(nj)) customName = json_string_value(nj);
			json_t* oj = json_object_get(cj, "offsets");
			if (oj && json_is_array(oj)) {
				size_t n = std::min((size_t)kGrooveSteps, json_array_size(oj));
				bool any = false;
				for (size_t i = 0; i < n; i++) {
					json_t* v = json_array_get(oj, i);
					if (v && json_is_number(v)) {
						float f = (float)json_number_value(v);
						if (!std::isfinite(f)) f = 0.f;
						f = clampf(f, 0.f, 0.5f);
						customOffsets[i] = f;
						any = any || (f != 0.f);
					}
				}
				customLoaded = (n > 0) || !customName.empty();
				(void)any;
			}
		}

		// Sanitise grooveType
		int maxType = (int)kGrooves.size() - 1;
		if (customLoaded) maxType = (int)kGrooves.size(); // allow custom index
		if (grooveType < 0 || grooveType > maxType) grooveType = 0;
		if (grooveType == (int)kGrooves.size() && !customLoaded) grooveType = 0;

		// Runtime reset on load
		resetEngines();
		lastGrooveStatus.clear();
	}

	void toggleRun() {
		running = !running;
		// When starting, keep phases so it resumes; when stopping, outputs go low naturally.
		// If starting from stopped, schedule an immediate step? No: keep phase.
	}

	void doReset() {
		resetEngines();
		// On reset, if running, we want the next step to fire promptly.
		for (int i = 0; i < kOutputs; i++) {
			outs[i].phase = 1.f; // force fire on next process
			outs[i].stepIndex = 0;
		}
	}

	void process(const ProcessArgs& args) override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		float dt = args.sampleTime;
		if (!(dt > 0.f) || !std::isfinite(dt)) return;

		// Run button / run input
		if (runButtonTrigger.process(safeParam(params[RUN_BUTTON_PARAM].getValue(), 0.f, 0.f, 10.f))) {
			toggleRun();
		}
		float runInV = inputs[RUN_INPUT].isConnected() ? inputs[RUN_INPUT].getVoltage() : 0.f;
		if (!std::isfinite(runInV)) runInV = 0.f;
		if (runInputTrigger.process(runInV)) {
			toggleRun();
		}

		// Reset button
		if (resetButtonTrigger.process(safeParam(params[RESET_BUTTON_PARAM].getValue(), 0.f, 0.f, 10.f))) {
			doReset();
		}

		// Clock input measurement
		bool clockConnected = inputs[CLOCK_INPUT].isConnected();
		if (clockConnected) {
			float cv = inputs[CLOCK_INPUT].getVoltage();
			if (!std::isfinite(cv)) cv = 0.f;
			// count time since last edge
			clockInTimer += dt;
			if (clockInTimer > 10.f) { // stale
				clockInTimer = 10.f;
				clockInHasInterval = false;
			}
			if (clockInputTrigger.process(cv)) {
				if (clockInIntervalArmed && clockInTimer > 0.001f && clockInTimer < 10.f) {
					clockInInterval = clockInTimer;
					clockInHasInterval = true;
				}
				clockInIntervalArmed = true;
				clockInTimer = 0.f;
			}
		} else {
			clockInHasInterval = false;
			clockInIntervalArmed = false;
			clockInTimer = 0.f;
			clockInputTrigger.reset();
		}

		float bpm = effectiveBpm();
		bpm = clampf(bpm, kMinBpm, kMaxBpm);
		float swing = safeParam(params[SWING_KNOB_PARAM].getValue(), 0.f, 0.f, 100.f) / 100.f;
		const float* table = currentGrooveTable();

		// Process outputs
		for (int i = 0; i < kOutputs; i++) {
			// advance delay queue timers regardless? only when running we produce pulses; but queued pulses should still fire if they were scheduled
			// Actually if we stopped, we should not fire pending clock pulses.
			int rateIdx = (int)std::round(safeParam(params[rateParamId(i)].getValue(), 0.f, 0.f, (float)(RATE_COUNT - 1)));
			rateIdx = rack::clamp((int)rateIdx, 0, RATE_COUNT - 1);
			float ppq = ratePpq[rateIdx];
			float stepInterval = (60.f / bpm) / ppq; // seconds per step
			if (!(stepInterval > 0.0001f) || !std::isfinite(stepInterval)) stepInterval = 0.125f;

			float amount = safeParam(params[amountParamId(i)].getValue(), 100.f, 0.f, 100.f) / 100.f;

			if (running) {
				// advance phase
				outs[i].phase += dt / stepInterval;
				// fire steps as needed (catch up, but cap iterations)
				int guard = 0;
				while (outs[i].phase >= 1.f && guard < 8) {
					outs[i].phase -= 1.f;
					// schedule this step
					int si = outs[i].stepIndex % kGrooveSteps;
					if (si < 0) si += kGrooveSteps;
					float offset = table[si];
					if (!std::isfinite(offset)) offset = 0.f;
					offset = clampf(offset, 0.f, 0.5f);
					float delay = offset * swing * amount * stepInterval;
					if (!std::isfinite(delay) || delay < 0.f) delay = 0.f;
					// don't delay beyond a step
					float maxDelay = stepInterval * 0.95f;
					if (delay > maxDelay) delay = maxDelay;
					outs[i].schedule(delay);
					outs[i].stepIndex = (outs[i].stepIndex + 1) % (kGrooveSteps * 1024); // keep bounded
					guard++;
				}
				if (guard >= 8) {
					// runaway catch-up; reset phase
					outs[i].phase = 0.f;
				}
				outs[i].process(dt);
			} else {
				// stopped: clear pending pulses and keep outputs low
				for (auto& p : outs[i].queue) p.active = false;
				// do not advance phase; do not reset pulse generator except let it finish? better reset
				outs[i].pulse.reset();
			}

			bool pulseHigh = running && outs[i].pulse.process(dt);
			float outV = pulseHigh ? kPulseVolts : 0.f;
			outputs[clockOutputId(i)].setVoltage(clampf(outV, -10.f, 10.f));
		}

		// Run output
		float runV = running ? 10.f : 0.f;
		outputs[RUN_OUTPUT].setVoltage(runV);
	}

	void loadAgrFileDialog() {
		std::string dir;
		std::string filename;
		osdialog_filters* filters = osdialog_filters_parse("Ableton Groove:agr");
		char* pathC = osdialog_file(OSDIALOG_OPEN, dir.empty() ? NULL : dir.c_str(), filename.empty() ? NULL : filename.c_str(), filters);
		osdialog_filters_free(filters);
		if (!pathC) return;
		std::string path = pathC;
		std::free(pathC);
		loadAgrFromPath(path);
	}

	void loadAgrFromPath(const std::string& path) {
		bool okRead = false;
		std::string bytes = readFileBytes(path, okRead);
		if (!okRead) {
			std::lock_guard<std::recursive_mutex> lock(dataMutex);
			lastGrooveStatus = "Could not read groove file.";
			return;
		}
		std::string xml;
		if (!gzipDecompress(bytes, xml)) {
			std::lock_guard<std::recursive_mutex> lock(dataMutex);
			lastGrooveStatus = "Could not decompress groove file.";
			return;
		}
		AgrResult r = parseAgr(xml);
		if (!r.ok) {
			std::lock_guard<std::recursive_mutex> lock(dataMutex);
			lastGrooveStatus = r.error.empty() ? "Could not parse groove file." : r.error;
			return;
		}
		// Apply
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		for (int i = 0; i < kGrooveSteps; i++) customOffsets[i] = clampf(r.offsets[i], 0.f, 0.5f);
		customName = r.name.empty() ? basenameNoExt(path) : r.name;
		customLoaded = true;
		grooveType = (int)kGrooves.size(); // select loaded groove
		lastGrooveStatus = std::string("Loaded groove: ") + customName;
	}

	void clearCustomGroove() {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		customLoaded = false;
		customName.clear();
		for (int i = 0; i < kGrooveSteps; i++) customOffsets[i] = 0.f;
		if (grooveType == (int)kGrooves.size()) grooveType = 0;
		lastGrooveStatus = "Loaded groove cleared.";
	}
};

inline float BpmParamQuantity::getDisplayValue() {
	GrooveTime* m = dynamic_cast<GrooveTime*>(module);
	if (m) return m->effectiveBpmDisplay();
	return ParamQuantity::getDisplayValue();
}

struct GrooveTimeWidget : ModuleWidget {
	GrooveTimeWidget(GrooveTime* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/GrooveTime.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Creation order follows panel spec (y, then x).
		// y=30: Run button x45; Reset button x135.
		addParam(createParamCentered<VCVButton>(Vec(45.f, 30.f), module, GrooveTime::RUN_BUTTON_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(135.f, 30.f), module, GrooveTime::RESET_BUTTON_PARAM));

		// y=70: BPM x45; Swing x135.
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 70.f), module, GrooveTime::BPM_KNOB_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(135.f, 70.f), module, GrooveTime::SWING_KNOB_PARAM));

		// y=110: Rate 1 x30; Rate 2 x90; Rate 3 x150.
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(30.f, 110.f), module, GrooveTime::RATE_1_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(90.f, 110.f), module, GrooveTime::RATE_2_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(150.f, 110.f), module, GrooveTime::RATE_3_PARAM));

		// y=150: Groove Amount 1 x30; 2 x90; 3 x150.
		addParam(createParamCentered<RoundBlackKnob>(Vec(30.f, 150.f), module, GrooveTime::GROOVE_AMOUNT_1_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(90.f, 150.f), module, GrooveTime::GROOVE_AMOUNT_2_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(150.f, 150.f), module, GrooveTime::GROOVE_AMOUNT_3_PARAM));

		// y=190: Clock In x45; Run In x135.
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 190.f), module, GrooveTime::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(135.f, 190.f), module, GrooveTime::RUN_INPUT));

		// y=230: Clock Out 1 x30; 2 x90; 3 x150.
		addOutput(createOutputCentered<PJ301MPort>(Vec(30.f, 230.f), module, GrooveTime::CLOCK1_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(90.f, 230.f), module, GrooveTime::CLOCK2_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(150.f, 230.f), module, GrooveTime::CLOCK3_OUTPUT));

		// y=270: Run Out x90.
		addOutput(createOutputCentered<PJ301MPort>(Vec(90.f, 270.f), module, GrooveTime::RUN_OUTPUT));
	}

		void onSelectKey(const SelectKeyEvent& e) override {
		if (warriorIsModuleMenuKey(e.key, e.mods, e.action)) {
			createContextMenu();
			e.consume(this);
			return;
		}
		ModuleWidget::onSelectKey(e);
	}
	void onHoverKey(const HoverKeyEvent& e) override {
		if (warriorIsModuleMenuKey(e.key, e.mods, e.action)) {
			createContextMenu();
			e.consume(this);
			return;
		}
		ModuleWidget::onHoverKey(e);
	}

void appendContextMenu(Menu* menu) override {
	try {
		GrooveTime* module = dynamic_cast<GrooveTime*>(this->module);
		if (!module) return;

		menu->addChild(new MenuSeparator());
		menu->addChild(createMenuLabel("Groove"));

		// Groove type submenu
		struct GrooveItem : MenuItem {
			GrooveTime* module = nullptr;
			int index = 0;
			void onAction(const event::Action& e) override {
				if (!module) return;
				std::lock_guard<std::recursive_mutex> lock(module->dataMutex);
				int maxType = (int)kGrooves.size() - 1;
				if (module->customLoaded) maxType = (int)kGrooves.size();
				if (index < 0 || index > maxType) return;
				module->grooveType = index;
			}
			void step() override {
				if (module) {
					std::lock_guard<std::recursive_mutex> lock(module->dataMutex);
					rightText = (module->grooveType == index) ? "✔" : "";
				} else {
					rightText = "";
				}
				MenuItem::step();
			}
		};

		struct GrooveMenu : MenuItem {
			GrooveTime* module = nullptr;
			Menu* createChildMenu() override {
				Menu* sub = new Menu;
				for (int i = 0; i < (int)kGrooves.size(); i++) {
					GrooveItem* it = createMenuItem<GrooveItem>(kGrooves[i].name);
					it->module = module;
					it->index = i;
					sub->addChild(it);
				}
				if (module) {
					std::lock_guard<std::recursive_mutex> lock(module->dataMutex);
					if (module->customLoaded) {
						sub->addChild(new MenuSeparator());
						GrooveItem* it = createMenuItem<GrooveItem>(module->customName.empty() ? "Loaded .agr Groove" : module->customName);
						it->module = module;
						it->index = (int)kGrooves.size();
						sub->addChild(it);
					}
				}
				return sub;
			}
		};

		GrooveMenu* gm = createMenuItem<GrooveMenu>("Groove Type");
		gm->module = module;
		{
			std::lock_guard<std::recursive_mutex> lock(module->dataMutex);
			gm->rightText = module->currentGrooveName() + "  ▸";
		}
		menu->addChild(gm);

		menu->addChild(createMenuItem("Load Ableton Groove (.agr)...", "", [=]() {
			module->loadAgrFileDialog();
		}));

		struct ClearItem : MenuItem {
			GrooveTime* module = nullptr;
			void onAction(const event::Action& e) override {
				if (module) module->clearCustomGroove();
			}
			void step() override {
				if (module) {
					std::lock_guard<std::recursive_mutex> lock(module->dataMutex);
					disabled = !module->customLoaded;
				} else {
					disabled = true;
				}
				MenuItem::step();
			}
		};
		ClearItem* clear = createMenuItem<ClearItem>("Clear Loaded Groove");
		clear->module = module;
		menu->addChild(clear);

		{
			std::lock_guard<std::recursive_mutex> lock(module->dataMutex);
			if (!module->lastGrooveStatus.empty()) {
				menu->addChild(new MenuSeparator());
				menu->addChild(createMenuLabel(module->lastGrooveStatus));
			}
		}
		} catch (...) {
		// Never throw into Rack menu building (RackAccess catches exceptions).
	}
}
};

Model* modelGrooveTime = createModel<GrooveTime, GrooveTimeWidget>("GrooveTime");
