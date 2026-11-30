#include "graphics/presentation/gameMenu.h"

#include "graphics/native_gpu/nativeShadow.h"
#include "graphics/native_gpu/nativeUpscaler.h"
#include "graphics/presentation/bc250Options.h"
#include "graphics/presentation/exitVideo.h"
#include "loader/gamePatch.h"
#include "graphics/presentation/performanceOverlay.h"
#include "imgui.h"

#include <vector>
#include <cmath>
#include <cfloat>
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <string>

namespace Libs::Graphics {

namespace {

enum class Page : uint8_t { Closed, Main, Cheats, Upscaling, ConfirmExit };

enum MainItem : int { ItemResume, ItemMonitoring, ItemUpscaling, ItemCheats, ItemExit, MainItemCount };
enum UpscalingItem : int { UpItemUpscaler, UpItemFrameGen, UpItemSharpen, UpItemOutput, UpItemBack, UpItemCount }; // resolution/preset: per-game settings, before launch
enum ConfirmItem : int { ConfirmExitGame, ConfirmCancel, ConfirmItemCount };

struct MenuState {
	Page page     = Page::Closed;
	int  selected = 0;
};

std::mutex            g_mutex;
MenuState             g_state;
std::atomic<bool>     g_open {false};
std::atomic<uint64_t> g_revision {0};
std::string g_cheat_message;

// Window thread only: Share and Options held, for the combination.
bool g_back_down  = false;
bool g_start_down = false;

MenuState GetState() {
	std::scoped_lock lock(g_mutex);
	return g_state;
}

void SetState(MenuState state) {
	{
		std::scoped_lock lock(g_mutex);
		g_state = state;
	}
	g_open.store(state.page != Page::Closed, std::memory_order_release);
	g_revision.fetch_add(1, std::memory_order_acq_rel);
}

int ItemCount(Page page) {
    if (page == Page::Upscaling) {
        return static_cast<int>(UpItemCount);
    }
    if (page == Page::Cheats) {
        return static_cast<int>(Loader::GamePatch::ListCheats().size()) + 1; // Back
    }
    return page == Page::ConfirmExit ? static_cast<int>(ConfirmItemCount) :
                                      static_cast<int>(MainItemCount);
}

std::string CheatMessage() {
    std::scoped_lock lock(g_mutex);
    return g_cheat_message;
}
void SetCheatMessage(std::string message) {
    {
        std::scoped_lock lock(g_mutex);
        g_cheat_message = std::move(message);
    }
    g_revision.fetch_add(1, std::memory_order_acq_rel);
}

const char* MonitoringLabel(int mode) {
	switch (mode) {
		case 1: return "FPS";
		case 2: return "Detalhado";
		default: return "Desligado";
	}
}

void StepMonitoring(int step) {
	SetPerformanceOverlayMode((PerformanceOverlayMode() + step + 3) % 3);
	g_revision.fetch_add(1, std::memory_order_acq_rel);
}

// Upscaling page: the upscaler switches live (next frame). Resolution and preset come from the game's settings in
// the launcher, because the title sizes its frame for them.
void StepUpscaling(int item, int step) {
	using namespace NativeUpscaler;
	if (item == UpItemSharpen) { // ao vivo: o próximo quadro já sai com a nova nitidez
		Bc250Options::StepSharpness(step);
		g_revision.fetch_add(1, std::memory_order_acq_rel);
		return;
	}
	if (item == UpItemOutput) { // vale no próximo início: o jogo escolhe a interface pela saída que vê ao abrir
		Bc250Options::SetRealResolutionNext(!Bc250Options::RealResolutionNext());
		g_revision.fetch_add(1, std::memory_order_acq_rel);
		return;
	}
	if (!TitleSupported()) {
		return;
	}
	if (item == UpItemFrameGen) { // Off <-> FSR 3 (2x), live: the next flip
		// (Dynamic uses the same memory as 2x and is not offered: development only, KYTY_FRAMEGEN=fsr3_dynamic.)
		const int n = FrameGen() == FrameGenMode::Fsr3Dynamic ? static_cast<int>(FrameGenMode::Count) : static_cast<int>(FrameGenMode::Fsr3Dynamic);
		SetFrameGen(static_cast<FrameGenMode>((static_cast<int>(FrameGen()) + (step < 0 ? n - 1 : 1)) % n));
		g_revision.fetch_add(1, std::memory_order_acq_rel);
		return;
	}
	if (item != UpItemUpscaler) {
		return;
	}
	auto s     = CurrentSettings();
	const int n = static_cast<int>(UpscalerKind::Count); // Game FSR3 <-> HLX FSR 4
	s.upscaler  = static_cast<UpscalerKind>((static_cast<int>(s.upscaler) + (step < 0 ? n - 1 : 1)) % n);
	ApplySettings(s);
	g_revision.fetch_add(1, std::memory_order_acq_rel);
}

void LeaveGame() {
	SDL_Event quit {};
	quit.type = SDL_EVENT_QUIT;
	SDL_PushEvent(&quit);
}

void Activate(const MenuState& state) {
	if (state.page == Page::Main) {
		switch (state.selected) {
			case ItemResume: SetState({}); break;
			case ItemMonitoring: StepMonitoring(1); break;
			case ItemUpscaling: SetState({Page::Upscaling, 0}); break;
            case ItemCheats:
                SetCheatMessage("");
                SetState({Page::Cheats, 0});
                break;
			case ItemExit: SetState({Page::ConfirmExit, ConfirmExitGame}); break;
			default: break;
		}
		return;
	}
    if (state.page == Page::Upscaling) {
        if (state.selected == UpItemBack) {
            SetState({Page::Main, ItemUpscaling});
        } else {
            StepUpscaling(state.selected, 1);
        }
        return;
    }
    if (state.page == Page::Cheats) {
        const auto cheats = Loader::GamePatch::ListCheats();
        if (state.selected < static_cast<int>(cheats.size())) {
            const auto result = Loader::GamePatch::ToggleCheat(static_cast<size_t>(state.selected));
            SetCheatMessage(result.message);
        } else {
            SetState({Page::Main, ItemCheats});
        }
        return;
    }
	if (state.selected == ConfirmExitGame) {
		SetState({});
        MarkUserExit();
        LeaveGame();
	} else {
		SetState({Page::Main, ItemExit});
	}
}

void Back(const MenuState& state) {
    if (state.page == Page::Upscaling) {
        SetState({Page::Main, ItemUpscaling});
        return;
    }
    if (state.page == Page::Cheats) {
        SetState({Page::Main, ItemCheats});
    } else {
	    SetState(state.page == Page::ConfirmExit ? MenuState {Page::Main, ItemExit} : MenuState {});
    }
}

// Navigation shared by the gamepad and the keyboard. True when the menu took the input.
bool Navigate(int up_down, int left_right, bool accept, bool back) {
	MenuState state = GetState();
	if (state.page == Page::Closed) {
		return false;
	}
	if (up_down != 0) {
		const int count = ItemCount(state.page);
		state.selected  = (state.selected + up_down + count) % count;
		SetState(state);
	} else if (left_right != 0 && state.page == Page::Main && state.selected == ItemMonitoring) {
		StepMonitoring(left_right);
	} else if (left_right != 0 && state.page == Page::Upscaling) {
		StepUpscaling(state.selected, left_right);
	} else if (accept) {
		Activate(state);
	} else if (back) {
		Back(state);
	}
	return true;
}

} // namespace

bool ProcessGameMenuInput(const SDL_Event& event) {
	if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
		const bool down   = event.gbutton.down;
		const auto button = static_cast<SDL_GamepadButton>(event.gbutton.button);
		if (button == SDL_GAMEPAD_BUTTON_BACK) {
			g_back_down = down;
		} else if (button == SDL_GAMEPAD_BUTTON_START) {
			g_start_down = down;
		}
		if (!down) {
			return false; // releases go on to the game: nothing stays held there
		}
		const bool combination = (button == SDL_GAMEPAD_BUTTON_BACK && g_start_down) ||
		                         (button == SDL_GAMEPAD_BUTTON_START && g_back_down);
		if (button == SDL_GAMEPAD_BUTTON_GUIDE || combination) {
			SetState(GameMenuOpen() ? MenuState {} : MenuState {Page::Main, ItemResume});
			return true;
		}
		switch (button) {
			case SDL_GAMEPAD_BUTTON_DPAD_UP: return Navigate(-1, 0, false, false);
			case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return Navigate(1, 0, false, false);
			case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Navigate(0, -1, false, false);
			case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Navigate(0, 1, false, false);
			case SDL_GAMEPAD_BUTTON_SOUTH: return Navigate(0, 0, true, false);
			case SDL_GAMEPAD_BUTTON_EAST: return Navigate(0, 0, false, true);
			default: return GameMenuOpen();
		}
	}
	if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
		return GameMenuOpen();
	}
	// A key the menu took on its way down is the menu's on its way up too: the game must not see a lone release
	// (Yotei opened its own pause menu from the Enter/arrow releases of a menu session).
	static std::array<bool, SDL_SCANCODE_COUNT> taken {};
	if (event.type == SDL_EVENT_KEY_UP && event.key.scancode < SDL_SCANCODE_COUNT && taken[event.key.scancode]) {
		taken[event.key.scancode] = false;
		return true;
	}
	if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode < SDL_SCANCODE_COUNT &&
	    (event.key.key == SDLK_F10 || GameMenuOpen())) {
		taken[event.key.scancode] = true;
	}
	if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F10) {
		if (!event.key.repeat) {
			SetState(GameMenuOpen() ? MenuState {} : MenuState {Page::Main, ItemResume});
		}
		return true;
	}
	if (event.type == SDL_EVENT_KEY_DOWN && GameMenuOpen()) {
		switch (event.key.key) {
			case SDLK_UP: return Navigate(-1, 0, false, false);
			case SDLK_DOWN: return Navigate(1, 0, false, false);
			case SDLK_LEFT: return Navigate(0, -1, false, false);
			case SDLK_RIGHT: return Navigate(0, 1, false, false);
			case SDLK_RETURN:
			case SDLK_KP_ENTER: return Navigate(0, 0, true, false);
			case SDLK_ESCAPE:
			case SDLK_BACKSPACE: return Navigate(0, 0, false, true);
			default: return true;
		}
	}
	return false;
}

