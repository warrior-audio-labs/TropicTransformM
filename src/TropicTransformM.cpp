#include "plugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <random>
#include <string>
#include <vector>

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


// Tropic Transform M (Warrior Audio Labs): real-time melody /
// bass pitch-and-gate stream processor. Eight mono parts, each
// transforming its incoming stream live (Transpose, Quantise
// incl. Colundi, Invert, Octave Fold, Random Walk, Turing,
// Density) with generative variation, Retrigger/Follow gate
// handling for ADSR coherence, a bar-counted transform
// timeline, optional Timeline Sync and Transform Probability.
// No pattern storage, no clock input: incoming gates are the
// steps. Scale tables reused from this suite's Quant8 engine.

static float ttmSan(float v) { return std::isfinite(v) ? v : 0.f; }
static float ttmClamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static int ttmClampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float ttmClampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static bool ttmParseFloat(const std::string& s, float* out) {
	const char* c = s.c_str();
	while (*c && !((*c >= '0' && *c <= '9') || *c == '-' || *c == '+')) c++;
	if (!*c) return false;
	char* end = nullptr;
	float v = std::strtof(c, &end);
	if (end == c || !std::isfinite(v)) return false;
	*out = v;
	return true;
}
static std::string ttmNoteName(int midi) {
	static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	int m = ttmClampi(midi, 0, 127);
	return string::f("%s%d", names[m % 12], m / 12 - 1);
}
static const char* const TTM_TRANSFORM_NAMES[8] = {
	"Off", "Transpose", "Quantise", "Invert", "Octave Fold", "Random Walk", "Turing", "Density"};
static const char* const TTM_EXPIRY_NAMES[6] = {
	"Stay", "Next", "Random", "Cycle", "Bypass", "Specific"};
