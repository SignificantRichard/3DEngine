#!/bin/bash

OUT_DIR="source/res/shaders"
GLSL_SRC_DIR="source/shaders"
HLSL_SRC_DIR="source/shaders"

# DirectX defaults (override via env vars if needed, e.g., DX_VS_PROFILE=vs_6_5 DX_EXT=cso)
DX_COMPILER="${DX_COMPILER:-dxc}"
DX_PS_PROFILE="${DX_PS_PROFILE:-ps_6_0}"
DX_VS_PROFILE="${DX_VS_PROFILE:-vs_6_0}"
DX_EXT="${DX_EXT:-dxil}"

ensure_out_dir() {
    if [[ ! -d "$OUT_DIR" ]]; then
        mkdir -p "$OUT_DIR"
        echo "Created $OUT_DIR"
    fi
}

compile_all_vulkan() {
    ensure_out_dir
    echo "Compiling all Vulkan (GLSL -> .spv) shaders..."
    local failure=0

    for f in "$GLSL_SRC_DIR"/*.frag; do
        [[ -e "$f" ]] || continue
        local base
        base="$(basename "$f")"
        if ! glslc -fshader-stage=fragment "$f" -o "$OUT_DIR/$base.spv"; then
            echo "Failed to compile $f"
            failure=1
        fi
    done

    for v in "$GLSL_SRC_DIR"/*.vert; do
        [[ -e "$v" ]] || continue
        local base
        base="$(basename "$v")"
        if ! glslc -fshader-stage=vertex "$v" -o "$OUT_DIR/$base.spv"; then
            echo "Failed to compile $v"
            failure=1
        fi
    done

    if [[ $failure -eq 1 ]]; then
        echo "Some Vulkan shaders failed to compile."
        return 1
    fi
    echo "Vulkan shader compilation complete."
}

compile_all_directx() {
    ensure_out_dir
    echo "Compiling all DirectX (HLSL -> .$DX_EXT) shaders..."
    local failure=0

    # Convention: *ps*.hlsl / *.ps.hlsl for pixel shaders, *vs*.hlsl / *.vs.hlsl for vertex shaders
    for ps in "$HLSL_SRC_DIR"/*ps*.hlsl; do
        [[ -e "$ps" ]] || continue
        local name="${ps##*/}"
        name="${name%.hlsl}"
        if ! "$DX_COMPILER" -T "$DX_PS_PROFILE" -E main "$ps" -Fo "$OUT_DIR/$name.$DX_EXT"; then
            echo "Failed to compile pixel shader: $ps"
            failure=1
        fi
    done

    for vs in "$HLSL_SRC_DIR"/*vs*.hlsl; do
        [[ -e "$vs" ]] || continue
        local name="${vs##*/}"
        name="${name%.hlsl}"
        if ! "$DX_COMPILER" -T "$DX_VS_PROFILE" -E main "$vs" -Fo "$OUT_DIR/$name.$DX_EXT"; then
            echo "Failed to compile vertex shader: $vs"
            failure=1
        fi
    done

    if [[ $failure -eq 1 ]]; then
        echo "Some DirectX shaders failed to compile."
        return 1
    fi
    echo "DirectX shader compilation complete."
}

usage() {
    cat <<EOF
Usage:
  $0                        Interactive batch compile (Vulkan, DirectX, or both)
  $0 vk <f|v> <file>        Compile a single Vulkan GLSL shader (fragment or vertex)
  $0 dx <p|v> <file> [prof] Compile a single DirectX HLSL shader (pixel or vertex, optional profile)

Examples:
  $0 vk f basic.frag
  $0 vk v basic.vert
  $0 dx p LitPS.hlsl
  $0 dx v MeshVS.hlsl vs_6_2
EOF
}

ensure_out_dir

# Interactive mode when called with 0 arguments
if [[ $# -eq 0 ]]; then
    read -p "Compile Vulkan shaders? (y/N) " COMP_VK
    read -p "Compile DirectX shaders? (y/N) " COMP_DX

    EXIT_CODE=0
    if [[ "$COMP_VK" == "y" || "$COMP_VK" == "Y" ]]; then
        compile_all_vulkan || EXIT_CODE=1
    fi
    if [[ "$COMP_DX" == "y" || "$COMP_DX" == "Y" ]]; then
        compile_all_directx || EXIT_CODE=1
    fi

    exit "$EXIT_CODE"
fi

# Single-file Vulkan compilation: ./doshaders.sh vk <f|v> <filename>
if [[ "$1" == "vk" && $# -eq 3 ]]; then
    STAGE="$2"
    FILE="$GLSL_SRC_DIR/$3"
    if [[ ! -f "$FILE" ]]; then
        echo "Error: Shader file not found: $FILE"
        exit 1
    fi

    if [[ "$STAGE" == "f" ]]; then
        glslc -fshader-stage=fragment "$FILE" -o "$OUT_DIR/$3.spv"
    elif [[ "$STAGE" == "v" ]]; then
        glslc -fshader-stage=vertex "$FILE" -o "$OUT_DIR/$3.spv"
    else
        echo "Error: Invalid Vulkan stage '$STAGE' (use 'f' or 'v')."
        exit 1
    fi
    exit $?
fi

# Single-file DirectX compilation: ./doshaders.sh dx <p|v> <filename> [profile]
if [[ "$1" == "dx" && ( $# -eq 3 || $# -eq 4 ) ]]; then
    STAGE="$2"
    FILE="$HLSL_SRC_DIR/$3"
    if [[ ! -f "$FILE" ]]; then
        echo "Error: Shader file not found: $FILE"
        exit 1
    fi

    BASE_NO_EXT="${3%.hlsl}"
    if [[ "$STAGE" == "p" ]]; then
        PROFILE="${4:-$DX_PS_PROFILE}"
    elif [[ "$STAGE" == "v" ]]; then
        PROFILE="${4:-$DX_VS_PROFILE}"
    else
        echo "Error: Invalid DirectX stage '$STAGE' (use 'p' or 'v')."
        exit 1
    fi

    "$DX_COMPILER" -T "$PROFILE" -E main "$FILE" -Fo "$OUT_DIR/$BASE_NO_EXT.$DX_EXT"
    exit $?
fi

usage
exit 1