bool GameMenuOpen() noexcept {
	return g_open.load(std::memory_order_acquire);
}

uint64_t GameMenuRevision() noexcept {
	return g_revision.load(std::memory_order_acquire);
}

// ---- KytyPS5 BC250: desenho do menu, inspirado na interface do PS5 (cartões, destaque azul, chaves liga/desliga) ----
namespace {

ImFont* g_font_regular = nullptr;
ImFont* g_font_bold    = nullptr;

enum class Icon { None, Play, Chart, Image, Puzzle, Power, Back, Sparkle, Monitor, Frames, Expand, Dot };

struct Card {
	int         index = 0;
	std::string label;
	std::string desc;
	std::string value;      // texto à direita
	int         toggle = -1; // -1: sem chave; 0 desligada; 1 ligada
	bool        pending = false; // vale ao reabrir o jogo
	bool        stepper = false; // < valor >
	bool        submenu = false; // abre outra página
	bool        danger  = false;
	bool        child   = false; // item que depende de outro (cheats com ">")
	Icon        icon    = Icon::None;
};

ImFont* Regular() {
	return g_font_regular != nullptr ? g_font_regular : ImGui::GetFont();
}
ImFont* Bold() {
	return g_font_bold != nullptr ? g_font_bold : Regular();
}
ImVec2 Measure(ImFont* font, float size, const char* text, float wrap = 0.0f) {
	return font->CalcTextSizeA(size, FLT_MAX, wrap, text);
}

void DrawIcon(ImDrawList* d, Icon icon, ImVec2 c, float r, ImU32 col, float s) {
	const float t = 2.0f * s;
	switch (icon) {
		case Icon::Play:
			d->AddTriangleFilled({c.x - r * 0.35f, c.y - r * 0.5f}, {c.x - r * 0.35f, c.y + r * 0.5f}, {c.x + r * 0.55f, c.y}, col);
			break;
		case Icon::Chart:
			for (int i = 0; i < 3; ++i) {
				const float h = r * (0.45f + 0.3f * static_cast<float>(i));
				const float x = c.x - r * 0.55f + static_cast<float>(i) * r * 0.42f;
				d->AddRectFilled({x, c.y + r * 0.55f - h}, {x + r * 0.28f, c.y + r * 0.55f}, col, 1.5f * s);
			}
			break;
		case Icon::Image:
			d->AddRect({c.x - r * 0.6f, c.y - r * 0.45f}, {c.x + r * 0.6f, c.y + r * 0.45f}, col, 3.0f * s, 0, t);
			d->AddTriangleFilled({c.x - r * 0.45f, c.y + r * 0.35f}, {c.x - r * 0.1f, c.y - r * 0.1f}, {c.x + r * 0.2f, c.y + r * 0.35f}, col);
			d->AddCircleFilled({c.x + r * 0.28f, c.y - r * 0.15f}, r * 0.12f, col);
			break;
		case Icon::Puzzle:
			for (int i = 0; i < 4; ++i) {
				const float x = c.x + ((i & 1) != 0 ? r * 0.08f : -r * 0.55f);
				const float y = c.y + ((i & 2) != 0 ? r * 0.08f : -r * 0.55f);
				d->AddRectFilled({x, y}, {x + r * 0.47f, y + r * 0.47f}, col, 2.5f * s);
			}
			break;
		case Icon::Power:
			d->PathArcTo(c, r * 0.5f, -1.05f, 4.19f, 24);
			d->PathStroke(col, 0, t);
			d->AddLine({c.x, c.y - r * 0.62f}, {c.x, c.y - r * 0.05f}, col, t);
			break;
		case Icon::Back:
			d->AddLine({c.x + r * 0.2f, c.y - r * 0.4f}, {c.x - r * 0.2f, c.y}, col, t * 1.2f);
			d->AddLine({c.x - r * 0.2f, c.y}, {c.x + r * 0.2f, c.y + r * 0.4f}, col, t * 1.2f);
			break;
		case Icon::Sparkle:
			d->AddQuadFilled({c.x, c.y - r * 0.6f}, {c.x + r * 0.18f, c.y}, {c.x, c.y + r * 0.6f}, {c.x - r * 0.18f, c.y}, col);
			d->AddQuadFilled({c.x - r * 0.6f, c.y}, {c.x, c.y - r * 0.18f}, {c.x + r * 0.6f, c.y}, {c.x, c.y + r * 0.18f}, col);
			break;
		case Icon::Monitor:
			d->AddRect({c.x - r * 0.6f, c.y - r * 0.45f}, {c.x + r * 0.6f, c.y + r * 0.25f}, col, 2.5f * s, 0, t);
			d->AddLine({c.x, c.y + r * 0.25f}, {c.x, c.y + r * 0.5f}, col, t);
			d->AddLine({c.x - r * 0.3f, c.y + r * 0.52f}, {c.x + r * 0.3f, c.y + r * 0.52f}, col, t);
			break;
		case Icon::Frames:
			d->AddRect({c.x - r * 0.6f, c.y - r * 0.35f}, {c.x + r * 0.15f, c.y + r * 0.4f}, col, 2.5f * s, 0, t);
			d->AddRectFilled({c.x - r * 0.15f, c.y - r * 0.5f}, {c.x + r * 0.6f, c.y + r * 0.25f}, col, 2.5f * s);
			break;
		case Icon::Expand:
			d->AddLine({c.x - r * 0.55f, c.y - r * 0.15f}, {c.x - r * 0.55f, c.y - r * 0.55f}, col, t);
			d->AddLine({c.x - r * 0.55f, c.y - r * 0.55f}, {c.x - r * 0.15f, c.y - r * 0.55f}, col, t);
			d->AddLine({c.x + r * 0.55f, c.y + r * 0.15f}, {c.x + r * 0.55f, c.y + r * 0.55f}, col, t);
			d->AddLine({c.x + r * 0.55f, c.y + r * 0.55f}, {c.x + r * 0.15f, c.y + r * 0.55f}, col, t);
			d->AddLine({c.x - r * 0.4f, c.y - r * 0.4f}, {c.x + r * 0.4f, c.y + r * 0.4f}, col, t);
			break;
		case Icon::Dot: d->AddCircleFilled(c, r * 0.18f, col); break;
		case Icon::None: break;
	}
}

// Chave liga/desliga no estilo dos ajustes do PS5.
void DrawToggle(ImDrawList* d, ImVec2 right_center, bool on, bool pending, float s) {
	const float w = 44.0f * s, h = 24.0f * s;
	const ImVec2 a {right_center.x - w, right_center.y - h * 0.5f};
	const ImVec2 b {right_center.x, right_center.y + h * 0.5f};
	d->AddRectFilled(a, b, on ? IM_COL32(32, 190, 120, 255) : IM_COL32(255, 255, 255, 46), h * 0.5f);
	if (pending) {
		d->AddRect(a, b, IM_COL32(255, 184, 72, 255), h * 0.5f, 0, 2.0f * s);
	}
	const float knob = h * 0.5f - 3.0f * s;
	d->AddCircleFilled({on ? b.x - h * 0.5f : a.x + h * 0.5f, right_center.y}, knob, IM_COL32(250, 250, 252, 255), 24);
}

void DrawButtonGlyph(ImDrawList* d, ImVec2 c, float r, int kind, float s) { // 0 cruz, 1 círculo
	d->AddCircle(c, r, IM_COL32(255, 255, 255, 90), 24, 1.5f * s);
	if (kind == 0) {
		const ImU32 col = IM_COL32(130, 170, 255, 255);
		d->AddLine({c.x - r * 0.45f, c.y - r * 0.45f}, {c.x + r * 0.45f, c.y + r * 0.45f}, col, 2.0f * s);
		d->AddLine({c.x + r * 0.45f, c.y - r * 0.45f}, {c.x - r * 0.45f, c.y + r * 0.45f}, col, 2.0f * s);
	} else {
		d->AddCircle(c, r * 0.5f, IM_COL32(255, 110, 120, 255), 24, 2.0f * s);
	}
}

ImU32 KindColor(Bc250Options::Kind kind) {
	switch (kind) {
		case Bc250Options::Kind::On: return IM_COL32(60, 210, 130, 255);
		case Bc250Options::Kind::Pending: return IM_COL32(255, 184, 72, 255);
		case Bc250Options::Kind::Off: return IM_COL32(150, 152, 165, 255);
		default: return IM_COL32(120, 170, 255, 255);
	}
}

} // namespace