static const char* const TTM_ROOT_NAMES[12] = {
	"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// --- Scale engine reused from Quant8 (same suite) ---
struct MScaleData {
	std::string name;
	std::vector<float> degrees;
	float period = 1200.f;
};
static float mCentsOfRatio(float num, float den) { return 1200.f * std::log2(num / den); }
static void buildMScale(int idx, MScaleData& out) {
	out = MScaleData();
	auto deg = [&](std::initializer_list<float> cents) {
		out.degrees.clear();
		out.degrees.push_back(0.f);
		for (float c : cents) out.degrees.push_back(c);
		out.period = out.degrees.back();
	};
	auto degRatio = [&](std::initializer_list<float> ratios) {
		out.degrees.clear();
		out.degrees.push_back(0.f);
		for (float r : ratios) out.degrees.push_back(mCentsOfRatio(r, 1.f));
		out.period = out.degrees.back();
	};
	auto edo = [&](int n) {
		out.degrees.clear();
		out.degrees.push_back(0.f);
		for (int i = 1; i <= n; i++) out.degrees.push_back(1200.f * (float) i / (float) n);
		out.period = 1200.f;
	};
	switch (ttmClampi(idx, 0, 26)) {
		case 0: out.name = "Chromatic"; edo(12); break;
		case 1: out.name = "Major"; deg({200.f, 400.f, 500.f, 700.f, 900.f, 1100.f, 1200.f}); break;
		case 2: out.name = "Natural Minor"; deg({200.f, 300.f, 500.f, 700.f, 800.f, 1000.f, 1200.f}); break;
		case 3: out.name = "Harmonic Minor"; deg({200.f, 300.f, 500.f, 700.f, 800.f, 1100.f, 1200.f}); break;
		case 4: out.name = "Melodic Minor"; deg({200.f, 300.f, 500.f, 700.f, 900.f, 1100.f, 1200.f}); break;
		case 5: out.name = "Dorian"; deg({200.f, 300.f, 500.f, 700.f, 900.f, 1000.f, 1200.f}); break;
		case 6: out.name = "Mixolydian"; deg({200.f, 400.f, 500.f, 700.f, 900.f, 1000.f, 1200.f}); break;
		case 7: out.name = "Major Pentatonic"; deg({200.f, 400.f, 700.f, 900.f, 1200.f}); break;
		case 8: out.name = "Minor Pentatonic"; deg({300.f, 500.f, 700.f, 1000.f, 1200.f}); break;
		case 9: out.name = "Whole Tone"; deg({200.f, 400.f, 600.f, 800.f, 1000.f, 1200.f}); break;
		case 10: out.name = "Blues"; deg({300.f, 500.f, 600.f, 700.f, 1000.f, 1200.f}); break;
		case 11: out.name = "Just Major"; degRatio({9.f / 8.f, 5.f / 4.f, 4.f / 3.f, 3.f / 2.f, 5.f / 3.f, 15.f / 8.f, 2.f}); break;
		case 12: out.name = "Pythagorean"; degRatio({9.f / 8.f, 81.f / 64.f, 4.f / 3.f, 3.f / 2.f, 27.f / 16.f, 243.f / 128.f, 2.f}); break;
		case 13: out.name = "Quarter-Comma Meantone"; deg({76.049f, 193.157f, 310.265f, 386.314f, 503.422f, 579.471f, 696.578f, 772.627f, 889.735f, 1006.843f, 1082.892f, 1200.f}); break;
		case 14: out.name = "Hijaz"; deg({100.f, 400.f, 500.f, 700.f, 800.f, 1000.f, 1200.f}); break;
		case 15: out.name = "Rast"; deg({200.f, 350.f, 500.f, 700.f, 900.f, 1050.f, 1200.f}); break;
		case 16: out.name = "Bayati"; deg({150.f, 350.f, 500.f, 700.f, 900.f, 1050.f, 1200.f}); break;
		case 17: out.name = "Persian"; deg({100.f, 400.f, 500.f, 700.f, 800.f, 1100.f, 1200.f}); break;
		case 18: out.name = "Hirajoshi"; deg({200.f, 300.f, 700.f, 800.f, 1200.f}); break;
		case 19: out.name = "Insen"; deg({100.f, 500.f, 700.f, 800.f, 1200.f}); break;
		case 20: out.name = "Pelog"; deg({165.f, 270.f, 520.f, 670.f, 950.f, 1150.f, 1200.f}); break;
		case 21: out.name = "Slendro"; deg({240.f, 480.f, 720.f, 960.f, 1200.f}); break;
		case 22: out.name = "19-EDO"; edo(19); break;
		case 23: out.name = "24-EDO"; edo(24); break;
		case 24: out.name = "31-EDO"; edo(31); break;
		case 25: {
			out.name = "Bohlen-Pierce";
			out.degrees.clear();
			out.degrees.push_back(0.f);
			for (int i = 1; i <= 13; i++) out.degrees.push_back(1902.f * (float) i / 13.f);
			out.period = 1902.f;
			break;
		}
		default: { // 26 Colundi (Quant8 absolute table, cents from 10.8 Hz)
			out.name = "Colundi";
			const float vals[37] = {
				1933.72165f, 1975.19032f, 2818.08037f, 3043.26348f, 3053.18462f, 3235.58833f,
				3322.40934f, 3530.49603f, 3825.15240f, 3937.54333f, 4018.08037f, 4520.05553f,
				4530.03723f, 4792.57023f, 5141.00234f, 5227.73258f, 5533.72165f, 5714.15694f,
				5981.87173f, 6235.67666f, 6270.30249f, 6287.35912f, 6295.82483f, 6308.44628f,
				6320.97637f, 6325.13300f, 6340.92007f, 6418.08037f, 6449.27462f, 6733.72165f,
				7039.49833f, 7064.05526f, 7184.40092f, 7562.10026f, 7618.08037f, 7927.15150f,
				12141.34485f
			};
			out.degrees.clear();
			out.degrees.push_back(0.f);
			for (float v : vals) out.degrees.push_back(v);
			out.period = vals[36];
			break;
		}
	}
}
static float quantizeRepeatingMCents(float inputCents, const MScaleData& sc, int direction) {
	float period = sc.period;
	if (!(period > 0.f)) period = 1200.f;
	float rel = std::fmod(inputCents, period);
	if (rel < 0.f) rel += period;
	float base = inputCents - rel;
	float firstDeg = 0.f, lastDeg = 0.f;
	bool anyDeg = false;
	for (float d : sc.degrees) {
		if (d < period - 1e-4f) {
			if (!anyDeg) firstDeg = d;
			lastDeg = d;
			anyDeg = true;
		}
	}
	if (!anyDeg) { firstDeg = 0.f; lastDeg = 0.f; }
	float chosen;
	if (direction == 1) {
		chosen = period;
		for (float d : sc.degrees) {
			if (d >= period - 1e-4f) continue;
			if (d >= rel - 1e-6f) { chosen = d; break; }
		}
		if (chosen >= period) { base += period; chosen = 0.f; }
	} else if (direction == 2) {
		chosen = lastDeg;
		bool found = false;
		for (float d : sc.degrees) {
			if (d >= period - 1e-4f) continue;
			if (d <= rel + 1e-6f) { chosen = d; found = true; }
		}
		if (!found) { base -= period; chosen = lastDeg; }
	} else {
		float bestDist = 1e30f;
		chosen = firstDeg;
		for (int periodShift = -1; periodShift <= 1; periodShift++) {
			for (float d : sc.degrees) {
				if (d >= period - 1e-4f) continue;
				float cand = d + (float) periodShift * period;
				float dist = std::fabs(rel - cand);
				if (dist < bestDist - 1e-9f || (dist <= bestDist + 1e-9f && cand > chosen)) {
					bestDist = dist;
					chosen = cand;
				}
			}
		}
		return base + chosen;
	}
	return base + chosen;
}
static float quantizeAbsoluteMCents(float inputCentsFromRef, const MScaleData& sc, int refIdx, int direction) {
	if (sc.degrees.empty()) return inputCentsFromRef;
	refIdx = refIdx < 0 ? 0 : (refIdx >= (int) sc.degrees.size() ? (int) sc.degrees.size() - 1 : refIdx);
	float target = inputCentsFromRef + sc.degrees[(size_t) refIdx];
	float chosen;
	if (direction == 1) {
		chosen = sc.degrees.back();
		for (float d : sc.degrees) if (d >= target - 1e-6f) { chosen = d; break; }
	} else if (direction == 2) {
		chosen = sc.degrees.front();
		for (float d : sc.degrees) if (d <= target + 1e-6f) chosen = d;
	} else {
		chosen = sc.degrees[0];
		float bestDist = 1e30f;
		for (float d : sc.degrees) {
			float dist = std::fabs(target - d);
			if (dist < bestDist - 1e-9f || (dist <= bestDist + 1e-9f && d > chosen)) {
				bestDist = dist;
				chosen = d;
			}
		}
	}
	return chosen - sc.degrees[(size_t) refIdx];
}

enum PoolField {
	TTM_NONE = -1,
	TTM_TRANSPOSE, TTM_TRANSVAR, TTM_SCALEIDX, TTM_ROOTSEL, TTM_QVAR,
	TTM_ROOTMIDI, TTM_INVAR, TTM_CENTRE, TTM_RANGE, TTM_FOLDVAR,
	TTM_MAXSTEP, TTM_WRANGE, TTM_WINDOW, TTM_LOCKLEN, TTM_CHANGE,
	TTM_DENSITY, TTM_REPEATS, TTM_RTRANSP, TTM_DECAY,
	TTM_AMOUNT, TTM_ROLESEL, TTM_GATEMODE, TTM_GATELEN, TTM_GLIDE,
	TTM_DURBARS, TTM_EXPIRY, TTM_TARGET, TTM_TRANSSEL
};

struct TTMPoolKnobQuantity : ParamQuantity {
	int slot = 1;
	std::string getLabel() override;
	std::string getDisplayValueString() override;
};
struct TTMPoolSelectQuantity : ParamQuantity {
	int slot = 1;
	std::string getLabel() override;
	std::string getDisplayValueString() override;
	void setDisplayValueString(std::string s) override;
};
struct TTMPoolSwitchQuantity : ParamQuantity {
	std::string getLabel() override;
	std::string getDisplayValueString() override;
	void setDisplayValueString(std::string s) override;
};
struct TTMStatusQuantity : ParamQuantity {
	std::string getDisplayValueString() override;
	float getDisplayValue() override { return 0.f; }
	void setDisplayValue(float v) override { (void) v; }
};

struct TropicTransformM : Module {
	enum ParamId {
		BYPASS_SWITCH_PARAM, GLOBAL_AMOUNT_KNOB_PARAM, TRANSFORM_TRIGGER_PARAM,
		PROB_ENABLE_SWITCH_PARAM, SYNC_MODE_SELECTOR_PARAM, STATUS_PARAM,
		PART_SELECTOR_PARAM, SECTION_SELECTOR_PARAM,
		EDITOR_SELECT_1_PARAM, EDITOR_SELECT_2_PARAM, EDITOR_SELECT_3_PARAM,
		EDITOR_SWITCH_1_PARAM,
		EDITOR_KNOB_1_PARAM, EDITOR_KNOB_2_PARAM, EDITOR_KNOB_3_PARAM, EDITOR_KNOB_4_PARAM,
		EDITOR_KNOB_5_PARAM, EDITOR_KNOB_6_PARAM, EDITOR_KNOB_7_PARAM,
		MUTE_1_PARAM, MUTE_2_PARAM, MUTE_3_PARAM, MUTE_4_PARAM,
		MUTE_5_PARAM, MUTE_6_PARAM, MUTE_7_PARAM, MUTE_8_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		PART1_PITCH_INPUT, PART2_PITCH_INPUT, PART3_PITCH_INPUT, PART4_PITCH_INPUT,
		PART5_PITCH_INPUT, PART6_PITCH_INPUT, PART7_PITCH_INPUT, PART8_PITCH_INPUT,
		PART1_GATE_INPUT, PART2_GATE_INPUT, PART3_GATE_INPUT, PART4_GATE_INPUT,
		PART5_GATE_INPUT, PART6_GATE_INPUT, PART7_GATE_INPUT, PART8_GATE_INPUT,
		AMOUNT_CV_INPUT, TRIGGER_CV_INPUT, PROBABILITY_CV_INPUT, SYNC_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		PART1_PITCH_OUTPUT, PART2_PITCH_OUTPUT, PART3_PITCH_OUTPUT, PART4_PITCH_OUTPUT,
		PART5_PITCH_OUTPUT, PART6_PITCH_OUTPUT, PART7_PITCH_OUTPUT, PART8_PITCH_OUTPUT,
		PART1_GATE_OUTPUT, PART2_GATE_OUTPUT, PART3_GATE_OUTPUT, PART4_GATE_OUTPUT,
		PART5_GATE_OUTPUT, PART6_GATE_OUTPUT, PART7_GATE_OUTPUT, PART8_GATE_OUTPUT,
		SYNC_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { LIGHTS_LEN };

	struct PartSettings {
		int transform = 0;
		int transposeSemi = 0, transposeVar = 0;
		int quantScale = 0, quantRoot = 0, quantVar = 0;
		int invertRootMidi = 60, invertVar = 0;
		int foldCentreMidi = 60, foldRange = 24, foldVar = 0;
		int walkMaxStep = 2, walkRange = 12;
		int turingScale = 0, turingWindow = 7, turingLockLen = 8, turingChangePct = 0;
		int densityPct = 0, densityRepeats = 2, densityTranspose = 0, densityDecay = 70;
		int amount = 100;
		int gateMode = 1; // 0 Follow, 1 Retrigger
		int gateLengthPct = 100;
		int glideMs = 0;
		int role = 0; // 0 Unset 1 Bass 2 Lead
		int durationBars = 0;
		int onExpiry = 1;
		int targetTransform = 1;
	};
	PartSettings parts[8];

	struct RepEvt { bool active = false; uint64_t at = 0; float pitchVolts = 0.f; };
	struct PartState {
		bool prevGate = false;
		uint64_t lastOnsetAt = 0, gateStartAt = 0;
		float lastInterval = 0.f, lastGateDur = 0.f;
		float lastPitchVolts = 0.f;
		float glideVolts = 0.f, targetVolts = 0.f;
		int gatesThisBar = 0, barsElapsed = 0;
		uint64_t onsetCount = 0;
		uint32_t seed = 1;
		bool noteDropped = false;
		int retriggerRemain = 0;
		int gapRemain = 0;
		int pendingWidth = 0;
		bool pendingPulse = false;
		int followElapsed = 0;
		int followCutAt = -1;
		int extendRemain = 0;
		bool anchorSet = false;
		float anchorVolts = 0.f, walkVolts = 0.f;
		float turingVolts[16] = {};
		int turingIdx = 0, turingLockLenCur = 8;
		bool turingGen = false;
		int curTransposeVar = 0, curQVar = 0, curInvertShift = 0, curFoldShift = 0;
		RepEvt reps[8] = {};
	};
	PartState pstate[8];
	int curPart = 0, curSection = 0;
	int lastPart = -1, lastSection = -1;
	int poolIds[11];
	float lastPool[11] = {};
	std::recursive_mutex dataMutex;
	std::mt19937 rng{13579u};
	bool probLatchActive = true;
	bool prevTriggerBtn = false;
	int syncOutRemain = 0;
	uint64_t nowSamples = 0;
	float lastSr = 44100.f;
	dsp::SchmittTrigger triggerCvTrig, syncInTrig, probTrig;
	bool statusDirty = true;
	std::string statusText = "Part 1: Off, amount 100%";
	MScaleData cacheQuantScale, cacheTuringScale;
	int cacheQuantIdx = -1, cacheTuringIdx = -1;

	float paramVal(int id) { return ttmSan(params[id].getValue()); }
	int paramInt(int id) { return (int) std::round(paramVal(id)); }
	static int poolParamId(int kind, int slot) {
		if (kind == 1) return EDITOR_SELECT_1_PARAM + slot - 1;
		if (kind == 2) return EDITOR_SWITCH_1_PARAM;
		return EDITOR_KNOB_1_PARAM + slot - 1;
	}
	int rndInt(int lo, int hi) {
		if (hi <= lo) return lo;
		return lo + (int) std::uniform_int_distribution<int>(lo, hi)(rng);
	}
	float rnd01() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); }

	int poolField(int section, int transform, int kind, int slot) {
		if (section == 1) {
			if (kind == 1 && slot == 1) return TTM_ROLESEL;
			if (kind == 2) return TTM_GATEMODE;
			if (kind == 0 && slot == 1) return TTM_AMOUNT;
			if (kind == 0 && slot == 2) return TTM_GATELEN;
			if (kind == 0 && slot == 3) return TTM_GLIDE;
			return TTM_NONE;
		}
		if (section == 2) {
			if (kind == 1 && slot == 1) return TTM_EXPIRY;
			if (kind == 1 && slot == 2) return TTM_TARGET;
			if (kind == 0 && slot == 1) return TTM_DURBARS;
			return TTM_NONE;
		}
		if (kind == 1 && slot == 1) return TTM_TRANSSEL;
		switch (transform) {
			case 1:
				if (kind == 0 && slot == 1) return TTM_TRANSPOSE;
				if (kind == 0 && slot == 2) return TTM_TRANSVAR;
				break;
			case 2:
				if (kind == 1 && slot == 2) return TTM_SCALEIDX;
				if (kind == 1 && slot == 3) return TTM_ROOTSEL;
				if (kind == 0 && slot == 1) return TTM_QVAR;
				break;
			case 3:
				if (kind == 0 && slot == 1) return TTM_ROOTMIDI;
				if (kind == 0 && slot == 2) return TTM_INVAR;
				break;
			case 4:
				if (kind == 0 && slot == 1) return TTM_CENTRE;
				if (kind == 0 && slot == 2) return TTM_RANGE;
				if (kind == 0 && slot == 3) return TTM_FOLDVAR;
				break;
			case 5:
				if (kind == 0 && slot == 1) return TTM_MAXSTEP;
				if (kind == 0 && slot == 2) return TTM_WRANGE;
				break;
			case 6:
				if (kind == 1 && slot == 2) return TTM_SCALEIDX;
				if (kind == 0 && slot == 1) return TTM_WINDOW;
				if (kind == 0 && slot == 2) return TTM_LOCKLEN;
				if (kind == 0 && slot == 3) return TTM_CHANGE;
				break;
			case 7:
				if (kind == 0 && slot == 1) return TTM_DENSITY;
				if (kind == 0 && slot == 2) return TTM_REPEATS;
				if (kind == 0 && slot == 3) return TTM_RTRANSP;
				if (kind == 0 && slot == 4) return TTM_DECAY;
				break;
			default: break;
		}
		return TTM_NONE;
	}

	TropicTransformM() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(BYPASS_SWITCH_PARAM, 0.f, 1.f, 0.f, "Bypass", {"Off", "On"});
		configParam(GLOBAL_AMOUNT_KNOB_PARAM, 0.f, 100.f, 100.f, "Global Amount", "%");
		configButton(TRANSFORM_TRIGGER_PARAM, "Transform Trigger");
		configSwitch(PROB_ENABLE_SWITCH_PARAM, 0.f, 1.f, 0.f, "Transform Probability Enable", {"Off", "On"});
		configSwitch(SYNC_MODE_SELECTOR_PARAM, 0.f, 2.f, 0.f, "Timeline Sync Mode", {"Off", "Lead", "Follow"});
		configButton<TTMStatusQuantity>(STATUS_PARAM, "Transform status (read only)");
		{
			std::vector<std::string> labels;
			for (int i = 1; i <= 8; i++) labels.push_back(string::f("Part %d", i));
			configSwitch(PART_SELECTOR_PARAM, 0.f, 7.f, 0.f, "Part", labels);
		}
		configSwitch(SECTION_SELECTOR_PARAM, 0.f, 2.f, 0.f, "Section", {"Transform", "Part Settings", "Timeline"});
		configParam<TTMPoolSelectQuantity>(EDITOR_SELECT_1_PARAM, 0.f, 127.f, 0.f, "Editor Selector 1");
		configParam<TTMPoolSelectQuantity>(EDITOR_SELECT_2_PARAM, 0.f, 127.f, 0.f, "Editor Selector 2");
		configParam<TTMPoolSelectQuantity>(EDITOR_SELECT_3_PARAM, 0.f, 127.f, 0.f, "Editor Selector 3");
		for (int s = 1; s <= 3; s++) {
			getParamQuantity(EDITOR_SELECT_1_PARAM + s - 1)->snapEnabled = true;
			if (auto* q = dynamic_cast<TTMPoolSelectQuantity*>(getParamQuantity(EDITOR_SELECT_1_PARAM + s - 1))) q->slot = s;
		}
		configParam<TTMPoolSwitchQuantity>(EDITOR_SWITCH_1_PARAM, 0.f, 1.f, 0.f, "Editor Switch");
		getParamQuantity(EDITOR_SWITCH_1_PARAM)->snapEnabled = true;
		for (int k = 1; k <= 7; k++) {
			configParam<TTMPoolKnobQuantity>(EDITOR_KNOB_1_PARAM + k - 1, -128.f, 255.f, 0.f, "Editor Control");
			if (auto* q = dynamic_cast<TTMPoolKnobQuantity*>(getParamQuantity(EDITOR_KNOB_1_PARAM + k - 1))) q->slot = k;
		}
		poolIds[0] = EDITOR_SELECT_1_PARAM; poolIds[1] = EDITOR_SELECT_2_PARAM; poolIds[2] = EDITOR_SELECT_3_PARAM;
		poolIds[3] = EDITOR_SWITCH_1_PARAM;
		for (int k = 0; k < 7; k++) poolIds[4 + k] = EDITOR_KNOB_1_PARAM + k;
		for (int i = 0; i < 8; i++)
			configSwitch(MUTE_1_PARAM + i, 0.f, 1.f, 0.f, string::f("Part %d Mute", i + 1), {"Off", "On"});
		configInput(PART1_PITCH_INPUT, "Part 1 Pitch Input");
		configInput(PART2_PITCH_INPUT, "Part 2 Pitch Input");
		configInput(PART3_PITCH_INPUT, "Part 3 Pitch Input");
		configInput(PART4_PITCH_INPUT, "Part 4 Pitch Input");
		configInput(PART5_PITCH_INPUT, "Part 5 Pitch Input");
		configInput(PART6_PITCH_INPUT, "Part 6 Pitch Input");
		configInput(PART7_PITCH_INPUT, "Part 7 Pitch Input");
		configInput(PART8_PITCH_INPUT, "Part 8 Pitch Input");
		configInput(PART1_GATE_INPUT, "Part 1 Gate Input");
		configInput(PART2_GATE_INPUT, "Part 2 Gate Input");
		configInput(PART3_GATE_INPUT, "Part 3 Gate Input");
		configInput(PART4_GATE_INPUT, "Part 4 Gate Input");
		configInput(PART5_GATE_INPUT, "Part 5 Gate Input");
		configInput(PART6_GATE_INPUT, "Part 6 Gate Input");
		configInput(PART7_GATE_INPUT, "Part 7 Gate Input");
		configInput(PART8_GATE_INPUT, "Part 8 Gate Input");
		configInput(AMOUNT_CV_INPUT, "Amount CV Input");
		configInput(TRIGGER_CV_INPUT, "Transform Trigger CV Input");
		configInput(PROBABILITY_CV_INPUT, "Transform Probability CV Input");
		configInput(SYNC_INPUT, "Timeline Sync Input");
		configOutput(PART1_PITCH_OUTPUT, "Part 1 Pitch Output");
		configOutput(PART2_PITCH_OUTPUT, "Part 2 Pitch Output");
		configOutput(PART3_PITCH_OUTPUT, "Part 3 Pitch Output");
		configOutput(PART4_PITCH_OUTPUT, "Part 4 Pitch Output");
		configOutput(PART5_PITCH_OUTPUT, "Part 5 Pitch Output");
		configOutput(PART6_PITCH_OUTPUT, "Part 6 Pitch Output");
		configOutput(PART7_PITCH_OUTPUT, "Part 7 Pitch Output");
		configOutput(PART8_PITCH_OUTPUT, "Part 8 Pitch Output");
		configOutput(PART1_GATE_OUTPUT, "Part 1 Gate Output");
		configOutput(PART2_GATE_OUTPUT, "Part 2 Gate Output");
		configOutput(PART3_GATE_OUTPUT, "Part 3 Gate Output");
		configOutput(PART4_GATE_OUTPUT, "Part 4 Gate Output");
		configOutput(PART5_GATE_OUTPUT, "Part 5 Gate Output");
		configOutput(PART6_GATE_OUTPUT, "Part 6 Gate Output");
		configOutput(PART7_GATE_OUTPUT, "Part 7 Gate Output");
		configOutput(PART8_GATE_OUTPUT, "Part 8 Gate Output");
		configOutput(SYNC_OUTPUT, "Timeline Sync Output");
		for (int i = 0; i < 8; i++) pstate[i].seed = 0x85EBCA6Bu * (uint32_t) (i + 1) + 999u;
		loadPool();
		snapshotPool();
	}

	void rerollGenerative(int part) {
		PartSettings& ps = parts[part];
		PartState& st = pstate[part];
		st.seed = (uint32_t) rng();
		st.curTransposeVar = rndInt(-ps.transposeVar, ps.transposeVar);
		st.curQVar = rndInt(-ps.quantVar, ps.quantVar);
		st.curInvertShift = rndInt(-ps.invertVar, ps.invertVar);
		st.curFoldShift = rndInt(-ps.foldVar, ps.foldVar);
		st.anchorSet = false;
		st.turingGen = false;
	}

	void loadPool() {
		PartSettings& ps = parts[curPart];
		if (curSection == 1) {
			params[poolParamId(1, 1)].setValue((float) ps.role);
			params[EDITOR_SWITCH_1_PARAM].setValue((float) ps.gateMode);
			params[poolParamId(0, 1)].setValue((float) ps.amount);
			params[poolParamId(0, 2)].setValue((float) ps.gateLengthPct);
			params[poolParamId(0, 3)].setValue((float) ps.glideMs);
			return;
		}
		if (curSection == 2) {
			params[poolParamId(1, 1)].setValue((float) ps.onExpiry);
			params[poolParamId(1, 2)].setValue((float) ps.targetTransform);
			params[poolParamId(0, 1)].setValue((float) ps.durationBars);
			return;
		}
		params[poolParamId(1, 1)].setValue((float) ps.transform);
		switch (ps.transform) {
			case 1:
				params[poolParamId(0, 1)].setValue((float) ps.transposeSemi);
				params[poolParamId(0, 2)].setValue((float) ps.transposeVar);
				break;
			case 2:
				params[poolParamId(1, 2)].setValue((float) ps.quantScale);
				params[poolParamId(1, 3)].setValue((float) ps.quantRoot);
				params[poolParamId(0, 1)].setValue((float) ps.quantVar);
				break;
			case 3:
				params[poolParamId(0, 1)].setValue((float) ps.invertRootMidi);
				params[poolParamId(0, 2)].setValue((float) ps.invertVar);
				break;
			case 4:
				params[poolParamId(0, 1)].setValue((float) ps.foldCentreMidi);
				params[poolParamId(0, 2)].setValue((float) ps.foldRange);
				params[poolParamId(0, 3)].setValue((float) ps.foldVar);
				break;
			case 5:
				params[poolParamId(0, 1)].setValue((float) ps.walkMaxStep);
				params[poolParamId(0, 2)].setValue((float) ps.walkRange);
				break;
			case 6:
				params[poolParamId(1, 2)].setValue((float) ps.turingScale);
				params[poolParamId(0, 1)].setValue((float) ps.turingWindow);
				params[poolParamId(0, 2)].setValue((float) ps.turingLockLen);
				params[poolParamId(0, 3)].setValue((float) ps.turingChangePct);
				break;
			case 7:
				params[poolParamId(0, 1)].setValue((float) ps.densityPct);
				params[poolParamId(0, 2)].setValue((float) ps.densityRepeats);
				params[poolParamId(0, 3)].setValue((float) ps.densityTranspose);
				params[poolParamId(0, 4)].setValue((float) ps.densityDecay);
				break;
			default: break;
		}
	}

	void snapshotPool() {
		for (int i = 0; i < 11; i++) lastPool[i] = params[poolIds[i]].getValue();
	}

	bool storePool() {
		PartSettings& ps = parts[curPart];
		bool changed = false;
		if (curSection == 1) {
			int wantRole = ttmClampi(paramInt(poolParamId(1, 1)), 0, 2);
			ps.amount = ttmClampi(paramInt(poolParamId(0, 1)), 0, 100);
			ps.gateMode = paramVal(EDITOR_SWITCH_1_PARAM) > 0.5f ? 1 : 0;
			ps.gateLengthPct = ttmClampi(paramInt(poolParamId(0, 2)), 10, 200);
			ps.glideMs = ttmClampi(paramInt(poolParamId(0, 3)), 0, 500);
			if (wantRole != ps.role) {
				ps.role = wantRole;
				changed = true;
				if (wantRole == 1) { // Bass seeds
					ps.gateMode = 0; ps.gateLengthPct = 100; ps.walkMaxStep = 2; ps.foldCentreMidi = 36;
				} else if (wantRole == 2) { // Lead seeds
					ps.gateMode = 1; ps.gateLengthPct = 75; ps.walkMaxStep = 4; ps.foldCentreMidi = 72;
				}
			}
			return changed;
		}
		if (curSection == 2) {
			ps.onExpiry = ttmClampi(paramInt(poolParamId(1, 1)), 0, 5);
			ps.targetTransform = ttmClampi(paramInt(poolParamId(1, 2)), 0, 7);
			ps.durationBars = ttmClampi(paramInt(poolParamId(0, 1)), 0, 64);
			return changed;
		}
		switch (ps.transform) {
			case 1:
				ps.transposeSemi = ttmClampi(paramInt(poolParamId(0, 1)), -12, 12);
				ps.transposeVar = ttmClampi(paramInt(poolParamId(0, 2)), 0, 12);
				break;
			case 2:
				ps.quantScale = ttmClampi(paramInt(poolParamId(1, 2)), 0, 26);
				ps.quantRoot = ttmClampi(paramInt(poolParamId(1, 3)), 0, 11);
				ps.quantVar = ttmClampi(paramInt(poolParamId(0, 1)), 0, 3);
				break;
			case 3:
				ps.invertRootMidi = ttmClampi(paramInt(poolParamId(0, 1)), 24, 96);
				ps.invertVar = ttmClampi(paramInt(poolParamId(0, 2)), 0, 12);
				break;
			case 4:
				ps.foldCentreMidi = ttmClampi(paramInt(poolParamId(0, 1)), 24, 96);
				ps.foldRange = ttmClampi(paramInt(poolParamId(0, 2)), 12, 48);
				ps.foldVar = ttmClampi(paramInt(poolParamId(0, 3)), 0, 12);
				break;
			case 5:
				ps.walkMaxStep = ttmClampi(paramInt(poolParamId(0, 1)), 1, 12);
				ps.walkRange = ttmClampi(paramInt(poolParamId(0, 2)), 2, 24);
				break;
			case 6:
				ps.turingScale = ttmClampi(paramInt(poolParamId(1, 2)), 0, 26);
				ps.turingWindow = ttmClampi(paramInt(poolParamId(0, 1)), 3, 15);
				ps.turingLockLen = ttmClampi(paramInt(poolParamId(0, 2)), 2, 16);
				ps.turingChangePct = ttmClampi(paramInt(poolParamId(0, 3)), 0, 100);
				break;
			case 7:
				ps.densityPct = ttmClampi(paramInt(poolParamId(0, 1)), -100, 100);
				ps.densityRepeats = ttmClampi(paramInt(poolParamId(0, 2)), 1, 7);
				ps.densityTranspose = ttmClampi(paramInt(poolParamId(0, 3)), -12, 12);
				ps.densityDecay = ttmClampi(paramInt(poolParamId(0, 4)), 0, 100);
				break;
			default: break;
		}
		int wantT = ttmClampi(paramInt(poolParamId(1, 1)), 0, 7);
		if (wantT != ps.transform) {
			ps.transform = wantT;
			changed = true;
			for (auto& r : pstate[curPart].reps) r.active = false;
			rerollGenerative(curPart);
			statusDirty = true;
		}
		return changed;
	}

	void syncEditor() {
		int pt = ttmClampi(paramInt(PART_SELECTOR_PARAM), 0, 7);
		int sec = ttmClampi(paramInt(SECTION_SELECTOR_PARAM), 0, 2);
		if (pt != lastPart || sec != lastSection) {
			if (lastPart >= 0) storePool();
			curPart = pt; curSection = sec;
			loadPool();
			snapshotPool();
		} else {
			bool tc = storePool();
			if (tc) loadPool();
			snapshotPool();
		}
		lastPart = pt; lastSection = sec;
		statusDirty = true;
	}

	void resetPartDefaults(int part) {
		parts[part] = PartSettings();
		pstate[part] = PartState();
		pstate[part].seed = (uint32_t) rng();
		rerollGenerative(part);
	}

	json_t* dataToJson() override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		syncEditor();
		json_t* rootJ = json_object();
		json_t* partsJ = json_array();
		for (int i = 0; i < 8; i++) {
			PartSettings& ps = parts[i];
			json_t* o = json_object();
			json_object_set_new(o, "transform", json_integer(ps.transform));
			json_object_set_new(o, "transposeSemi", json_integer(ps.transposeSemi));
			json_object_set_new(o, "transposeVar", json_integer(ps.transposeVar));
			json_object_set_new(o, "quantScale", json_integer(ps.quantScale));
			json_object_set_new(o, "quantRoot", json_integer(ps.quantRoot));
			json_object_set_new(o, "quantVar", json_integer(ps.quantVar));
			json_object_set_new(o, "invertRootMidi", json_integer(ps.invertRootMidi));
			json_object_set_new(o, "invertVar", json_integer(ps.invertVar));
			json_object_set_new(o, "foldCentreMidi", json_integer(ps.foldCentreMidi));
			json_object_set_new(o, "foldRange", json_integer(ps.foldRange));
			json_object_set_new(o, "foldVar", json_integer(ps.foldVar));
			json_object_set_new(o, "walkMaxStep", json_integer(ps.walkMaxStep));
			json_object_set_new(o, "walkRange", json_integer(ps.walkRange));
			json_object_set_new(o, "turingScale", json_integer(ps.turingScale));
			json_object_set_new(o, "turingWindow", json_integer(ps.turingWindow));
			json_object_set_new(o, "turingLockLen", json_integer(ps.turingLockLen));
			json_object_set_new(o, "turingChangePct", json_integer(ps.turingChangePct));
			json_object_set_new(o, "densityPct", json_integer(ps.densityPct));
			json_object_set_new(o, "densityRepeats", json_integer(ps.densityRepeats));
			json_object_set_new(o, "densityTranspose", json_integer(ps.densityTranspose));
			json_object_set_new(o, "densityDecay", json_integer(ps.densityDecay));
			json_object_set_new(o, "amount", json_integer(ps.amount));
			json_object_set_new(o, "gateMode", json_integer(ps.gateMode));
			json_object_set_new(o, "gateLengthPct", json_integer(ps.gateLengthPct));
			json_object_set_new(o, "glideMs", json_integer(ps.glideMs));
			json_object_set_new(o, "role", json_integer(ps.role));
			json_object_set_new(o, "durationBars", json_integer(ps.durationBars));
			json_object_set_new(o, "onExpiry", json_integer(ps.onExpiry));
			json_object_set_new(o, "targetTransform", json_integer(ps.targetTransform));
			json_array_append_new(partsJ, o);
		}
		json_object_set_new(rootJ, "parts", partsJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		Module::dataFromJson(rootJ);
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		for (int i = 0; i < 8; i++) {
			parts[i] = PartSettings();
			pstate[i] = PartState();
			pstate[i].seed = 0x85EBCA6Bu * (uint32_t) (i + 1) + 999u;
		}
		probLatchActive = true;
		if (rootJ) {
			json_t* partsJ = json_object_get(rootJ, "parts");
			if (partsJ && json_is_array(partsJ)) {
				for (int i = 0; i < 8 && i < (int) json_array_size(partsJ); i++) {
					json_t* o = json_array_get(partsJ, i);
					if (!o || !json_is_object(o)) continue;
					PartSettings& ps = parts[i];
					auto getI = [&](const char* key, int dflt) {
						json_t* v = json_object_get(o, key);
						return (v && json_is_number(v) && std::isfinite((float) json_number_value(v)))
							? (int) std::round(json_number_value(v)) : dflt;
					};
					ps.transform = ttmClampi(getI("transform", 0), 0, 7);
					ps.transposeSemi = ttmClampi(getI("transposeSemi", 0), -12, 12);
					ps.transposeVar = ttmClampi(getI("transposeVar", 0), 0, 12);
					ps.quantScale = ttmClampi(getI("quantScale", 0), 0, 26);
					ps.quantRoot = ttmClampi(getI("quantRoot", 0), 0, 11);
					ps.quantVar = ttmClampi(getI("quantVar", 0), 0, 3);
					ps.invertRootMidi = ttmClampi(getI("invertRootMidi", 60), 24, 96);
					ps.invertVar = ttmClampi(getI("invertVar", 0), 0, 12);
					ps.foldCentreMidi = ttmClampi(getI("foldCentreMidi", 60), 24, 96);
					ps.foldRange = ttmClampi(getI("foldRange", 24), 12, 48);
					ps.foldVar = ttmClampi(getI("foldVar", 0), 0, 12);
					ps.walkMaxStep = ttmClampi(getI("walkMaxStep", 2), 1, 12);
					ps.walkRange = ttmClampi(getI("walkRange", 12), 2, 24);
					ps.turingScale = ttmClampi(getI("turingScale", 0), 0, 26);
					ps.turingWindow = ttmClampi(getI("turingWindow", 7), 3, 15);
					ps.turingLockLen = ttmClampi(getI("turingLockLen", 8), 2, 16);
					ps.turingChangePct = ttmClampi(getI("turingChangePct", 0), 0, 100);
					ps.densityPct = ttmClampi(getI("densityPct", 0), -100, 100);
					ps.densityRepeats = ttmClampi(getI("densityRepeats", 2), 1, 7);
					ps.densityTranspose = ttmClampi(getI("densityTranspose", 0), -12, 12);
					ps.densityDecay = ttmClampi(getI("densityDecay", 70), 0, 100);
					ps.amount = ttmClampi(getI("amount", 100), 0, 100);
					ps.gateMode = ttmClampi(getI("gateMode", 1), 0, 1);
					ps.gateLengthPct = ttmClampi(getI("gateLengthPct", 100), 10, 200);
					ps.glideMs = ttmClampi(getI("glideMs", 0), 0, 500);
					ps.role = ttmClampi(getI("role", 0), 0, 2);
					ps.durationBars = ttmClampi(getI("durationBars", 0), 0, 64);
					ps.onExpiry = ttmClampi(getI("onExpiry", 1), 0, 5);
					ps.targetTransform = ttmClampi(getI("targetTransform", 1), 0, 7);
				}
			}
		}
		for (int i = 0; i < 8; i++) rerollGenerative(i);
		curPart = ttmClampi(paramInt(PART_SELECTOR_PARAM), 0, 7);
		curSection = ttmClampi(paramInt(SECTION_SELECTOR_PARAM), 0, 2);
		lastPart = lastSection = -1;
		loadPool();
		snapshotPool();
		statusDirty = true;
	}

	// ---- Playback engine ----
	bool partMuted(int part) {
		switch (part) {
			case 0: return paramVal(MUTE_1_PARAM) > 0.5f;
			case 1: return paramVal(MUTE_2_PARAM) > 0.5f;
			case 2: return paramVal(MUTE_3_PARAM) > 0.5f;
			case 3: return paramVal(MUTE_4_PARAM) > 0.5f;
			case 4: return paramVal(MUTE_5_PARAM) > 0.5f;
			case 5: return paramVal(MUTE_6_PARAM) > 0.5f;
			case 6: return paramVal(MUTE_7_PARAM) > 0.5f;
			default: return paramVal(MUTE_8_PARAM) > 0.5f;
		}
	}
	float globalAmount01() {
		float knob = ttmClampf(paramVal(GLOBAL_AMOUNT_KNOB_PARAM), 0.f, 100.f) / 100.f;
		float cv = inputs[AMOUNT_CV_INPUT].isConnected()
			? ttmClamp01(ttmSan(inputs[AMOUNT_CV_INPUT].getVoltage(0)) / 10.f) : 1.f;
		return knob * cv;
	}
	float effAmount(int part) {
		return ttmClamp01((float) parts[part].amount / 100.f * globalAmount01());
	}
	bool syncModeFollow() { return paramInt(SYNC_MODE_SELECTOR_PARAM) == 2; }
	bool syncModeLead() { return paramInt(SYNC_MODE_SELECTOR_PARAM) == 1; }
	bool dryMode() {
		if (paramVal(BYPASS_SWITCH_PARAM) > 0.5f) return true;
		if (paramVal(PROB_ENABLE_SWITCH_PARAM) > 0.5f && inputs[PROBABILITY_CV_INPUT].isConnected())
			return !probLatchActive;
		return false;
	}
	static uint32_t hash32(uint32_t x) {
		x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
		return x;
	}
	float hash01(uint32_t seed, uint64_t a, uint64_t b) {
		uint32_t h = hash32(seed ^ (uint32_t) (a * 2654435761ull) ^ (uint32_t) (b * 40503ull + 0x9E3779B9ull));
		return (float) h / 4294967296.f;
	}
	MScaleData& quantScaleFor(int idx) {
		if (idx != cacheQuantIdx) { buildMScale(idx, cacheQuantScale); cacheQuantIdx = idx; }
		return cacheQuantScale;
	}
	MScaleData& turingScaleFor(int idx) {
		if (idx != cacheTuringIdx) { buildMScale(idx, cacheTuringScale); cacheTuringIdx = idx; }
		return cacheTuringScale;
	}
	float quantizePitchVolts(int part, float dryV) {
		PartSettings& ps = parts[part];
		PartState& st = pstate[part];
		MScaleData& sc = quantScaleFor(ps.quantScale);
		if (ps.quantScale == 26) { // Colundi absolute (Quant8 handling)
			float refFreq = 440.f;
			int refIdx = ttmClampi(29, 0, sc.degrees.empty() ? 0 : (int) sc.degrees.size() - 1);
			float freqIn = 261.625565f * std::pow(2.f, dryV);
			float centsRel = 1200.f * std::log2(std::max(freqIn, 1e-6f) / refFreq);
			float outCentsRel = quantizeAbsoluteMCents(centsRel, sc, refIdx, 0);
			float freqOut = refFreq * std::pow(2.f, outCentsRel / 1200.f);
			float volts = std::log2(std::max(freqOut, 1e-9f) / 261.625565f);
			return ttmClampf(volts, -10.f, 10.f);
		}
		float rootCents = (float) (ps.quantRoot + st.curQVar) * 100.f;
		float inCents = dryV * 1200.f;
		float outCents = quantizeRepeatingMCents(inCents - rootCents, sc, 0) + rootCents;
		return ttmClampf(outCents / 1200.f, -10.f, 10.f);
	}
	float foldVolts(float dryV, int centreMidi, int rangeSemis) {
		float centreV = (float) (centreMidi - 60) / 12.f;
		float halfV = (float) rangeSemis / 24.f;
		float v = dryV;
		for (int i = 0; i < 32 && v > centreV + halfV; i++) v -= 1.f;
		for (int i = 0; i < 32 && v < centreV - halfV; i++) v += 1.f;
		return v;
	}
	void genTuring(int part) {
		PartSettings& ps = parts[part];
		PartState& st = pstate[part];
		MScaleData& sc = turingScaleFor(ps.turingScale);
		int count = std::max(1, (int) sc.degrees.size() - 1); // exclude period endpoint
		int win = ttmClampi(ps.turingWindow, 1, count);
		int len = ttmClampi(ps.turingLockLen, 2, 16);
		st.turingLockLenCur = len;
		for (int i = 0; i < len; i++) {
			int deg = win > 1 ? rndInt(0, win - 1) : 0;
			float cents = sc.degrees[(size_t) ttmClampi(deg, 0, (int) sc.degrees.size() - 1)];
			st.turingVolts[i] = ttmClampf(cents / 1200.f, -10.f, 10.f);
		}
		st.turingIdx = 0;
		st.turingGen = true;
	}
	void expiredAdvance(int part, bool viaSync) {
		PartSettings& ps = parts[part];
		PartState& st = pstate[part];
		int cur = ps.transform;
		int next = cur;
		switch (ps.onExpiry) {
			case 0: next = cur; break;
			case 1: next = (cur + 1) % 8; break;
			case 2: next = rndInt(0, 7); break;
			case 3: next = cur >= 7 ? 1 : cur + 1; if (next < 1) next = 1; break;
			case 4: next = 0; break;
			case 5: next = ttmClampi(ps.targetTransform, 0, 7); break;
			default: break;
		}
		ps.transform = next;
		st.barsElapsed = 0;
		st.gatesThisBar = 0;
		for (auto& r : st.reps) r.active = false;
		rerollGenerative(part);
		if (!viaSync && syncModeLead())
			syncOutRemain = std::max(syncOutRemain, std::max(1, (int) std::round(0.010f * lastSr)));
		statusDirty = true;
	}
	void timelineTick(int part) {
		PartState& st = pstate[part];
		st.gatesThisBar++;
		if (st.gatesThisBar >= 16) {
			st.gatesThisBar = 0;
			st.barsElapsed++;
			int dur = parts[part].durationBars;
			if (dur > 0 && st.barsElapsed >= dur) expiredAdvance(part, false);
		}
	}
	int pulseWidthSamp(int part) {
		PartState& st = pstate[part];
		float base = st.lastGateDur > 0.f ? st.lastGateDur
			: (st.lastInterval > 0.f ? st.lastInterval : 0.100f * lastSr);
		float w = base * (float) parts[part].gateLengthPct / 100.f;
		float mn = 0.010f * lastSr;
		return std::max(1, (int) std::round(std::max(w, mn)));
	}
	void handleOnset(int part, float sr) {
		PartSettings& ps = parts[part];
		PartState& st = pstate[part];
		timelineTick(part);
		if (st.lastOnsetAt > 0 && nowSamples > st.lastOnsetAt) {
			float meas = (float) (nowSamples - st.lastOnsetAt);
			st.lastInterval = st.lastInterval <= 0.f ? meas : 0.5f * st.lastInterval + 0.5f * meas;
		}
		st.lastOnsetAt = nowSamples;
		st.gateStartAt = nowSamples;
		st.onsetCount++;
		st.noteDropped = false;
		st.followElapsed = 0;
		st.followCutAt = -1;
		bool pitchConn = inputs[PART1_PITCH_INPUT + part].isConnected();
		float dryV = pitchConn ? ttmSan(inputs[PART1_PITCH_INPUT + part].getVoltage(0)) : st.lastPitchVolts;
		if (pitchConn) st.lastPitchVolts = dryV;
		if (dryMode()) { st.targetVolts = dryV; return; }
		float eff = effAmount(part);
		float raw = dryV;
		switch (ps.transform) {
			case 1: raw = dryV + (float) (ps.transposeSemi + st.curTransposeVar) / 12.f; break;
			case 2: raw = quantizePitchVolts(part, dryV); break;
			case 3: {
				float rootV = (float) (ps.invertRootMidi + st.curInvertShift - 60) / 12.f;
				raw = 2.f * rootV - dryV;
				break;
			}
			case 4: raw = foldVolts(dryV, ps.foldCentreMidi + st.curFoldShift, ps.foldRange); break;
			case 5: {
				if (!st.anchorSet) { st.anchorSet = true; st.anchorVolts = dryV; st.walkVolts = dryV; }
				float step = (float) rndInt(-ps.walkMaxStep, ps.walkMaxStep) / 12.f;
				float lo = st.anchorVolts - (float) ps.walkRange / 12.f;
				float hi = st.anchorVolts + (float) ps.walkRange / 12.f;
				st.walkVolts = ttmClampf(st.walkVolts + step, lo, hi);
				raw = st.walkVolts;
				break;
			}
			case 6: {
				if (!st.turingGen) genTuring(part);
				else if (ps.turingChangePct > 0 && rnd01() * 100.f < (float) ps.turingChangePct) genTuring(part);
				raw = st.turingVolts[ttmClampi(st.turingIdx, 0, 15)];
				st.turingIdx = (st.turingIdx + 1) % std::max(1, st.turingLockLenCur);
				break;
			}
			case 7: {
				raw = dryV;
				if (ps.densityPct < 0) {
					float thr = 1.f - (float) (-ps.densityPct) / 100.f * eff;
					if (hash01(st.seed, st.onsetCount, (uint64_t) st.barsElapsed) >= thr)
						st.noteDropped = true;
				} else if (ps.densityPct > 0) {
					float delayBase = st.lastInterval > 0.f ? st.lastInterval * 0.5f : 0.120f * sr;
					float decay01 = (float) ps.densityDecay / 100.f;
					for (int k = 1; k <= ps.densityRepeats; k++) {
						float chance = std::pow(decay01, (float) k) * eff;
						if (rnd01() < chance) {
							for (auto& r : st.reps) {
								if (!r.active) {
									r.active = true;
									r.at = nowSamples + (uint64_t) std::round((float) k * delayBase);
									r.pitchVolts = dryV + (float) (k * ps.densityTranspose) / 12.f * eff;
									break;
								}
							}
						}
					}
				}
				break;
			}
			default: raw = dryV; break;
		}
		st.targetVolts = dryV + (raw - dryV) * eff;
		if (st.noteDropped) return;
		// Gate onset decision
		if (ps.gateMode == 1) { // Retrigger
			int w = pulseWidthSamp(part);
			bool sounding = st.retriggerRemain > 0 || st.pendingPulse;
			if (sounding) {
				st.gapRemain = std::max(1, (int) std::round(0.008f * sr));
				st.pendingPulse = true;
				st.pendingWidth = w;
				st.retriggerRemain = 0;
			} else {
				st.retriggerRemain = w;
			}
		} else { // Follow shaping prep
			if (ps.gateLengthPct < 100) {
				float est = st.lastGateDur > 0.f ? st.lastGateDur
					: (st.lastInterval > 0.f ? st.lastInterval : 0.100f * sr);
				st.followCutAt = std::max(1, (int) std::round(est * (float) ps.gateLengthPct / 100.f));
			}
		}
	}

	void process(const ProcessArgs& args) override {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		(void) paramVal(STATUS_PARAM); // status-only display
		float sr = args.sampleRate > 0.f ? args.sampleRate : 44100.f;
		lastSr = sr;
		syncEditor();
		nowSamples++;

		bool btn = paramVal(TRANSFORM_TRIGGER_PARAM) > 0.5f;
		bool cvEdge = triggerCvTrig.process(inputs[TRIGGER_CV_INPUT].isConnected()
			? ttmSan(inputs[TRIGGER_CV_INPUT].getVoltage(0)) : 0.f);
		if ((btn && !prevTriggerBtn) || cvEdge) {
			for (int i = 0; i < 8; i++) rerollGenerative(i);
			statusDirty = true;
		}
		prevTriggerBtn = btn;

		if (paramVal(PROB_ENABLE_SWITCH_PARAM) > 0.5f && inputs[PROBABILITY_CV_INPUT].isConnected()) {
			float v = ttmSan(inputs[PROBABILITY_CV_INPUT].getVoltage(0));
			if (probTrig.process(v)) probLatchActive = rnd01() < ttmClamp01(v / 10.f);
		} else {
			probTrig.process(0.f);
			probLatchActive = true;
		}
		if (syncInTrig.process(inputs[SYNC_INPUT].isConnected() ? ttmSan(inputs[SYNC_INPUT].getVoltage(0)) : 0.f)) {
			if (syncModeFollow()) {
				for (int i = 0; i < 8; i++)
					if (parts[i].durationBars > 0) expiredAdvance(i, true);
			}
		}
		if (syncOutRemain > 0) syncOutRemain--;
		outputs[SYNC_OUTPUT].setVoltage(syncOutRemain > 0 ? 10.f : 0.f);

		bool dry = dryMode();
		for (int part = 0; part < 8; part++) {
			PartSettings& ps = parts[part];
			PartState& st = pstate[part];
			bool muted = partMuted(part);
			bool pitchConn = inputs[PART1_PITCH_INPUT + part].isConnected();
			bool gh = inputs[PART1_GATE_INPUT + part].isConnected()
				&& ttmSan(inputs[PART1_GATE_INPUT + part].getVoltage(0)) >= 1.f;
			bool rise = gh && !st.prevGate;
			bool fall = !gh && st.prevGate;
			st.prevGate = gh;
			if (rise && !muted) handleOnset(part, sr);
			if (fall) {
				float meas = nowSamples > st.gateStartAt ? (float) (nowSamples - st.gateStartAt) : 0.f;
				if (meas > 0.f) st.lastGateDur = meas;
				if (ps.gateLengthPct > 100 && meas > 0.f && !muted && !dry)
					st.extendRemain = std::max(st.extendRemain, (int) std::round(meas * ((float) ps.gateLengthPct / 100.f - 1.f)));
				st.noteDropped = false;
			}
			// Density repeats
			if (!muted && !dry) {
				for (auto& r : st.reps) {
					if (r.active && nowSamples >= r.at) {
						r.active = false;
						st.targetVolts = r.pitchVolts;
						float base = st.lastInterval > 0.f ? st.lastInterval * 0.5f * 0.8f : 0.100f * sr;
						int w = std::max(1, (int) std::round(std::max(base * (float) ps.gateLengthPct / 100.f, 0.010f * sr)));
						st.retriggerRemain = std::max(st.retriggerRemain, w);
						st.gapRemain = 0;
						st.pendingPulse = false;
					}
				}
			}
			// Gate output
			bool gateHigh = false;
			if (muted) {
				gateHigh = false;
			} else if (dry) {
				gateHigh = gh;
			} else if (st.noteDropped && gh) {
				gateHigh = false;
			} else if (ps.gateMode == 1) { // Retrigger
				if (st.gapRemain > 0) {
					st.gapRemain--;
					gateHigh = false;
					if (st.gapRemain <= 0 && st.pendingPulse) {
						st.pendingPulse = false;
						st.retriggerRemain = st.pendingWidth;
					}
				} else if (st.retriggerRemain > 0) {
					gateHigh = true;
					st.retriggerRemain--;
				}
			} else { // Follow
				bool cut = st.followCutAt >= 0 && st.followElapsed >= st.followCutAt;
				gateHigh = (gh && !cut) || st.extendRemain > 0;
				if (gh) st.followElapsed++;
				if (st.extendRemain > 0) st.extendRemain--;
			}
			outputs[PART1_GATE_OUTPUT + part].setVoltage(gateHigh ? 10.f : 0.f);

			// Pitch output
			float pitchOut;
			if (muted) {
				pitchOut = st.glideVolts;
			} else if (dry) {
				pitchOut = pitchConn ? ttmSan(inputs[PART1_PITCH_INPUT + part].getVoltage(0)) : st.lastPitchVolts;
				st.glideVolts = pitchOut;
				st.targetVolts = pitchOut;
			} else {
				if (ps.glideMs <= 0) {
					st.glideVolts = st.targetVolts;
				} else {
					float tau = (float) ps.glideMs / 1000.f;
					float coeff = 1.f - std::exp(-1.f / std::max(tau * sr, 1.f));
					st.glideVolts += (st.targetVolts - st.glideVolts) * ttmClampf(coeff, 0.f, 1.f);
				}
				pitchOut = st.glideVolts;
			}
			outputs[PART1_PITCH_OUTPUT + part].setVoltage(ttmClampf(ttmSan(pitchOut), -10.f, 10.f));
		}
		updateStatusIfNeeded();
	}

	void updateStatusIfNeeded() {
		int effPct = (int) std::round(effAmount(curPart) * 100.f);
		std::string key = string::f("%d|%d|%d|%d", curPart, parts[curPart].transform, effPct, probLatchActive ? 1 : 0);
		static std::string lastKey;
		if (key == lastKey && !statusDirty) return;
		lastKey = key;
		statusText = string::f("Part %d: %s, amount %d%%", curPart + 1,
			TTM_TRANSFORM_NAMES[ttmClampi(parts[curPart].transform, 0, 7)], effPct);
		if (paramVal(PROB_ENABLE_SWITCH_PARAM) > 0.5f && !probLatchActive)
			statusText += ", probability dry";
		statusDirty = false;
	}
};

