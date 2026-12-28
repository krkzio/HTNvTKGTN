#!/bin/bash
set -e
cd "$(dirname "$0")"
MAIN=../main
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
status=0
for variant in "V3:" "V2:-DAI_ENABLED=0" "V0:-DBG_ENABLED=0 -DTTC_ENABLED=0 -DAI_ENABLED=0"; do
    name=${variant%%:*}
    flags=${variant#*:}
    echo "================ $name ================"
    gcc -std=c11 -Wall -Wextra -Werror $flags -I"$MAIN" \
        test_motion_fsm.c "$MAIN/filter.c" "$MAIN/motion.c" "$MAIN/fsm.c" -o "$OUT/test_$name"
    "$OUT/test_$name" || status=1
    echo
done
echo "================ AI_PREP ================"
gcc -std=c11 -Wall -Wextra -Werror -I"$MAIN" test_ai_prep.c "$MAIN/ai_prep.c" -o "$OUT/test_ai_prep"
"$OUT/test_ai_prep" || status=1
echo
exit $status
