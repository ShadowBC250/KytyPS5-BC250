#ifndef EMULATOR_SRC_GRAPHICS_PRESENTATION_BC250OPTIONS_H_
#define EMULATOR_SRC_GRAPHICS_PRESENTATION_BC250OPTIONS_H_

#include <string>
#include <vector>

// KytyPS5 BC250: o estado das opções de imagem, num lugar só, para o menu do jogo e o overlay.
namespace Libs::Graphics::Bc250Options {

enum class Kind { Info, On, Off, Pending };

struct Entry {
	std::string label;  // "Saída de vídeo"
	std::string value;  // "4K (interface certa)"
	Kind        kind = Kind::Info;
};

// Tudo o que vale agora; Pending quando uma troca só vale no próximo início do jogo.
[[nodiscard]] std::vector<Entry> Current();

// Saída de vídeo informada ao jogo: false = 4K (padrão), true = resolução real da TV (experimental).
[[nodiscard]] bool RealResolutionNow();
[[nodiscard]] bool RealResolutionNext();
// Grava a escolha para o próximo início (~/.config/KytyPS5-BC250/opcoes-menu, lido pelo lançador).
void SetRealResolutionNext(bool on);

// Nitidez (CAS) na saída, 0..100; vale no próximo quadro. KYTY_SHARPEN no início, depois o menu.
[[nodiscard]] int Sharpness();
void               StepSharpness(int step); // desligada -> leve -> média -> forte
[[nodiscard]] const char* SharpnessName();

} // namespace Libs::Graphics::Bc250Options

#endif // EMULATOR_SRC_GRAPHICS_PRESENTATION_BC250OPTIONS_H_
