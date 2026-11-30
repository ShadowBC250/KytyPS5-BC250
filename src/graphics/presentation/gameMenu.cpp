#include "graphics/presentation/gameMenu.h"

#include "graphics/native_gpu/nativeShadow.h"
#include "graphics/native_gpu/nativeUpscaler.h"
#include "graphics/presentation/bc250Options.h"
#include "graphics/presentation/exitVideo.h"
#include "loader/gamePatch.h"
#include "graphics/presentation/performanceOverlay.h"
#include "imgui.h"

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

void DrawGameMenu(vk::Extent2D extent) {
	const MenuState state = GetState();
	if (state.page == Page::Closed) {
		return;
	}
	const ImVec2 display(static_cast<float>(extent.width), static_cast<float>(extent.height));
	const float  scale = std::max(std::min(display.x / 1280.0f, display.y / 720.0f), 0.5f);
	ImGui::GetBackgroundDrawList()->AddRectFilled({0.0f, 0.0f}, display, IM_COL32(0, 0, 0, 170));
	ImGui::SetNextWindowPos({display.x * 0.5f, display.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    constexpr const char* hint = "X / Enter: escolher    O / Esc: voltar    PS / F10: fechar";
    ImGui::PushFont(nullptr, 17.0f * scale);
    const float hint_width = ImGui::CalcTextSize(hint).x + 2.0f * 24.0f * scale;
    ImGui::PopFont();
    ImGui::SetNextWindowSize(
        {std::max(std::min(std::max(460.0f * scale, hint_width), display.x - 32.0f), 1.0f), 0.0f},
        ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24.0f * scale, 22.0f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {12.0f * scale, 12.0f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale);
	ImGui::PushFont(nullptr, 22.0f * scale);
	constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
	                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
	                                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
	ImGui::Begin("##KytyGameMenu", nullptr, flags);
	ImGui::TextUnformatted("KytyPS5 BC250");
	ImGui::SameLine();
	ImGui::TextDisabled("%s", NativeGpu::PrimaryRendering() ? "GPU nativa (como no PS5)" : "Vulkan");
	ImGui::Separator();
	float       row_height = 44.0f * scale; // a lista de patches usa linhas menores
	auto        row        = [&](int index, const char* label, const char* value) {
        const bool selected = state.selected == index;
        const ImVec2 start  = ImGui::GetCursorScreenPos();
        const float  width  = ImGui::GetContentRegionAvail().x;
        if (selected) {
            ImGui::GetWindowDrawList()->AddRectFilled(start, {start.x + width, start.y + row_height},
                                                      IM_COL32(255, 255, 255, 40), 6.0f * scale);
        }
        const float text_y = start.y + (row_height - ImGui::GetTextLineHeight()) * 0.5f;
        ImGui::GetWindowDrawList()->AddText({start.x + 12.0f * scale, text_y}, IM_COL32(240, 240, 245, 255), label);
        if (value != nullptr) {
            const float value_width = ImGui::CalcTextSize(value).x;
            ImGui::GetWindowDrawList()->AddText({start.x + width - value_width - 12.0f * scale, text_y},
                                                IM_COL32(170, 200, 255, 255), value);
        }
        ImGui::Dummy({width, row_height});
	};
	if (state.page == Page::Main) {
		row(ItemResume, "Voltar ao jogo", nullptr);
		row(ItemMonitoring, "Monitoramento (overlay)", MonitoringLabel(PerformanceOverlayMode()));
		row(ItemUpscaling, "Imagem (FSR, geração de quadros, saída)", nullptr);
        row(ItemCheats, "Patches do jogo", nullptr);
		row(ItemExit, "Sair do jogo", nullptr);
		ImGui::Separator();
		ImGui::PushFont(nullptr, 16.0f * scale);
		for (const auto& e: Bc250Options::Current()) {
			const ImVec4 color = e.kind == Bc250Options::Kind::On      ? ImVec4(0.40f, 0.88f, 0.50f, 1.0f)
			                     : e.kind == Bc250Options::Kind::Pending ? ImVec4(1.0f, 0.72f, 0.28f, 1.0f)
			                     : e.kind == Bc250Options::Kind::Off     ? ImVec4(0.62f, 0.62f, 0.68f, 1.0f)
			                                                             : ImVec4(0.67f, 0.78f, 1.0f, 1.0f);
			ImGui::TextDisabled("%s:", e.label.c_str());
			ImGui::SameLine();
			ImGui::TextColored(color, "%s", e.value.c_str());
		}
		ImGui::PopFont();
    } else if (state.page == Page::Upscaling) {
        using namespace NativeUpscaler;
        ImGui::TextUnformatted("Imagem");
        const bool        real_next = Bc250Options::RealResolutionNext();
        const std::string out = std::string("< ") + (real_next ? "TV" : "4K") +
                                (real_next != Bc250Options::RealResolutionNow() ? " (ao reabrir)" : "") + " >";
        if (!TitleSupported()) {
            row(UpItemUpscaler, "Upscaler", "do jogo (TAA)");
            row(UpItemFrameGen, "Geração de quadros", "indisponível");
            row(UpItemSharpen, "Nitidez (CAS)", (std::string("< ") + Bc250Options::SharpnessName() + " >").c_str());
            row(UpItemOutput, "Saída de vídeo", out.c_str());
            row(UpItemBack, "Voltar", nullptr);
            ImGui::Separator();
            ImGui::PushFont(nullptr, 16.0f * scale);
            ImGui::TextWrapped("4K: o jogo usa a interface 4K (proporcional) e a imagem é reduzida para a TV. "
                               "Resolução da TV: mais leve, mas o GTA usa a interface de 1080p (botões maiores).");
            ImGui::PopFont();
        } else {
            const auto s      = CurrentSettings();
            const int  level  = s.preset == Preset::Custom ? s.level : PresetLevel(s.preset);
            const auto size   = LevelSize(level);
            const auto output = OutputSize();
            const auto target = TargetSize();
            char       ratio[160];
            const std::string up = std::string("< ") + UpscalerName(s.upscaler) + " >";
            row(UpItemUpscaler, "Upscaler", up.c_str());
            const std::string fg = std::string("< ") + FrameGenName(FrameGen()) + " >";
            row(UpItemFrameGen, "Geração de quadros", fg.c_str());
            row(UpItemSharpen, "Nitidez (CAS)", (std::string("< ") + Bc250Options::SharpnessName() + " >").c_str());
            row(UpItemOutput, "Saída de vídeo", out.c_str());
            row(UpItemBack, "Voltar", nullptr);
            ImGui::Separator();
            ImGui::PushFont(nullptr, 16.0f * scale);
            if (level >= 0 && size.first != 0 && target.first != 0 && target.first != output.first) {
                std::snprintf(ratio, sizeof(ratio), "%s: %u x %u -> %u x %u (%.2fx), scaled to %u x %u", PresetName(s.preset), size.first,
                              size.second, target.first, target.second, static_cast<double>(target.first) / size.first, output.first,
                              output.second);
            } else if (level >= 0 && size.first != 0) {
                std::snprintf(ratio, sizeof(ratio), "%s: %u x %u -> %u x %u (%.2fx)", PresetName(s.preset), size.first, size.second,
                              output.first, output.second, static_cast<double>(output.first) / size.first);
            } else {
                std::snprintf(ratio, sizeof(ratio), "%s: resolution chosen by the game -> %u x %u", PresetName(s.preset), output.first,
                              output.second);
            }
            ImGui::TextUnformatted(ratio);
            ImGui::TextWrapped("%s", Status().c_str());
            if (const std::string fg_status = FrameGenStatus(); !fg_status.empty()) {
                ImGui::TextWrapped("%s", fg_status.c_str());
            } else if (FrameGen() == FrameGenMode::Fsr3) {
                ImGui::TextWrapped("Frame generation: one interpolated frame between real frames (FSR 3.1); the game runs at half the refresh rate.");
            } else if (FrameGen() == FrameGenMode::Fsr3Dynamic) {
                ImGui::TextWrapped("Frame generation: interpolated frames (FSR 3.1) only for the refreshes the game misses; none at 60 FPS.");
            }
            if (level > 15) {
                ImGui::TextWrapped("Below 1920 x 1080 (the game's lowest built-in level) is experimental.");
            }
            if (s.output_h != 0 && s.upscaler == UpscalerKind::Game) {
                ImGui::TextWrapped("Output %dp applies to HLX; the game's FSR3 always outputs at the game's resolution.", s.output_h);
            } else if (s.output_h != 0 && level < 0) {
                ImGui::TextWrapped("Output %dp needs a fixed preset; with the game's dynamic resolution HLX outputs at the game's resolution.",
                                   s.output_h);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.72f, 0.28f, 1.0f)); // amber
            ImGui::TextWrapped("Atenção: trocar o upscaler durante o jogo o reinicia e, com pouca memória (sobretudo com geração de quadros), "
                               "pode travar a BC-250. O mais seguro é escolher antes de abrir o jogo.");
            ImGui::PopStyleColor();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Esquerda / Direita: troca a opção. Upscaler e geração de quadros valem no próximo quadro; a saída de vídeo no próximo início.");
            ImGui::PopStyleColor();
            ImGui::PopFont();
        }
    } else if (state.page == Page::Cheats) {
        ImGui::TextUnformatted("Patches do jogo");
        const auto cheats = Loader::GamePatch::ListCheats();
        if (cheats.empty())
            ImGui::TextDisabled("%s", Loader::GamePatch::CheatStatus().c_str());
        // Mais patches do que cabem na tela: só as linhas que cabem, a janela segue a seleção e uma barra à direita
        // mostra a posição (rolagem trazida do fork MastaG, 69ca7b76).
        const int   total   = static_cast<int>(cheats.size()) + 1; // os patches e Voltar
        row_height          = 34.0f * scale;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {12.0f * scale, 4.0f * scale});
        ImGui::PushFont(nullptr, 19.0f * scale);
        const float spacing = 4.0f * scale;
        const float fixed   = 290.0f * scale;
        const int   fit     = std::max(3, static_cast<int>((display.y * 0.92f - fixed) / (row_height + spacing)));
        const int   shown   = std::min(total, fit);
        static int  first   = 0;
        if (state.selected < first) first = state.selected;
        if (state.selected >= first + shown) first = state.selected - shown + 1;
        first = std::clamp(first, 0, total - shown);
        ImGui::PushFont(nullptr, 16.0f * scale);
        if (first > 0)
            ImGui::TextDisabled("^ mais %d acima", first);
        ImGui::PopFont();
        const float list_top = ImGui::GetCursorScreenPos().y;
        for (int index = first; index < first + shown; ++index) {
            if (index == total - 1) {
                row(index, "Voltar", nullptr);
                continue;
            }
            const auto& c = cheats[static_cast<size_t>(index)];
            // Applied is what is running; enabled is saved for the next launch.
            std::string value;
            if (c.applied != c.enabled) {
                value = c.enabled ? "LIGADO (próximo início)" : "DESLIGADO (próximo início)";
            } else if (c.live) {
                value = c.enabled ? "LIGADO" : "DESLIGADO";
            } else {
                value = c.applied ? "LIGADO" : "DESLIGADO";
            }
            row(index, c.name.c_str(), value.c_str());
        }
        const float list_bottom = ImGui::GetCursorScreenPos().y - spacing;
        if (shown < total) {
            const float x     = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - 12.0f * scale;
            const float track = list_bottom - list_top;
            const float thumb = std::max(track * static_cast<float>(shown) / static_cast<float>(total), 12.0f * scale);
            const float y     = list_top + (track - thumb) * static_cast<float>(first) / static_cast<float>(total - shown);
            auto*       draw  = ImGui::GetWindowDrawList();
            draw->AddRectFilled({x - 2.0f * scale, list_top}, {x + 2.0f * scale, list_bottom}, IM_COL32(255, 255, 255, 30),
                                2.0f * scale);
            draw->AddRectFilled({x - 3.0f * scale, y}, {x + 3.0f * scale, y + thumb}, IM_COL32(170, 200, 255, 200), 3.0f * scale);
        }
        ImGui::PushFont(nullptr, 16.0f * scale);
        if (first + shown < total)
            ImGui::TextDisabled("v mais %d abaixo", total - first - shown);
        ImGui::PopFont();
        ImGui::PopFont();
        ImGui::PopStyleVar();
        ImGui::Separator();
        ImGui::PushFont(nullptr, 16.0f * scale);
        const auto message = CheatMessage();
        if (!message.empty())
            ImGui::TextWrapped("%s", message.c_str());
        else
            ImGui::TextWrapped("LIVE: safe one-byte patch only. Code hooks require game restart.");
        ImGui::PopFont();
	} else {
		ImGui::TextUnformatted("Sair do jogo?");
		ImGui::TextDisabled("O progresso que o jogo não salvou será perdido.");
		row(ConfirmExitGame, "Sair do jogo", nullptr);
		row(ConfirmCancel, "Cancelar", nullptr);
	}
	ImGui::Separator();
	ImGui::PushFont(nullptr, 17.0f * scale);
	ImGui::TextDisabled("%s", hint);
	ImGui::PopFont();
	ImGui::End();
	ImGui::PopFont();
	ImGui::PopStyleVar(3);
}

} // namespace Libs::Graphics