static std::string ttmPoolFieldLabel(int field, int kind, int slot) {
	switch (field) {
		case TTM_TRANSPOSE: return "Transpose semitones";
		case TTM_TRANSVAR: return "Transpose variation semitones";
		case TTM_SCALEIDX: return "Scale";
		case TTM_ROOTSEL: return "Root";
		case TTM_QVAR: return "Quantise variation degrees";
		case TTM_ROOTMIDI: return "Invert root pitch";
		case TTM_INVAR: return "Invert variation semitones";
		case TTM_CENTRE: return "Fold centre note";
		case TTM_RANGE: return "Fold range semitones";
		case TTM_FOLDVAR: return "Fold centre variation semitones";
		case TTM_MAXSTEP: return "Random walk max step semitones";
		case TTM_WRANGE: return "Random walk range semitones";
		case TTM_WINDOW: return "Turing window degrees";
		case TTM_LOCKLEN: return "Turing lock length steps";
		case TTM_CHANGE: return "Turing change percent";
		case TTM_DENSITY: return "Density percent";
		case TTM_REPEATS: return "Density repeats";
		case TTM_RTRANSP: return "Repeat transpose semitones";
		case TTM_DECAY: return "Repeat decay percent";
		case TTM_AMOUNT: return "Part amount percent";
		case TTM_ROLESEL: return "Part role";
		case TTM_GATEMODE: return "Gate mode";
		case TTM_GATELEN: return "Gate length percent";
		case TTM_GLIDE: return "Glide milliseconds";
		case TTM_DURBARS: return "Timeline duration bars";
		case TTM_EXPIRY: return "Timeline on expiry";
		case TTM_TARGET: return "Timeline target transform";
		case TTM_TRANSSEL: return "Transform type";
		default: break;
	}
	if (kind == 1) return string::f("Editor selector %d (not applicable)", slot);
	if (kind == 2) return "Editor switch (not applicable)";
	return string::f("Editor control %d (not applicable)", slot);
}

