#!/bin/bash
# Jogo de PS5 (.zar) no KytyPS5 BC250 (nossa versão). Projeto: ~/projetos/kytyps5-bc250
# uso: ps5-bc250.sh "<arquivo .zar>"   (atalhos da Steam: LaunchOptions = caminho do .zar entre aspas)
# Canal: CANAL=teste|estavel (padrão: teste). Controle (sem --keyboard-player). Sem perfil/patch/cheats do GTA.
JOGO=$1
[ -f "$JOGO" ] || { echo "arquivo não encontrado: $JOGO" >&2; exit 1; }
CANAL=${CANAL:-teste}
[ "$CANAL" = teste ] || CANAL=estavel
BIN=${KYTYBC_BIN:-$HOME/Applications/KytyPS5-BC250/$CANAL/kyty_emulator}
[ -x "$BIN" ] || BIN=$HOME/Applications/KytyPS5-BC250/estavel/kyty_emulator
NOME=$(basename "$JOGO" .zar | tr -c 'A-Za-z0-9\n' '-' | tr -s '-' | sed 's/^-//;s/-$//' | tr 'A-Z' 'a-z')
DADOS=$HOME/.local/share/KytyPS5-BC250
LOGD=$DADOS/logs; mkdir -p "$LOGD"
DATA=$(date +%Y%m%d-%H%M%S)
LOG=$LOGD/$NOME-$DATA.log; ln -sfn "$LOG" "$LOGD/$NOME-ultimo.log"
# Estabilidade do fork (streaming do .zar, AMM, mapeamento da GPU) — iguais ao gta6-bc250.sh
export KYTY_APR_HOST_ARCHIVE=1 KYTY_APR_ARCHIVE_CACHE=1 KYTY_APR_LOOKAHEAD=4 \
  KYTY_AMM_SKIP_RESERVED_UNMAP=1 KYTY_AMM_SKIP_PRESENT_DRAIN=1 KYTY_AMM_RENDERER_BATCH=1 KYTY_SAVEDATA_TRANSACTIONS=1 \
  KYTY_NATIVE_GPU_VM_UNLOCKED_WAIT=0 KYTY_NATIVE_GPU_SHADER_SCAN=0 KYTY_NATIVE_GPU_PRESPLIT_EXACT=1 \
  KYTY_NATIVE_GPU_STREAM_VM_RENEW=1 KYTY_NATIVE_GPU_VM_COMPLETION=0 KYTY_NATIVE_GPU_VA_DEFER=0 KYTY_NATIVE_GPU_VA_EXPLICIT=1 \
  DISABLE_LSFGVK=1 DISABLE_LSFGVK_EXPERIMENTAL=1 DISABLE_MAKO=1 DISABLE_MAKO_SPATIAL_SCALING=1
export KYTY_FRAMETIME_LOG=$LOGD/frametime-$NOME-$DATA-$CANAL.log
[ "$CANAL" = teste ] && export KYTY_ARCHIVE_IO_THREADS=${KYTY_ARCHIVE_IO_THREADS:-8}
export KYTY_UPSCALER=game KYTY_FRAMEGEN=off
W=1920; H=1080
# canal teste: variáveis extras (NOME=valor por linha) e escolhas do menu (Imagem > Saída de vídeo)
if [ "$CANAL" = teste ] && [ -f ~/.config/KytyPS5-BC250/env-teste ]; then
  while IFS= read -r l; do case $l in ''|\#*) ;; *=*) export "$l";; esac; done < ~/.config/KytyPS5-BC250/env-teste
  [ -f ~/.config/KytyPS5-BC250/opcoes-menu ] && while IFS= read -r l; do case $l in KYTY_*=*) export "$l";; esac; done < ~/.config/KytyPS5-BC250/opcoes-menu
fi
{ echo "KytyPS5 BC250 — $JOGO — canal $CANAL — $(date)"; echo "bin: $BIN ($(sha256sum "$BIN" | cut -c1-16))"; env | grep -E '^KYTY_' | sort; } >>"$LOG"
cd "$DADOS/runtime" || exit 1
exec "$BIN" --game "$JOGO" --present-mode Fifo --vblank-frequency 60 --gpu -1 --console-language 17 --user-name Kyty --user-id 1000 \
  --controller-volume 50 --controller-vibration 100 --shader-log-direction Silent --printf-direction Silent \
  --trophy-duration 6 --fullscreen --native-rt --perf-overlay --hide-cursor --screen-width $W --screen-height $H >>"$LOG" 2>&1
