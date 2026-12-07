# =============================================================================
# INAV STM32G474 移植 —— 本地/云端编译镜像（GitHub Actions 的替代方案）
#
#   docker build -t inav-g4 .
#   docker run --rm -v "$PWD/out:/out" inav-g4
#
# INAV 的 cmake/arm-none-eabi.cmake 会自动下载 ARM GCC，镜像只需宿主工具。
# =============================================================================
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git curl ca-certificates \
        python3 ruby bzip2 xz-utils unzip wget \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt
COPY . /opt/port

RUN chmod +x /opt/port/scripts/*.sh && mkdir -p /out

# 完整流水线 + 产物收集都在脚本里，避免 JSON-form CMD 的转义问题
CMD ["/bin/bash", "/opt/port/scripts/docker_entrypoint.sh"]
