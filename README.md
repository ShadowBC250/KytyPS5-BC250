# KytyPS5 BC250

**Emulador de PS5 enxuto, feito para rodar na AMD BC-250 com CachyOS.**

Fork do [KytyPS5-Native](https://github.com/superkeka/KytyPS5-Native) (superkeka), com partes da versão Beta do dmorazasanchez e de outros forks (veja [Créditos](#créditos)).
O código foi limpo para ter um alvo só: a placa BC-250 (APU Cyan Skillfish, RDNA 2 com 40 CUs, 16 GB compartilhados) rodando CachyOS. Não há nada que impeça de compilar ou rodar em outro hardware, mas **só foi testado na BC-250**.

> 🇬🇧 English version below: [English](#english)

> ⚠️ **Versão de teste.** Feita para amigos validarem. Nenhum jogo, BIOS ou firmware acompanha o projeto: use os seus próprios dumps (pasta ou `.zar`).

---

## O que tem de diferente

| | |
|---|---|
| 🧹 **Código mais limpo** | Removidos os ramos de Windows e macOS e o DLSS/NGX (NVIDIA). Compila só para Linux, com otimização para Zen 2 (a CPU da BC-250). |
| 🖥️ **Resolução real da tela ligada por padrão** | O jogo recebe a resolução da sua TV (1080p) como um PS5 de verdade, em vez de 4K fixo. Para voltar ao 4K: `KYTY_VIDEO_OUT_REAL_RESOLUTION=0`. |
| 🎮 **Menu no jogo estilo PS5, em PT-BR** | Menu e overlay de opções traduzidos. Ajustes de imagem e nitidez (AMD CAS) dentro do jogo, sem reiniciar. |
| 📊 **Overlay de desempenho** | FPS, tempo de quadro e as opções ativas. A tabela de opções vai para o cache e não pesa no jogo. |
| 🚗 **Perfis do GTA VI** | Patch de render opcional (1080p interno com a interface em 4K), menu de cheats e destrave de 60 FPS (experimental). Fica só no GTA, escolhido por perfil. |
| 📦 **`.zar` direto** | Lê o jogo compactado com leitura antecipada e várias threads de E/S, sem precisar extrair. |
| 📈 **Ferramentas de medição** | Log de tempo de quadro (`KYTY_FRAMETIME_LOG`), medidor e rastreio de stubs (`KYTY_STUB_TRACE`). |
| 🔊 **Áudio** | Thread própria para o ACM e reverb por convolução (imports dos forks). |

## Jogos testados (BC-250, CachyOS, 1080p, ~3 min de jogo)

Comparação com o KytyPS5-Native estável (b4520f4), com as mesmas opções nos dois.

| Jogo | Nosso (FPS médio) | Native estável | Situação |
|---|---|---|---|
| God of War: Sons of Sparta | 58,7 | 59,0 | ✅ Jogável. Empate técnico. |
| Astro Bot | 59,9 | 60,0 | ✅ Jogável. Pede o sensor de movimento no começo, então use um controle. Ainda usa buffers 4K internos. |
| Demon's Souls | 60,0 | 59,9 | ✅ Jogável. Empate, com um pouco menos de quedas no nosso. |
| GTA VI (perfil E) | 30,0 | — | ✅ Jogável a 30 FPS. 1,7% dos segundos com algum quadro acima de 40 ms; CPU ~500%. |
| GTA VI (destrave 60 FPS) | ~44 | — | 🧪 Experimental, desligado por padrão. |

**Atenção à memória:** Astro Bot e Demon's Souls ocupam ~13 GB da memória da GPU (GTT). Por isso o ajuste `ttm.pages_limit` abaixo é obrigatório. Feche o navegador e outros programas antes de jogar.

## Sistema testado

- **Placa:** AMD BC-250 com 16 GB e CUs liberadas (40/40)
- **Sistema:** CachyOS, kernel `7.3.5-2-cachyos-deckify`, Mesa / RADV 26.3.1
- **Tela:** Gaming Mode (gamescope / Steam) em TV 1080p

## Instalação

### 1. Ajustes do sistema (uma vez)

**Memória da GPU (obrigatório).** Adicione à linha de comando do kernel (no CachyOS com Limine, em `/etc/default/limine`, `KERNEL_CMDLINE[default]+=`; depois rode `sudo limine-update`):

```
ttm.pages_limit=3670016
```

Isso libera ~14 GiB de GTT. Sem esse ajuste, jogos grandes travam ou fecham ao carregar.

**Opções do amdgpu (recomendado).** Crie `/etc/modprobe.d/amdgpu-bc250.conf`:

```
options amdgpu sched_policy=2 vm_update_mode=0 cwsr_enable=0
```

**Opcional (foi como testamos):**
- `zswap.enabled=1 zswap.max_pool_percent=25 zswap.compressor=lz4 systemd.zram=0` na linha do kernel
- Governador de clock da GPU (`cyan-skillfish-governor-smu`) com a GPU em 2150 MHz
- Agendador `scx_lavd` (via `scx_loader`)

Reinicie depois dos ajustes.

### 2. Instalar o emulador

Baixe o `.tar.gz` em [Releases](../../releases) e rode:

```bash
tar xf KytyPS5-BC250-*.tar.gz
cd KytyPS5-BC250-*/
./instalar.sh
```

O script copia o emulador para `~/Applications/KytyPS5-BC250/estavel`, cria a pasta de dados em `~/.local/share/KytyPS5-BC250` e instala o lançador em `~/.local/bin/ps5-bc250`.

### 3. Abrir um jogo

```bash
ps5-bc250 "/caminho/do/Jogo.zar"
```

**Atalho na Steam (Gaming Mode):** em *Adicionar um jogo que não é da Steam*, escolha qualquer programa. Depois, nas propriedades:
- **Destino:** `/home/SEU_USUARIO/.local/bin/ps5-bc250`
- **Opções de inicialização:** `"/caminho/do/Jogo.zar"` (com as aspas)

Os logs ficam em `~/.local/share/KytyPS5-BC250/logs/` (`<jogo>-ultimo.log`). Mande esse arquivo quando reportar um problema.

### Ajustes por variável (opcional)

Coloque uma por linha em `~/.config/KytyPS5-BC250/env-teste` (canal de teste) ou exporte antes de rodar.

| Variável | Efeito |
|---|---|
| `KYTY_VIDEO_OUT_REAL_RESOLUTION=0` | Volta a informar 4K ao jogo (o padrão é a resolução real) |
| `KYTY_SHARPEN=0..100` | Nitidez AMD CAS |
| `KYTY_OVERLAY_OPTIONS=0` | Esconde a tabela de opções do overlay |
| `KYTY_FRAMETIME_LOG=arquivo` | Grava o tempo de cada quadro |

## Compilar

```bash
git clone https://github.com/nexolauncher-glitch/KytyPS5-BC250
cd KytyPS5-BC250
cmake -S . -B _Build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DKYTY_BUILD_LAUNCHER=OFF
cmake --build _Build/linux --target kyty_emulator --parallel 6
```

Dependências (CachyOS / Arch): `base-devel cmake ninja clang glslang vulkan-headers libxcb`. Veja também [docs/README-beta.md](docs/README-beta.md) para as notas de compilação herdadas.

## Problemas conhecidos

- Jogos grandes usam quase toda a memória. Feche outros programas.
- Astro Bot ignora a resolução real e continua com buffers 4K.
- O destrave de 60 FPS do GTA ainda dá muitas quedas.
- Só testado na BC-250 com CachyOS.

## Créditos

Este projeto só existe graças a estes trabalhos. Estão listados apenas os de onde veio código:

- **[KytyPS5-Native](https://github.com/superkeka/KytyPS5-Native)** (superkeka): a base, incluindo a thread do ACM.
- **[Kyty](https://github.com/InoriRus/Kyty)** (InoriRus) e **[KytyPS5](https://github.com/KytyPS5/KytyPS5)**: o emulador original.
- **[KytyPS5-Native-beta](https://github.com/dmorazasanchez/KytyPS5-Native-beta)** (dmorazasanchez): Betas 1 a 11, backend da GPU, HLX/FSR e empacotamento.
- **MastaG**: `POSIX_FADV_RANDOM` na leitura do `.zar` e correções enviadas à Beta.
- **Ordspilleren** (Lasse Bjerre): leitura antecipada do zarchive e flips em até dois quadros.
- **moi952**: estado do DCC.
- **Kim Hagen**: `KYTY_FLIP_RATE`.
- **erewego**: reverb por convolução do ACM.

## Licença

GPL-2.0, a mesma do projeto original (veja [LICENSE](LICENSE)). O código-fonte completo está neste repositório.

---

<a name="english"></a>
# English

**A lean PS5 emulator built for the AMD BC-250 running CachyOS.**

This is a fork of [KytyPS5-Native](https://github.com/superkeka/KytyPS5-Native) by superkeka, with parts of dmorazasanchez's Beta and other forks (see Credits above). The code was trimmed for a single target: the BC-250 board (Cyan Skillfish APU, RDNA 2 with 40 CUs, 16 GB shared) on CachyOS. Nothing blocks other hardware, but **it has only been tested on the BC-250**.

> ⚠️ **Test build.** Shared with friends for validation. No games, BIOS or firmware are included: use your own dumps (folder or `.zar`).

**Highlights**
- Windows/macOS and DLSS/NGX code paths removed. Linux-only build, tuned for Zen 2.
- The game sees your real display resolution by default (1080p), like a real PS5. Set `KYTY_VIDEO_OUT_REAL_RESOLUTION=0` for the old fixed 4K.
- PS5-style in-game menu (Portuguese), with AMD CAS sharpening and image options.
- Performance overlay with cached options table.
- GTA VI profiles: optional render patch, cheats menu, and an experimental 60 FPS unlock.
- Direct `.zar` streaming with read-ahead and multiple I/O threads.
- Frame-time logging, a meter, and stub tracing.

**Tested** (BC-250, 1080p, ~3 min each, vs KytyPS5-Native stable). Average FPS, ours vs Native:
- God of War: Sons of Sparta: 58.7 vs 59.0
- Astro Bot: 59.9 vs 60.0
- Demon's Souls: 60.0 vs 59.9
- GTA VI (profile E): 30.0 FPS

**Setup**
1. Add `ttm.pages_limit=3670016` to the kernel command line. This is required: it gives ~14 GiB of GTT.
2. Optionally add `options amdgpu sched_policy=2 vm_update_mode=0 cwsr_enable=0` in `/etc/modprobe.d/`.
3. Download the release, run `./instalar.sh`, then run `ps5-bc250 "/path/Game.zar"`.

For Steam, set Target to `~/.local/bin/ps5-bc250` and Launch Options to the quoted `.zar` path.

**License:** GPL-2.0.
