# KytyPS5 BC250 — planejamento

Versão própria do emulador KytyPS5-Native para a BC-250, juntando o melhor de dois projetos:

| Projeto | O que tem de bom | Problema visto na BC (29/11) |
|---|---|---|
| **superkeka/KytyPS5-Native** (original) | imagem mais fiel, menos artefatos; melhorias de desempenho frequentes (nightly) | GTA VI cai em ~3 min (crash A, assert do RAGE) |
| **dmorazasanchez/KytyPS5-Native-beta** (fork) | GTA VI estável (37+ min sem cair), HLX FSR 4, FSR 3 frame generation, streaming do .zar, saves | artefatos na imagem, FPS 25–29 (não 30 cravado), memória quase no limite (≈300 MB livres, GTT 13,4/14 GiB) |

Licença: os dois são GPL-2.0 → o nosso também é GPL-2.0 (código aberto quando publicar, créditos aos dois).

## Onde fica

- Código e compilação: na BC, `~/projetos/kytyps5-bc250` (git local; sem GitHub por enquanto).
  - remoto `beta` = fork dmorazasanchez; remoto `upstream` = superkeka.
  - ramo `main` = nosso.
- Ferramentas de compilação (cmake/ninja) num ambiente do usuário: `~/.local/share/kytyps5-bc250-tools` (nada instalado no sistema).
- Este planejamento e o diário: `D:\Claude Agentes\BC 250\kytyps5-bc250\`.

## Prioridades (nesta ordem)

1. **Estabilidade:** não crashar, não estourar memória. 30 FPS estáveis no GTA VI (o do console).
2. **Fidelidade:** imagem igual ao console, sem artefatos, sem stutter, texturas carregando no tempo certo.
3. **Desempenho:** FSR 4 / upscaler / frame generation para passar de 30, meta 60 FPS.
4. **Economia:** menos CPU, menos GPU, menos memória, sem perder nada.

## Versões

### 0.1 — base unificada (em andamento, 29/11)
- Base: ramo `integration/superkeka-20261129` do fork (fork Beta 11 + original main + quase todo o dev até f297b8d).
- Por cima, do original: `6db5531` (pad em replay), `7d226f9` (área de save das filas KFD).
- **Deixados de fora** (conflito na parte de mapeamento de memória da GPU, `gemBacking.h`):
  - `48ce947`/`b2636d8` GEM_VA2 em lote — precisa do kernel 7.3 da Valve; a BC está no 7.2.9, sem ganho agora.
  - `1091faa` promoção de blocos — reavaliar na 0.2 adaptando à estrutura do fork.
- Um executável só (`kyty_emulator`), compilado com o upscaler nativo (HLX/FSR 3 FG) — tudo ligável/desligável por variável.
- Configuração inicial para a TV 1080p: **sem upscale para 4K** (o fork manda 1080p→4K e o gamescope encolhe de volta: gasta GPU e memória à toa).
- Bateria 1 (GTA VI): abre? FPS, CPU, memória, GTT, estabilidade ≥30 min, prints.

### 0.2 — artefatos e memória
- Isolar a origem dos artefatos: rodar o mesmo trecho com (a) sem upscaler e sem FG, (b) só HLX, (c) HLX + FG; comparar prints com a nightly do original.
- Memória: medir onde o fork gasta mais que o original (buffers 4K, guias da FG, cache do .zar, lookahead) e ajustar limites.
- Trazer os commits novos do original que estiverem prontos.

### 0.3 — 30 FPS cravados
- Ritmo de quadros (frame pacing) no gamescope 60 Hz; VRR se a TV suportar.
- Reavaliar o modo Pro (+1,2 GiB de orçamento ao jogo).

### 0.4+ — acima de 30
- FSR 4 de 720p→1080p e FG com ritmo correto (2× de 30 = 60 sincronizado com a TV).

## Rotina de acompanhamento dos dois projetos
- A cada sessão: `git fetch beta upstream`; listar commits novos e releases; trazer o que ajuda (cherry-pick/merge), testar, anotar no DIARIO.md.
- Nunca publicar sem o usuário mandar. Publicação futura: repositório próprio no GitHub dele (como o Nexo), GPL-2.0, créditos.

## Cuidados
- Não mexer no Kyty do Nexo nem nos atalhos estáveis; o nosso tem atalho próprio.
- GPU em 2150 MHz; 40 CUs ativas pelo bc250-cu-live-manager (o driver mostra 24, é normal).
- Os DLLs do FSR 4/HLX que o fork baixa (AMD/proprietários) **não** entram no nosso código; na publicação, documentar como obter.