void LoadGameMenuFonts() {
	const char* base = SDL_GetBasePath();
	if (base == nullptr) {
		return;
	}
	auto&      io  = ImGui::GetIO();
	const auto dir = std::string(base) + "assets/fonts/";
	ImFontConfig config;
	config.Flags = ImFontFlags_NoLoadError;
	g_font_regular = io.Fonts->AddFontFromFileTTF((dir + "NotoSans-Regular.ttf").c_str(), 0.0f, &config);
	g_font_bold    = io.Fonts->AddFontFromFileTTF((dir + "NotoSans-Bold.ttf").c_str(), 0.0f, &config);
}

void DrawGameMenu(vk::Extent2D extent) {
	const MenuState state = GetState();
	if (state.page == Page::Closed) {
		return;
	}
	using namespace NativeUpscaler;
	const ImVec2 display(static_cast<float>(extent.width), static_cast<float>(extent.height));
	const float  s = std::max(std::min(display.x / 1280.0f, display.y / 720.0f), 0.5f);

	// --- o conteúdo da página ---
	std::vector<Card> cards;
	std::string       title, note;
	ImU32             note_color = IM_COL32(150, 155, 172, 255);
	bool              show_status = false;
	bool              compact     = false;
	if (state.page == Page::Main) {
		title = "Menu rápido";
		int active = 0;
		for (const auto& c: Loader::GamePatch::ListCheats()) {
			active += c.enabled ? 1 : 0;
		}
		cards.push_back({ItemResume, "Voltar ao jogo", "Fecha este menu", "", -1, false, false, false, false, false, Icon::Play});
		cards.push_back({ItemMonitoring, "Monitoramento", "FPS e uso do sistema na tela (F2)",
		                 MonitoringLabel(PerformanceOverlayMode()), -1, false, true, false, false, false, Icon::Chart});
		cards.push_back({ItemUpscaling, "Imagem", "Nitidez, saída de vídeo, upscaler e geração de quadros", "", -1, false,
		                 false, true, false, false, Icon::Image});
		cards.push_back({ItemCheats, "Patches do jogo", "Destrave de FPS e cheats",
		                 active > 0 ? std::to_string(active) + (active == 1 ? " ligado" : " ligados") : "", -1, false, false, true,
		                 false, false, Icon::Puzzle});
		cards.push_back({ItemExit, "Sair do jogo", "Fecha o jogo e volta para a Steam", "", -1, false, false, false, true, false,
		                 Icon::Power});
		show_status = true;
	} else if (state.page == Page::Upscaling) {
		title                = "Imagem";
		const bool real_now  = Bc250Options::RealResolutionNow();
		const bool real_next = Bc250Options::RealResolutionNext();
		const bool supported = TitleSupported();
		cards.push_back({UpItemUpscaler, "Upscaler", "Quem amplia a imagem para a saída",
		                 supported ? UpscalerName(CurrentSettings().upscaler) : "do jogo (TAA)", -1, false, supported, false,
		                 false, false, Icon::Expand});
		cards.push_back({UpItemFrameGen, "Geração de quadros", "Quadros intermediários (FSR 3)",
		                 supported ? FrameGenName(FrameGen()) : "indisponível", -1, false, supported, false, false, false,
		                 Icon::Frames});
		cards.push_back({UpItemSharpen, "Nitidez", "Contraste adaptativo (CAS) na saída, vale na hora",
		                 Bc250Options::SharpnessName(), -1, false, true, false, false, false, Icon::Sparkle});
		cards.push_back({UpItemOutput, "Saída de vídeo", "4K mantém a interface do GTA proporcional",
		                 real_next ? "TV (1080p)" : "4K", -1, real_next != real_now, true, false, false, false, Icon::Monitor});
		cards.push_back({UpItemBack, "Voltar", "", "", -1, false, false, false, false, false, Icon::Back});
		if (supported) {
			note = Status();
			if (const std::string fg_status = FrameGenStatus(); !fg_status.empty()) {
				note += "\n" + fg_status;
			}
		} else {
			note = "Esquerda / Direita troca a opção. A saída de vídeo vale ao reabrir o jogo; "
			       "com TV (1080p) o GTA usa a interface de 1080p (botões maiores).";
		}
	} else if (state.page == Page::Cheats) {
		title         = "Patches do jogo";
		compact       = true;
		const auto cheats = Loader::GamePatch::ListCheats();
		for (size_t i = 0; i < cheats.size(); ++i) {
			const auto& c = cheats[i];
			Card        card;
			card.index   = static_cast<int>(i);
			card.child   = c.name.rfind("  > ", 0) == 0;
			card.label   = card.child ? c.name.substr(4) : c.name;
			card.toggle  = c.enabled ? 1 : 0;
			card.pending = c.applied != c.enabled;
			card.value   = card.pending ? "ao reabrir" : "";
			card.icon    = card.child ? Icon::Dot : Icon::None;
			cards.push_back(card);
		}
		cards.push_back({static_cast<int>(cheats.size()), "Voltar", "", "", -1, false, false, false, false, false, Icon::Back});
		note = CheatMessage();
		if (note.empty()) {
			note = cheats.empty() ? Loader::GamePatch::CheatStatus()
			                      : "Os patches de código valem ao reabrir o jogo; trocas de 1 byte valem na hora.";
		}
	} else {
		title = "Sair do jogo?";
		note  = "O progresso que o jogo não salvou será perdido.";
		note_color = IM_COL32(255, 184, 72, 255);
		cards.push_back({ConfirmExitGame, "Sair do jogo", "", "", -1, false, false, false, true, false, Icon::Power});
		cards.push_back({ConfirmCancel, "Cancelar", "", "", -1, false, false, false, false, false, Icon::Back});
	}

	// --- medidas ---
	const float panel_w  = std::min(640.0f * s, display.x - 40.0f * s);
	const float pad      = 26.0f * s;
	const float card_h   = compact ? 44.0f * s : 56.0f * s;
	const float gap      = compact ? 6.0f * s : 8.0f * s;
	const float header_h = 74.0f * s;
	const float footer_h = 50.0f * s;
	const float inner_w  = panel_w - 2.0f * pad;
	const float note_h   = note.empty() ? 0.0f : Measure(Regular(), 15.0f * s, note.c_str(), inner_w).y + 14.0f * s;
	const auto  status   = show_status ? Bc250Options::Current() : std::vector<Bc250Options::Entry> {};
	const float chip_h   = 26.0f * s;
	const float status_h = status.empty() ? 0.0f : 34.0f * s + std::ceil(status.size() / 2.0f) * (chip_h + 6.0f * s);
	const float max_h    = display.y * 0.92f;
	const float fixed_h  = header_h + footer_h + note_h + status_h + 2.0f * pad;
	const int   fit      = std::max(3, static_cast<int>((max_h - fixed_h) / (card_h + gap)));
	const int   total    = static_cast<int>(cards.size());
	const int   shown    = std::min(total, fit);
	static int  first    = 0;
	if (state.selected < first) first = state.selected;
	if (state.selected >= first + shown) first = state.selected - shown + 1;
	first = std::clamp(first, 0, std::max(0, total - shown));
	const float list_h  = static_cast<float>(shown) * (card_h + gap) - gap;
	const float panel_h = fixed_h + list_h;
	const ImVec2 p0 {(display.x - panel_w) * 0.5f, (display.y - panel_h) * 0.5f};
	const ImVec2 p1 {p0.x + panel_w, p0.y + panel_h};

	// --- fundo ---
	auto* bg = ImGui::GetBackgroundDrawList();
	bg->AddRectFilledMultiColor({0, 0}, display, IM_COL32(4, 10, 30, 150), IM_COL32(4, 10, 30, 150), IM_COL32(0, 0, 0, 215),
	                            IM_COL32(0, 0, 0, 215));
	ImGui::SetNextWindowPos({0, 0}, ImGuiCond_Always);
	ImGui::SetNextWindowSize(display, ImGuiCond_Always);
	constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
	                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
	ImGui::Begin("##KytyGameMenu", nullptr, flags);
	auto* d = ImGui::GetWindowDrawList();

	// painel com sombra
	for (int i = 3; i >= 1; --i) {
		const float g = static_cast<float>(i) * 6.0f * s;
		d->AddRectFilled({p0.x - g, p0.y - g + 4.0f * s}, {p1.x + g, p1.y + g + 4.0f * s}, IM_COL32(0, 0, 0, 30), 22.0f * s + g);
	}
	d->AddRectFilled(p0, p1, IM_COL32(18, 21, 30, 242), 22.0f * s);
	d->AddRect(p0, p1, IM_COL32(255, 255, 255, 24), 22.0f * s, 0, 1.0f * s);

	// cabeçalho
	float y = p0.y + pad;
	d->AddCircleFilled({p0.x + pad + 5.0f * s, y + 9.0f * s}, 4.0f * s, IM_COL32(0, 112, 224, 255));
	const std::string brand = std::string("KYTYPS5 BC250   ·   ") + (NativeGpu::PrimaryRendering() ? "GPU NATIVA" : "VULKAN");
	d->AddText(Bold(), 13.0f * s, {p0.x + pad + 16.0f * s, y}, IM_COL32(150, 160, 185, 255), brand.c_str());
	d->AddText(Bold(), 30.0f * s, {p0.x + pad, y + 22.0f * s}, IM_COL32(255, 255, 255, 255), title.c_str());
	y = p0.y + pad + header_h;

	// cartões
	if (first > 0) {
		const ImVec2 c {p0.x + panel_w * 0.5f, y - 10.0f * s};
		d->AddTriangleFilled({c.x - 6.0f * s, c.y + 3.0f * s}, {c.x + 6.0f * s, c.y + 3.0f * s}, {c.x, c.y - 4.0f * s},
		                     IM_COL32(255, 255, 255, 110));
	}
	const float list_top = y;
	for (int k = first; k < first + shown; ++k) {
		const Card&  c   = cards[static_cast<size_t>(k)];
		const bool   sel = state.selected == c.index;
		const ImVec2 a {p0.x + pad + (c.child ? 18.0f * s : 0.0f), y};
		const ImVec2 b {p0.x + pad + inner_w, y + card_h};
		const float  rr  = 12.0f * s;
		if (sel) {
			const ImU32 fill = c.danger ? IM_COL32(200, 50, 70, 240) : IM_COL32(0, 102, 214, 240);
			d->AddRect({a.x - 3.0f * s, a.y - 3.0f * s}, {b.x + 3.0f * s, b.y + 3.0f * s}, IM_COL32(120, 180, 255, 70), rr + 3.0f * s,
			           0, 4.0f * s);
			d->AddRectFilled(a, b, fill, rr);
			d->AddRect(a, b, IM_COL32(255, 255, 255, 220), rr, 0, 2.0f * s);
		} else {
			d->AddRectFilled(a, b, IM_COL32(255, 255, 255, 11), rr);
		}
		float tx = a.x + 16.0f * s;
		if (c.icon != Icon::None) {
			const float  ir = compact ? 13.0f * s : 17.0f * s;
			const ImVec2 ic {a.x + 14.0f * s + ir, a.y + card_h * 0.5f};
			if (c.icon != Icon::Dot) {
				d->AddCircleFilled(ic, ir, sel ? IM_COL32(255, 255, 255, 40) : IM_COL32(255, 255, 255, 16), 32);
			}
			DrawIcon(d, c.icon, ic, ir * 0.9f, sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(190, 200, 220, 255), s);
			tx = ic.x + ir + 14.0f * s;
		}
		const ImU32 text_col = sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(228, 231, 238, 255);
		const float label_sz = compact ? 17.0f * s : 19.0f * s;
		if (c.desc.empty() || compact) {
			d->AddText(sel ? Bold() : Regular(), label_sz, {tx, a.y + (card_h - label_sz * 1.3f) * 0.5f}, text_col, c.label.c_str());
		} else {
			d->AddText(Bold(), label_sz, {tx, a.y + 7.0f * s}, text_col, c.label.c_str());
			d->AddText(Regular(), 14.0f * s, {tx, a.y + 31.0f * s}, sel ? IM_COL32(220, 232, 255, 230) : IM_COL32(140, 146, 164, 255),
			           c.desc.c_str());
		}
		// lado direito: chave, seta de submenu ou valor com setas
		float       rx = b.x - 16.0f * s;
		const float cy = a.y + card_h * 0.5f;
		if (c.toggle >= 0) {
			DrawToggle(d, {rx, cy}, c.toggle == 1, c.pending, s);
			rx -= 56.0f * s;
		}
		if (c.submenu) {
			d->AddLine({rx - 6.0f * s, cy - 7.0f * s}, {rx, cy}, text_col, 2.2f * s);
			d->AddLine({rx, cy}, {rx - 6.0f * s, cy + 7.0f * s}, text_col, 2.2f * s);
			rx -= 18.0f * s;
		}
		if (!c.value.empty()) {
			const float  vs  = 16.0f * s;
			const ImVec2 sz  = Measure(Regular(), vs, c.value.c_str());
			const ImU32  col = c.pending ? IM_COL32(255, 184, 72, 255) : sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(150, 190, 255, 255);
			if (c.stepper) {
				const ImU32 arrow = sel ? IM_COL32(255, 255, 255, 230) : IM_COL32(255, 255, 255, 70);
				d->AddTriangleFilled({rx, cy}, {rx - 7.0f * s, cy - 6.0f * s}, {rx - 7.0f * s, cy + 6.0f * s}, arrow);
				rx -= 16.0f * s;
				d->AddText(Regular(), vs, {rx - sz.x, cy - sz.y * 0.5f}, col, c.value.c_str());
				rx -= sz.x + 9.0f * s;
				d->AddTriangleFilled({rx - 7.0f * s, cy}, {rx, cy - 6.0f * s}, {rx, cy + 6.0f * s}, arrow);
			} else {
				d->AddText(Regular(), vs, {rx - sz.x, cy - sz.y * 0.5f}, col, c.value.c_str());
			}
		}
		y += card_h + gap;
	}
	if (shown < total) { // barra de rolagem
		const float x     = p1.x - 11.0f * s;
		const float track = list_h;
		const float thumb = std::max(track * static_cast<float>(shown) / static_cast<float>(total), 16.0f * s);
		const float ty    = list_top + (track - thumb) * static_cast<float>(first) / static_cast<float>(total - shown);
		d->AddRectFilled({x - 2.0f * s, list_top}, {x + 2.0f * s, list_top + track}, IM_COL32(255, 255, 255, 22), 2.0f * s);
		d->AddRectFilled({x - 2.5f * s, ty}, {x + 2.5f * s, ty + thumb}, IM_COL32(120, 180, 255, 220), 2.5f * s);
		if (first + shown < total) {
			const ImVec2 c {p0.x + panel_w * 0.5f, y + 2.0f * s};
			d->AddTriangleFilled({c.x - 6.0f * s, c.y - 3.0f * s}, {c.x + 6.0f * s, c.y - 3.0f * s}, {c.x, c.y + 4.0f * s},
			                     IM_COL32(255, 255, 255, 110));
		}
	}
	y = list_top + list_h + 10.0f * s;

	// estado das opções (tela inicial), em chips
	if (!status.empty()) {
		d->AddText(Bold(), 13.0f * s, {p0.x + pad, y + 6.0f * s}, IM_COL32(150, 160, 185, 255), "ESTADO ATUAL");
		y += 28.0f * s;
		const float cw = (inner_w - 8.0f * s) * 0.5f;
		for (size_t i = 0; i < status.size(); ++i) {
			const auto&  e = status[i];
			const ImVec2 a {p0.x + pad + (i % 2 == 0 ? 0.0f : cw + 8.0f * s), y + static_cast<float>(i / 2) * (chip_h + 6.0f * s)};
			d->AddRectFilled(a, {a.x + cw, a.y + chip_h}, IM_COL32(255, 255, 255, 9), chip_h * 0.5f);
			d->AddCircleFilled({a.x + 14.0f * s, a.y + chip_h * 0.5f}, 4.0f * s, KindColor(e.kind));
			const float ts = 14.0f * s;
			d->AddText(Regular(), ts, {a.x + 26.0f * s, a.y + (chip_h - ts * 1.3f) * 0.5f}, IM_COL32(150, 156, 175, 255),
			           e.label.c_str());
			const ImVec2 vs = Measure(Bold(), ts, e.value.c_str());
			d->AddText(Bold(), ts, {a.x + cw - vs.x - 14.0f * s, a.y + (chip_h - ts * 1.3f) * 0.5f}, KindColor(e.kind), e.value.c_str());
		}
		y += status_h - 28.0f * s;
	}

	// nota
	if (!note.empty()) {
		d->AddText(Regular(), 15.0f * s, {p0.x + pad, y + 4.0f * s}, note_color, note.c_str(), nullptr, inner_w);
	}

	// rodapé com os botões do controle
	const float fy = p1.y - pad - 18.0f * s;
	d->AddLine({p0.x + pad, fy - 14.0f * s}, {p1.x - pad, fy - 14.0f * s}, IM_COL32(255, 255, 255, 18), 1.0f * s);
	float       fx = p0.x + pad;
	const float fs = 15.0f * s;
	const auto  hint = [&](int glyph, const char* text) {
        if (glyph >= 0) {
            DrawButtonGlyph(d, {fx + 10.0f * s, fy + 9.0f * s}, 10.0f * s, glyph, s);
            fx += 26.0f * s;
        }
        d->AddText(Regular(), fs, {fx, fy}, IM_COL32(190, 196, 212, 255), text);
        fx += Measure(Regular(), fs, text).x + 24.0f * s;
	};
	hint(0, "Escolher");
	hint(1, "Voltar");
	hint(-1, "PS / F10  Fechar");

	ImGui::End();
}

} // namespace Libs::Graphics
