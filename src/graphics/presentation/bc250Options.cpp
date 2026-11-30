#include "graphics/presentation/bc250Options.h"

#include "graphics/native_gpu/nativeUpscaler.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <sys/stat.h>

namespace Libs::Graphics::Bc250Options {

namespace {

std::mutex g_mutex;
constexpr int   SHARP_LEVELS[] = {0, 35, 60, 85};
constexpr const char* SHARP_NAMES[] = {"desligada", "leve", "média", "forte"};
std::atomic<int> g_sharp_level {-1};
int        g_real_next = -1; // -1: ainda não lido

bool EnvOn(const char* name) {
	const char* v = std::getenv(name);
	return v != nullptr && v[0] == '1';
}

std::string ConfigDir() {
	const char* home = std::getenv("HOME");
	return std::string(home != nullptr ? home : ".") + "/.config/KytyPS5-BC250";
}

std::string MenuFile() {
	return ConfigDir() + "/opcoes-menu";
}

// Troca uma chave de opcoes-menu e mantém as outras linhas.
void SaveKey(const std::string& key, const std::string& value) {
	mkdir(ConfigDir().c_str(), 0755);
	std::ifstream     in(MenuFile());
	std::stringstream out;
	std::string       line;
	while (std::getline(in, line)) {
		if (line.rfind(key + "=", 0) != 0 && !line.empty()) {
			out << line << '\n';
		}
	}
	out << key << '=' << value << '\n';
	in.close();
	std::ofstream(MenuFile(), std::ios::trunc) << out.str();
}

int SharpLevel() {
	int level = g_sharp_level.load(std::memory_order_acquire);
	if (level < 0) {
		const char* v = std::getenv("KYTY_SHARPEN");
		const int   n = v != nullptr ? std::atoi(v) : 0;
		level         = 0;
		for (int i = 0; i < 4; ++i) {
			if (n >= SHARP_LEVELS[i]) {
				level = i;
			}
		}
		g_sharp_level.store(level, std::memory_order_release);
	}
	return level;
}

// Lê KYTY_VIDEO_OUT_REAL_RESOLUTION do arquivo do menu; sem arquivo, vale o que está rodando.
bool ReadRealNext() {
	std::ifstream in(MenuFile());
	std::string   line;
	while (std::getline(in, line)) {
		const std::string key = "KYTY_VIDEO_OUT_REAL_RESOLUTION=";
		if (line.rfind(key, 0) == 0) {
			return line.size() > key.size() && line[key.size()] == '1';
		}
	}
	return RealResolutionNow();
}

std::string RenderValue() {
	const char* patch = std::getenv("KYTY_RENDER_PRESET_PATCH");
	if (patch == nullptr || patch[0] == '\0') {
		return "do jogo (1440p)";
	}
	if (std::strstr(patch, "native1080") != nullptr) {
		return "1080p nativo (patch)";
	}
	if (std::strstr(patch, "render-performance") != nullptr) {
		return "1080p (patch)";
	}
	const char* slash = std::strrchr(patch, '/');
	return std::string("patch ") + (slash != nullptr ? slash + 1 : patch);
}

} // namespace

bool RealResolutionNow() {
	// Padrao ligado: so "=0" desliga (igual ao videoOut).
	static const bool now = [] {
		const char* v = std::getenv("KYTY_VIDEO_OUT_REAL_RESOLUTION");
		return v == nullptr || v[0] != '0';
	}();
	return now;
}

bool RealResolutionNext() {
	std::scoped_lock lock(g_mutex);
	if (g_real_next < 0) {
		g_real_next = ReadRealNext() ? 1 : 0;
	}
	return g_real_next == 1;
}

void SetRealResolutionNext(bool on) {
	std::scoped_lock lock(g_mutex);
	g_real_next = on ? 1 : 0;
	SaveKey("KYTY_VIDEO_OUT_REAL_RESOLUTION", on ? "1" : "0");
}

int Sharpness() {
	return SHARP_LEVELS[SharpLevel()];
}

const char* SharpnessName() {
	return SHARP_NAMES[SharpLevel()];
}

void StepSharpness(int step) {
	const int level = (SharpLevel() + step + 4) % 4;
	g_sharp_level.store(level, std::memory_order_release);
	std::scoped_lock lock(g_mutex);
	SaveKey("KYTY_SHARPEN", std::to_string(SHARP_LEVELS[level]));
}

std::vector<Entry> Current() {
	std::vector<Entry> list;

	const bool real_now  = RealResolutionNow();
	const bool real_next = RealResolutionNext();
	Entry      output {"Saída de vídeo", real_now ? "TV (1080p)" : "4K", Kind::Info};
	if (real_next != real_now) {
		output.value = real_next ? "4K > TV ao reabrir" : "TV > 4K ao reabrir";
		output.kind = Kind::Pending;
	}
	list.push_back(output);

	const std::string render = RenderValue();
	list.push_back({"Render", render, render == "do jogo (1440p)" ? Kind::Info : Kind::On});

	using namespace NativeUpscaler;
	if (TitleSupported()) {
		const auto up = CurrentSettings().upscaler;
		list.push_back({"Upscaler", UpscalerName(up), up == UpscalerKind::Game ? Kind::Off : Kind::On});
	} else {
		list.push_back({"Upscaler", "do jogo (TAA)", Kind::Off});
	}
	list.push_back({"Nitidez (CAS)", SharpnessName(), Sharpness() > 0 ? Kind::On : Kind::Off});

	const auto fg = FrameGen();
	list.push_back({"Geração de quadros", fg == FrameGenMode::Off ? "desligada" : FrameGenName(fg),
	                fg == FrameGenMode::Off ? Kind::Off : Kind::On});

	const char* flip = std::getenv("KYTY_FLIP_RATE");
	if (flip != nullptr && flip[0] == '0') {
		list.push_back({"Trava de FPS", "destravada (até 60)", Kind::On});
	} else {
		list.push_back({"Trava de FPS", "30 (do jogo)", Kind::Info});
	}
	return list;
}

} // namespace Libs::Graphics::Bc250Options
