#!/usr/bin/env bash
# Docker 镜像入口：跑完整流水线并把 hex / map / 日志收集到 /out
set -uo pipefail
mkdir -p /out

bash /opt/port/scripts/build_all.sh \
    --work /opt/work --port /opt/port \
    --inav-ref "${INAV_REF:-maintenance-10.x}" \
    --bf-ref   "${BF_REF:-master}" \
    2>&1 | tee /out/build.log

if [ -d /opt/work/inav/build ]; then
    find /opt/work/inav/build -maxdepth 1 -type f \
        \( -name '*.hex' -o -name '*.bin' -o -name '*.map' \) \
        -exec cp {} /out/ \; 2>/dev/null || true
fi

echo "===== artifacts ====="
ls -la /out || true
