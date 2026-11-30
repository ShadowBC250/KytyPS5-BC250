#!/bin/bash
# GTA VI no KytyPS5 BC250 (nossa versão: fork Beta + original superkeka). Projeto: ~/projetos/kytyps5-bc250
# PERFIL (variável ou ~/.config/KytyPS5-BC250/perfil-gta): A = fiel (TAA do jogo, sem HLX/FG) | B = HLX FSR 4 saída 1440 | C = B + geração de quadros
CANAL=${CANAL:-$(cat ~/.config/KytyPS5-BC250/canal 2>/dev/null || echo estavel)}
[ "$CANAL" = teste ] || CANAL=estavel
BIN=${KYTYBC_BIN:-$HOME/Applications/KytyPS5-BC250/$CANAL/kyty_emulator}
[ -x "$BIN" ] || BIN=$HOME/Applications/KytyPS5-BC250/estavel/kyty_emulator
PERFIL=${PERFIL:-$(cat ~/.config/KytyPS5-BC250/perfil-gta 2>/dev/null || echo A)}
JOGO="/home/deck/Nexo/Jogos/PS5/GTA VI/GTA VI.zar"; [ -f "$JOGO" ] || JOGO="/home/deck/ (2)"
BETA=$HOME/Applications/KytyPS5-Beta/beta11-local      # HLX (proton + helper) e patches de render vêm do pacote Beta 11
DADOS=$HOME/.local/share/KytyPS5-BC250
LOGD=$DADOS/logs; mkdir -p "$LOGD"
LOG=$LOGD/gta6-$(date +%Y%m%d-%H%M%S)-$CANAL-$PERFIL.log; ln -sfn "$LOG" "$LOGD/gta6-ultimo.log"
# Estabilidade do fork (streaming do .zar, AMM, mapeamento da GPU) — valem para todos os perfis
export KYTY_APR_HOST_ARCHIVE=1 KYTY_APR_ARCHIVE_CACHE=1 KYTY_APR_LOOKAHEAD=4 \
  KYTY_AMM_SKIP_RESERVED_UNMAP=1 KYTY_AMM_SKIP_PRESENT_DRAIN=1 KYTY_AMM_RENDERER_BATCH=1 KYTY_SAVEDATA_TRANSACTIONS=1 \
  KYTY_NATIVE_GPU_VM_UNLOCKED_WAIT=0 KYTY_NATIVE_GPU_SHADER_SCAN=0 KYTY_NATIVE_GPU_PRESPLIT_EXACT=1 \
  KYTY_NATIVE_GPU_STREAM_VM_RENEW=1 KYTY_NATIVE_GPU_VM_COMPLETION=0 KYTY_NATIVE_GPU_VA_DEFER=0 KYTY_NATIVE_GPU_VA_EXPLICIT=1 \
  DISABLE_LSFGVK=1 DISABLE_LSFGVK_EXPERIMENTAL=1 DISABLE_MAKO=1 DISABLE_MAKO_SPATIAL_SCALING=1
