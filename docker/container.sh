#!/bin/bash

# Copyright (C) 2026 ROBOTIS CO., LTD.
#
# SPDX-License-Identifier: GPL-2.0-only
#
# Author: Eunsung Kim

set -euo pipefail

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
REPO_ROOT="$( cd "${SCRIPT_DIR}/.." && pwd )"
COMPOSE_FILE="${SCRIPT_DIR}/docker-compose.yml"
SUBMODULE_COMPOSE_FILE="${SCRIPT_DIR}/docker-compose.submodule.yml"
DEFAULT_CONTAINER_NAME="edgetx_k1_builder"
DEFAULT_COMPOSE_PROJECT_NAME="edgetx_k1_firmware"
if [[ -f "${REPO_ROOT}/.git" ]]; then
    DEFAULT_CONTAINER_NAME="cyclo_edgetx_k1_builder"
    DEFAULT_COMPOSE_PROJECT_NAME="cyclo_edgetx_k1_firmware"
    if [[ -z "${EDGETX_K1_PARENT_GIT_DIR:-}" ]]; then
        module_git_dir="$(git -C "${REPO_ROOT}" rev-parse --absolute-git-dir)"
        if [[ "${module_git_dir}" == */modules/* ]]; then
            EDGETX_K1_PARENT_GIT_DIR="${module_git_dir%%/modules/*}"
        fi
    fi
fi
CONTAINER_NAME="${EDGETX_K1_CONTAINER_NAME:-${DEFAULT_CONTAINER_NAME}}"
SERVICE_NAME="edgetx"
BUILD_DIR="build-k1-docker"
FIRMWARE_BIN="${REPO_ROOT}/${BUILD_DIR}/arm-none-eabi/firmware.bin"
RELEASE_TAG_PREFIX="k1-firmware"

export HOST_UID="${HOST_UID:-$(id -u)}"
export HOST_GID="${HOST_GID:-$(id -g)}"
export EDGETX_K1_CONTAINER_NAME="${CONTAINER_NAME}"
export EDGETX_K1_COMPOSE_PROJECT_NAME="${EDGETX_K1_COMPOSE_PROJECT_NAME:-${DEFAULT_COMPOSE_PROJECT_NAME}}"
export EDGETX_K1_PARENT_GIT_DIR="${EDGETX_K1_PARENT_GIT_DIR:-}"

compose() {
    local -a compose_files=(-f "${COMPOSE_FILE}")
    if [[ -n "${EDGETX_K1_PARENT_GIT_DIR:-}" ]]; then
        compose_files+=(-f "${SUBMODULE_COMPOSE_FILE}")
    fi
    docker compose "${compose_files[@]}" "$@"
}

show_help() {
    echo "Usage: $0 [command]"
    echo ""
    echo "Commands:"
    echo "  help                    Show this help message"
    echo "  start                   Start the EdgeTX build container"
    echo "  enter                   Enter the running container"
    echo "  stop                    Stop and remove the container"
    echo "  build [SNPR50A0000]     Configure and build named K1 Pocket firmware"
    echo "  tag [tag-name]          Tag the commit embedded in firmware.bin"
    echo "  release [tag-name]      Build default firmware, then create its release tag"
    echo ""
    echo "Examples:"
    echo "  $0 start"
    echo "  $0 enter"
    echo "  $0 build SNPR50A1000"
    echo "  $0 tag"
    echo "  $0 release k1-firmware/$(date +%Y-%m-%d)-<commit>"
    echo "  $0 stop"
}

container_running() {
    docker ps --format '{{.Names}}' | grep -qx "${CONTAINER_NAME}"
}

start_container() {
    echo "Starting ${CONTAINER_NAME} container..."
    compose up -d
}

enter_container() {
    if ! container_running; then
        echo "Error: Container is not running. Run '$0 start' first."
        exit 1
    fi

    docker exec -it "${CONTAINER_NAME}" bash
}

stop_container() {
    if ! container_running; then
        echo "Error: Container is not running"
        exit 1
    fi

    echo "Warning: This will stop and remove the container."
    read -p "Are you sure you want to continue? [y/N] " -n 1 -r
    echo
    if [[ ${REPLY} =~ ^[Yy]$ ]]; then
        compose down
    else
        echo "Operation cancelled."
        exit 0
    fi
}

build_firmware() {
    local boot_name="${1:-SNPR50A1000}"
    if [[ ! "${boot_name}" =~ ^SNPR50A[0-9]{4}$ ]]; then
        echo "Error: Boot name must match SNPR50A followed by exactly four digits." >&2
        exit 1
    fi

    if ! container_running; then
        start_container
    fi

    echo "Configuring and building K1 RadioMaster Pocket firmware for ${boot_name}..."
    docker exec -t -e K1_BOOT_NAME="${boot_name}" -e GIT_WORK_TREE=/src "${CONTAINER_NAME}" bash -lc '
        set -euo pipefail
        cmake -S /src -B /src/build-k1-docker \
            -DPCB=X7 \
            -DPCBREV=POCKET \
            -DDEFAULT_MODE=1 \
            -DTRANSLATIONS=EN \
            -DRADIOMASTER_RELEASE=YES \
            -DK1_BOOT_NAME="${K1_BOOT_NAME}"
        rm -f \
            /src/build-k1-docker/arm-none-eabi-prefix/src/arm-none-eabi-stamp/arm-none-eabi-configure \
            /src/build-k1-docker/arm-none-eabi/radio/src/stamp.h \
            /src/build-k1-docker/arm-none-eabi/radio/src/CMakeFiles/firmware.dir/stamp.cpp.obj \
            /src/build-k1-docker/arm-none-eabi/radio/src/CMakeFiles/firmware.dir/stamp.cpp.obj.d \
            /src/build-k1-docker/arm-none-eabi/radio/src/targets/common/arm/stm32/bootloader/CMakeFiles/bootloader.dir/__/__/__/__/__/stamp.cpp.obj \
            /src/build-k1-docker/arm-none-eabi/radio/src/targets/common/arm/stm32/bootloader/CMakeFiles/bootloader.dir/__/__/__/__/__/stamp.cpp.obj.d
        cmake --build /src/build-k1-docker --target firmware -j"$(nproc)"
        sha256sum /src/build-k1-docker/arm-none-eabi/firmware.bin
        strings -a /src/build-k1-docker/arm-none-eabi/firmware.bin | grep -E "edgetx-pocket|RM Factory|GIT#|K1BOOT|EdgeTX \\(" | head -20 || true
    '

    echo ""
    echo "Firmware written to:"
    echo "  ${REPO_ROOT}/${BUILD_DIR}/arm-none-eabi/firmware.bin"
    echo "Boot name: ${boot_name}"
    echo ""
    echo "Create a dashboard release tag with:"
    echo "  $0 tag"
}

firmware_git_from_bin() {
    if [[ ! -f "${FIRMWARE_BIN}" ]]; then
        echo "Error: ${FIRMWARE_BIN} does not exist. Run '$0 build' first." >&2
        return 1
    fi

    local firmware_git=""
    firmware_git="$(
        strings -a "${FIRMWARE_BIN}" \
            | sed -nE 's/.*\(([0-9a-fA-F]{7,40})\).*/\1/p; s/.*GIT#[^0-9a-fA-F]*([0-9a-fA-F]{7,40}).*/\1/p' \
            | head -1
    )"

    if [[ -z "${firmware_git}" ]]; then
        echo "Error: Could not find a git commit stamp in ${FIRMWARE_BIN}" >&2
        return 1
    fi

    echo "${firmware_git,,}"
}

