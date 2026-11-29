#!/bin/bash
# medidor.sh <saida.csv> — a cada 10 s: hora, vivo, fps (título da janela), cpu% do processo, RSS MiB, RAM disponível MiB, GTT MiB, GPU %, swap MiB
OUT=$1; echo "hora,vivo,fps,cpu_pct,rss_mib,ram_disp_mib,gtt_mib,gpu_pct,swap_mib" > "$OUT"
D=$(ls -d /sys/class/drm/card*/device | head -1)
prev_t=0; prev_j=0
while true; do
  pid=$(pgrep -f "KytyPS5-BC250/.*/kyty_emulator" | head -1)
  if [ -z "$pid" ]; then echo "$(date +%T),0,,,,,,," >> "$OUT"; sleep 10; pid=$(pgrep -f "KytyPS5-BC250/.*/kyty_emulator" | head -1); [ -z "$pid" ] && { echo "FIM $(date +%T)" >> "$OUT"; exit; }; continue; fi
  fps=$(DISPLAY=:1 xdotool search --name "fps:" getwindowname 2>/dev/null | grep -o 'fps: [0-9.]*' | head -1 | cut -d' ' -f2)
  j=$(awk '{print $14+$15}' /proc/$pid/stat); t=$(date +%s%N)
  cpu=""; [ $prev_t -gt 0 ] && cpu=$(( (j-prev_j)*100*1000000000/100/(t-prev_t) ))
  prev_t=$t; prev_j=$j
  rss=$(( $(awk '/VmRSS/{print $2}' /proc/$pid/status)/1024 ))
  disp=$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)
  gtt=$(( $(cat $D/mem_info_gtt_used)/1048576 ))
  gpu=$(cat $D/gpu_busy_percent 2>/dev/null)
  sw=$(free -m | awk 'NR==3{print $3}')
  echo "$(date +%T),1,$fps,$cpu,$rss,$disp,$gtt,$gpu,$sw" >> "$OUT"
  sleep 10
done