static std::string ttmPoolDisplay(TropicTransformM* m, int field, float v) {
	(void) m;
	if (field == TTM_NONE) return "Unused";
	auto iv = [&](float lo, float hi) { return ttmClampi((int) std::round(v), (int) lo, (int) hi); };
	switch (field) {
		case TTM_TRANSPOSE: return string::f("%+d semitones", iv(-12, 12));
		case TTM_TRANSVAR: return string::f("±%d semitones", iv(0, 12));
		case TTM_SCALEIDX: {
			MScaleData sc;
			buildMScale(iv(0, 26), sc);
			return sc.name;
		}
		case TTM_ROOTSEL: return TTM_ROOT_NAMES[iv(0, 11)];
		case TTM_QVAR: return string::f("±%d semitones", iv(0, 3));
		case TTM_ROOTMIDI: return ttmNoteName(iv(24, 96));
		case TTM_INVAR: return string::f("±%d semitones", iv(0, 12));
		case TTM_CENTRE: return ttmNoteName(iv(24, 96));
		case TTM_RANGE: return string::f("%d semitones", iv(12, 48));
		case TTM_FOLDVAR: return string::f("±%d semitones", iv(0, 12));
		case TTM_MAXSTEP: return string::f("%d semitones", iv(1, 12));
		case TTM_WRANGE: return string::f("±%d semitones", iv(2, 24));
		case TTM_WINDOW: return string::f("%d degrees", iv(3, 15));
		case TTM_LOCKLEN: return string::f("%d steps", iv(2, 16));
		case TTM_CHANGE: return string::f("%d%%", iv(0, 100));
		case TTM_DENSITY: return string::f("%+d%%", iv(-100, 100));
		case TTM_REPEATS: return string::f("%d repeats", iv(1, 7));
		case TTM_RTRANSP: return string::f("%+d semitones", iv(-12, 12));
		case TTM_DECAY: return string::f("%d%%", iv(0, 100));
		case TTM_AMOUNT: return string::f("%d%%", iv(0, 100));
		case TTM_ROLESEL: {
			static const char* names[3] = {"Unset", "Bass", "Lead"};
			return names[iv(0, 2)];
		}
		case TTM_GATEMODE: return v > 0.5f ? "Retrigger" : "Follow";
		case TTM_GATELEN: return string::f("%d%%", iv(10, 200));
		case TTM_GLIDE: return string::f("%d ms", iv(0, 500));
		case TTM_DURBARS: {
			int b = iv(0, 64);
			return b == 0 ? "Forever" : string::f("%d bars", b);
		}
		case TTM_EXPIRY: return TTM_EXPIRY_NAMES[iv(0, 5)];
		case TTM_TARGET: return TTM_TRANSFORM_NAMES[iv(0, 7)];
		case TTM_TRANSSEL: return TTM_TRANSFORM_NAMES[iv(0, 7)];
		default: return string::f("%.0f", (double) v);
	}
}

