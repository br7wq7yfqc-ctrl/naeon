#!/bin/zsh
# Head-only regeneration (Tripo v3 has no geometry inpaint/part-regen): bust from cropped ortho heads -> multiview v3.1
# detailed+PBR (~60 cr) -> <hero>_head.glb, later grafted onto the rigged body (hero_head_graft.py). Never prints the key.
#   hero_head_regen.sh <hero> <crop_px> <off_y> <off_x>      (same crop box for all 4 views keeps them aligned)
cd "$(dirname "$0")/../.." || exit 1
T() { python3 pipeline/scripts/tripo_v3.py "$@"; }; H=${1:?hero}; C=${2:?crop}; OY=${3:?oy}; OX=${4:?ox}
O=pipeline/local/tripo_v3/headregen; mkdir -p $O
BUDGET_START=${BUDGET_START:-2255}; BUDGET_MAX=${BUDGET_MAX:-260}
bal=$(T balance | python3 -c "import json,sys; print(json.load(sys.stdin)['balance'])")
python3 -c "import sys; sys.exit(0 if $BUDGET_START-$bal+60 <= $BUDGET_MAX else 1)" || { echo "BUDGET STOP bal=$bal"; exit 3; }
echo "balance $bal"
typeset -A tok
for v in front left back right; do
  sips -c $C $C --cropOffset $OY $OX assets/heroes/v2/orthos/${H}_$v.png --out $O/${H}_head_$v.png >/dev/null && sips -z 1024 1024 $O/${H}_head_$v.png >/dev/null
  tok[$v]=$(T upload $O/${H}_head_$v.png | awk '{print $NF}')
done
id=$(T multiview --front $tok[front] --left $tok[left] --back $tok[back] --right $tok[right] --face-limit 60000) || exit 1
echo $id > $O/${H}_head_task.txt; echo "head task $id"
T wait $id --out $O/${H}_head.glb || exit 2
T balance