create_release_tag() {
    local tag_name="${1:-}"
    local firmware_git commit short_commit

    firmware_git="$(firmware_git_from_bin)"
    commit="$(git -C "${REPO_ROOT}" rev-parse --verify "${firmware_git}^{commit}")"
    short_commit="$(git -C "${REPO_ROOT}" rev-parse --short "${commit}")"

    if [[ -z "${tag_name}" ]]; then
        tag_name="${RELEASE_TAG_PREFIX}/$(date +%Y-%m-%d)-${short_commit}"
    fi

    if [[ "${tag_name}" != "${RELEASE_TAG_PREFIX}/"* ]]; then
        echo "Error: Firmware release tags must start with '${RELEASE_TAG_PREFIX}/'." >&2
        exit 1
    fi

    if git -C "${REPO_ROOT}" rev-parse -q --verify "refs/tags/${tag_name}" >/dev/null; then
        echo "Error: Tag already exists: ${tag_name}" >&2
        exit 1
    fi

    git -C "${REPO_ROOT}" tag -a "${tag_name}" "${commit}" -m "K1 firmware release ${short_commit}"

    echo "Created firmware release tag:"
    echo "  ${tag_name} -> ${commit}"
    echo ""
    echo "Push it with:"
    echo "  git push origin ${tag_name}"
}

build_release() {
    build_firmware "SNPR50A1000"
    create_release_tag "${1:-}"
}

case "${1:-help}" in
    "help"|"-h"|"--help")
        show_help
        ;;
    "start")
        start_container
        ;;
    "enter")
        enter_container
        ;;
    "stop")
        stop_container
        ;;
    "build")
        build_firmware "${2:-}"
        ;;
    "tag")
        create_release_tag "${2:-}"
        ;;
    "release")
        build_release "${2:-}"
        ;;
    *)
        echo "Error: Unknown command: $1"
        show_help
        exit 1
        ;;
esac
