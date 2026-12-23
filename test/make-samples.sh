#!/bin/bash
# Renews samples/HEALTHY.LOG and samples/SIM_*.LOG with the current build
# (DOSBox-X, two runs at a time, about 15 minutes). Run build.sh first.
# The logs in the sub-folders are real cards: never touched.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
export OUT=$ROOT/build/samples
LIST='HEALTHY|/AUTO
SIM_AD23_AD19|/AUTO /SIM:bridge:23:19
SIM_BRIDGE|/AUTO /SIM:bridge:3:4
SIM_DEAD|/AUTO /SIM:tmudead
SIM_DQDET|/AUTO /SIM:dqdet:10:7:3
SIM_DQLEAK|/AUTO /SIM:dqleak:2:7:3
SIM_FBADDR|/AUTO /SIM:fbaddr:4
SIM_FBIFIFO|/AUTO /SIM:fbiwr:23:19:2
SIM_FBIWR|/AUTO /SIM:fbiwr:23:19:0
SIM_FBIWR16|/AUTO /SIM:fbiwr:23:19:1
SIM_FBSTUCK|/AUTO /SIM:fbstuck:7
SIM_HANG|/AUTO /SIM:hang:7
SIM_LANE|/AUTO /SIM:texlane:2:9
SIM_LANEBRIDGE|/AUTO /SIM:lanebridge:1:3:7
SIM_LANESHORT|/AUTO /SIM:lanebridge:1:7:7
SIM_PCIWR|/AUTO /SIM:pciwr:23
SIM_RDPATH|/AUTO /SIM:rdpath:23:19
SIM_TEXSHORT|/AUTO /SIM:texshort:0:12:13
SIM_TF|/AUTO /SIM:cfgnoise'
echo "$LIST" | xargs -P 2 -I{} bash -c 'IFS="|" read n a <<< "{}"; "'"$ROOT"'/test/run-dosbox.sh" "$n" "$a"'
echo "$LIST" | while IFS='|' read -r n a; do
  if grep -q '^== RESULT' "$OUT/$n.MOJO2.LOG"; then cp "$OUT/$n.MOJO2.LOG" "$ROOT/samples/$n.LOG"
  else echo "$n: no complete log, samples/$n.LOG left as it was"; fi
done