std::string TTMPoolKnobQuantity::getLabel() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return string::f("Editor control %d", slot);
	int f = m->poolField(m->curSection, m->parts[m->curPart].transform, 0, slot);
	return ttmPoolFieldLabel(f, 0, slot);
}
std::string TTMPoolSelectQuantity::getLabel() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return string::f("Editor selector %d", slot);
	int f = m->poolField(m->curSection, m->parts[m->curPart].transform, 1, slot);
	return ttmPoolFieldLabel(f, 1, slot);
}
std::string TTMPoolSwitchQuantity::getLabel() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return "Editor switch";
	int f = m->poolField(m->curSection, m->parts[m->curPart].transform, 2, 1);
	return ttmPoolFieldLabel(f, 2, 1);
}
std::string TTMPoolKnobQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return "Unused";
	int f = m->poolField(m->curSection, m->parts[m->curPart].transform, 0, slot);
	if (f == TTM_NONE) return "Unused";
	return ttmPoolDisplay(m, f, getValue());
}
std::string TTMPoolSelectQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return "Unused";
	int f = m->poolField(m->curSection, m->parts[m->curPart].transform, 1, slot);
	if (f == TTM_NONE) return "Unused";
	return ttmPoolDisplay(m, f, getValue());
}
void TTMPoolSelectQuantity::setDisplayValueString(std::string s) {
	float v = 0.f;
	if (ttmParseFloat(s, &v)) setValue(ttmClampf(v, minValue, maxValue));
}
std::string TTMPoolSwitchQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return "Unused";
	int f = m->poolField(m->curSection, m->parts[m->curPart].transform, 2, 1);
	if (f == TTM_NONE) return "Unused";
	return ttmPoolDisplay(m, f, getValue());
}
void TTMPoolSwitchQuantity::setDisplayValueString(std::string s) {
	float v = 0.f;
	if (ttmParseFloat(s, &v)) setValue(ttmClampf(v, minValue, maxValue));
}
std::string TTMStatusQuantity::getDisplayValueString() {
	auto* m = dynamic_cast<TropicTransformM*>(module);
	if (!m) return "Part 1: Off, amount 100%";
	std::lock_guard<std::recursive_mutex> lock(m->dataMutex);
	return m->statusText;
}

