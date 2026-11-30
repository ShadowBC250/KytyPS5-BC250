#!/bin/bash
# Instala o KytyPS5 BC250 a partir do pacote do release (rode dentro da pasta extraída).
set -e
AQUI=$(cd "$(dirname "$0")" && pwd)
DEST=$HOME/Applications/KytyPS5-BC250/estavel
DADOS=$HOME/.local/share/KytyPS5-BC250
[ -x "$AQUI/kyty_emulator" ] || { echo "kyty_emulator não encontrado em $AQUI" >&2; exit 1; }
mkdir -p "$DEST" "$DADOS/runtime" "$DADOS/logs" "$HOME/.local/bin" "$HOME/.config/KytyPS5-BC250"
cp -a "$AQUI/kyty_emulator" "$AQUI/assets" "$DEST/"
ln -sfn "$DEST/assets" "$DADOS/runtime/assets"
install -m 755 "$AQUI/ps5-bc250.sh" "$HOME/.local/bin/ps5-bc250"
echo "Instalado em $DEST"
echo "Lançador: ~/.local/bin/ps5-bc250 \"/caminho/do/Jogo.zar\""
grep -q 'ttm.pages_limit' /proc/cmdline || echo "AVISO: falta ttm.pages_limit=3670016 na linha do kernel (veja o README)."