export KYTY_HLX_HOME=$HOME/.local/share/KytyPS5-Beta/upscalers KYTY_HLX_PROTON=$BETA/proton/files
export KYTY_FRAMETIME_LOG=$LOGD/frametime-$(date +%Y%m%d-%H%M%S)-$CANAL.log
[ "$CANAL" = teste ] && export KYTY_ARCHIVE_IO_THREADS=${KYTY_ARCHIVE_IO_THREADS:-8}
export KYTY_NATIVE_UPSCALER_LOG=$LOGD/upscaler-$(date +%Y%m%d-%H%M%S).jsonl
PROF=$HOME/.config/KytyPS5-Beta/upscaler-profiles/PPSA38500-01.002.001-4a8b2d1dc72d.tested.json
TP=$BETA/upscalers/title-profiles
W=1920; H=1080
case $PERFIL in
  A) export KYTY_UPSCALER=game KYTY_FRAMEGEN=off ;;
  B) export KYTY_UPSCALER=hlx_fsr4 KYTY_UPSCALE_PRESET=quality KYTY_UPSCALE_OUTPUT=1440 KYTY_FRAMEGEN=off \
       KYTY_UPSCALER_PROFILE=$PROF KYTY_RENDER_PRESET_PATCH=$TP/PPSA38500-render-performance.json ;;
  C) export KYTY_UPSCALER=hlx_fsr4 KYTY_UPSCALE_PRESET=quality KYTY_UPSCALE_OUTPUT=1440 KYTY_FRAMEGEN=fsr3 KYTY_FRAMEGEN_WORKING_HEIGHT=1080 \
       KYTY_UPSCALER_PROFILE=$PROF KYTY_RENDER_PRESET_PATCH=$TP/PPSA38500-render-performance.json ;;
  D) export KYTY_UPSCALER=game KYTY_FRAMEGEN=fsr3 KYTY_UPSCALER_PROFILE=$PROF ;;  # 0.4: TAA do jogo 1080p + FSR 3.1 FG (sem HLX/FSR 4)
  E) export KYTY_UPSCALER=game KYTY_FRAMEGEN=off KYTY_RENDER_PRESET_PATCH=$TP/PPSA38500-render-performance.json ;;  # 0.4 RECOMENDADO: saida 4K (UI proporcional) + render 1080p + TAA do jogo
  F) export KYTY_UPSCALER=game KYTY_FRAMEGEN=fsr3 KYTY_UPSCALER_PROFILE=$PROF KYTY_RENDER_PRESET_PATCH=$TP/PPSA38500-render-performance.json ;;  # E + FSR 3.1 FG
  N) export KYTY_UPSCALER=game KYTY_FRAMEGEN=off KYTY_RENDER_PRESET_PATCH=$HOME/.config/KytyPS5-BC250/PPSA38500-render-native1080.json ;;  # 0.4 experimental: so com KYTY_VIDEO_OUT_REAL_RESOLUTION=1; o GTA troca a UI para o layout 1080p (botoes grandes)
  Q) export KYTY_UPSCALER=game KYTY_FRAMEGEN=off ;;  # 0.4 teste: saida 4K + render da escala do PS5 (0,667 = 1440p), sem patch de render  (REPROVADO 29/11: 17,7% dos segundos com quadro >40 ms)
  G) export KYTY_UPSCALER=game KYTY_FRAMEGEN=fsr3_dynamic KYTY_RENDER_PRESET_PATCH=$TP/PPSA38500-render-performance.json ;;  # 0.4 teste: E + FG dinamico (so gera o quadro que o jogo perde); usar com o destrave 60 FPS
esac
# canal teste: variáveis extras de diagnóstico/experimento, uma por linha (NOME=valor), em ~/.config/KytyPS5-BC250/env-teste
if [ "$CANAL" = teste ] && [ -f ~/.config/KytyPS5-BC250/env-teste ]; then
  while IFS= read -r l; do case $l in ''|\#*) ;; *=*) export "$l";; esac; done < ~/.config/KytyPS5-BC250/env-teste
  # escolhas feitas no menu do jogo (Imagem > Saída de vídeo), para o próximo início
  [ -f ~/.config/KytyPS5-BC250/opcoes-menu ] && while IFS= read -r l; do case $l in KYTY_*=*) export "$l";; esac; done < ~/.config/KytyPS5-BC250/opcoes-menu
fi
# O patch de render (perfis E/F/G) supoe saida 4K: a resolucao real (padrao desde 30/11) deixava o render em 540p e a UI pequena.
case $PERFIL in E|F|G) export KYTY_VIDEO_OUT_REAL_RESOLUTION=0 ;; esac
{ echo "KytyPS5 BC250 — GTA VI — perfil $PERFIL — $(date)"; echo "bin: $BIN ($(sha256sum "$BIN" | cut -c1-16))"; env | grep -E '^KYTY_' | sort; } >>"$LOG"
cd "$DADOS/runtime" || exit 1
# cheats/patches do jogo (menu > Patches do jogo), só no canal de teste; a escolha fica gravada no arquivo
CHEATS=()
if [ "$CANAL" = teste ]; then
  CF=$HOME/.config/KytyPS5-BC250/PPSA38500-cheats.json
  [ -f "$CF" ] || cp "$HOME/projetos/kytyps5-bc250/tools/bc250/patches/PPSA38500-cheats.json" "$CF" 2>/dev/null
  if [ -f "$CF" ]; then
    CHEATS=(--game-patch "$CF")
    # destrave 60 FPS ligado: o emulador troca de imagem a cada vblank (o jogo pede a cada 2)
    python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); sys.exit(0 if any(m.get("enabled") and "60 FPS" in m["name"] for m in d["mods"]) else 1)' "$CF" && export KYTY_FLIP_RATE=0
  fi
fi
exec "$BIN" --game "$JOGO" "${CHEATS[@]}" --present-mode Fifo --vblank-frequency 60 --gpu -1 --console-language 17 --user-name Kyty --user-id 1000 \
  --controller-volume 50 --controller-vibration 100 --keyboard-player 0 --shader-log-direction Silent --printf-direction Silent \
  --trophy-duration 6 --fullscreen --native-rt --perf-overlay --hide-cursor --screen-width $W --screen-height $H >>"$LOG" 2>&1