static void ttmWithHistory(TropicTransformM* m, std::function<void()> fn) {
	json_t* oldJ = m->toJson();
	fn();
	history::ModuleChange* h = new history::ModuleChange;
	h->name = "edit Tropic Transform M";
	h->moduleId = m->id;
	h->oldModuleJ = oldJ;
	h->newModuleJ = m->toJson();
	APP->history->push(h);
}

struct TropicTransformMWidget : ModuleWidget {
	TropicTransformMWidget(TropicTransformM* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/TropicTransformM.svg")));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, box.size.y - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, box.size.y - RACK_GRID_WIDTH)));

		// Strip y=38
		addParam(createParamCentered<CKSS>(Vec(40.f, 38.f), module, TropicTransformM::BYPASS_SWITCH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(95.f, 38.f), module, TropicTransformM::GLOBAL_AMOUNT_KNOB_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(150.f, 38.f), module, TropicTransformM::TRANSFORM_TRIGGER_PARAM));
		addParam(createParamCentered<CKSS>(Vec(205.f, 38.f), module, TropicTransformM::PROB_ENABLE_SWITCH_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(260.f, 38.f), module, TropicTransformM::SYNC_MODE_SELECTOR_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(330.f, 38.f), module, TropicTransformM::STATUS_PARAM));

		// Editor selectors y=82
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(60.f, 82.f), module, TropicTransformM::PART_SELECTOR_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(140.f, 82.f), module, TropicTransformM::SECTION_SELECTOR_PARAM));

		// Pool band y=125
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(55.f, 125.f), module, TropicTransformM::EDITOR_SELECT_1_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(108.f, 125.f), module, TropicTransformM::EDITOR_SELECT_2_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(161.f, 125.f), module, TropicTransformM::EDITOR_SELECT_3_PARAM));
		addParam(createParamCentered<CKSS>(Vec(214.f, 125.f), module, TropicTransformM::EDITOR_SWITCH_1_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(267.f, 125.f), module, TropicTransformM::EDITOR_KNOB_1_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(320.f, 125.f), module, TropicTransformM::EDITOR_KNOB_2_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(373.f, 125.f), module, TropicTransformM::EDITOR_KNOB_3_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(426.f, 125.f), module, TropicTransformM::EDITOR_KNOB_4_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(479.f, 125.f), module, TropicTransformM::EDITOR_KNOB_5_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(532.f, 125.f), module, TropicTransformM::EDITOR_KNOB_6_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(585.f, 125.f), module, TropicTransformM::EDITOR_KNOB_7_PARAM));

		// Mute row y=168
		for (int i = 0; i < 8; i++)
			addParam(createParamCentered<CKSS>(Vec(35.f + (float) i * 40.f, 168.f), module, TropicTransformM::MUTE_1_PARAM + i));

		// Pitch inputs y=205, gate inputs, utility CV inputs
		for (int i = 0; i < 8; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(30.f + (float) i * 34.f, 205.f), module, TropicTransformM::PART1_PITCH_INPUT + i));
		for (int i = 0; i < 8; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(310.f + (float) i * 34.f, 205.f), module, TropicTransformM::PART1_GATE_INPUT + i));
		addInput(createInputCentered<PJ301MPort>(Vec(590.f, 205.f), module, TropicTransformM::AMOUNT_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(628.f, 205.f), module, TropicTransformM::TRIGGER_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(666.f, 205.f), module, TropicTransformM::PROBABILITY_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(700.f, 205.f), module, TropicTransformM::SYNC_INPUT));

		// Pitch outputs y=285
		for (int i = 0; i < 8; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(30.f + (float) i * 34.f, 285.f), module, TropicTransformM::PART1_PITCH_OUTPUT + i));
		// Gate outputs y=330 + sync out
		for (int i = 0; i < 8; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(30.f + (float) i * 34.f, 330.f), module, TropicTransformM::PART1_GATE_OUTPUT + i));
		addOutput(createOutputCentered<PJ301MPort>(Vec(680.f, 330.f), module, TropicTransformM::SYNC_OUTPUT));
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
		auto* m = dynamic_cast<TropicTransformM*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Reset Part", "", [=]() {
			ttmWithHistory(m, [=]() {
				std::lock_guard<std::recursive_mutex> l(m->dataMutex);
				m->resetPartDefaults(m->curPart);
				m->loadPool();
				m->snapshotPool();
			});
		}));
		menu->addChild(createMenuItem("Reset All Parts", "", [=]() {
			ttmWithHistory(m, [=]() {
				std::lock_guard<std::recursive_mutex> l(m->dataMutex);
				for (int i = 0; i < 8; i++) m->resetPartDefaults(i);
				m->loadPool();
				m->snapshotPool();
			});
		}));
		} catch (...) {
		// Never throw into Rack menu building (RackAccess catches exceptions).
	}
}
};

Model* modelTropicTransformM = createModel<TropicTransformM, TropicTransformMWidget>("TropicTransformM");
