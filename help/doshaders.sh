#!/bin/bash

OUT_DIR="source/res/shaders"
GLSL_SRC_DIR="source/shaders"
HLSL_SRC_DIR="source/shaders"

# DirectX defaults (override via env vars if needed, e.g., DX_VS_PROFILE=vs_6_5 DX_EXT=cso)
DX_COMPILER="${DX_COMPILER:-dxc}"
DX_PS_PROFILE="${DX_PS_PROFILE:-ps_6_0}"
DX_VS_PROFILE="${DX_VS_PROFILE:-vs_6_0}"
DX_EXT="${DX_EXT:-dxil}"
HLSL_SHADER_MODEL="${HLSL_SHADER_MODEL:-60}"

# Metal defaults (override via env vars if needed, e.g., MTL_VERSION=20400)
MTL_VERSION="${MTL_VERSION:-30000}"
MTL_EXT="${MTL_EXT:-metal}"
MTL_REFLECT="${MTL_REFLECT:-0}"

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

compile_glsl_to_dx_single() {
    local stage="$1"
    local src_file="$2"
    local profile="$3"
    local base
    base="$(basename "$src_file")"

    local tmp_dir
    tmp_dir="$(mktemp -d)"
    local tmp_spv="$tmp_dir/$base.spv"
    local tmp_hlsl="$tmp_dir/$base.hlsl"

    local glslc_stage
    if [[ "$stage" == "f" ]]; then
        glslc_stage="fragment"
    else
        glslc_stage="vertex"
    fi

    if ! glslc -fshader-stage="$glslc_stage" "$src_file" -o "$tmp_spv"; then
        echo "Failed to compile GLSL to SPIR-V: $src_file"
        rm -rf "$tmp_dir"
        return 1
    fi

    if ! spirv-cross --hlsl --shader-model "$HLSL_SHADER_MODEL" "$tmp_spv" --output "$tmp_hlsl"; then
        echo "Failed to cross-compile SPIR-V to HLSL: $src_file"
        rm -rf "$tmp_dir"
        return 1
    fi

    if ! "$DX_COMPILER" -T "$profile" -E main "$tmp_hlsl" -Fo "$OUT_DIR/$base.$DX_EXT"; then
        echo "Failed to compile generated HLSL to DirectX: $src_file"
        rm -rf "$tmp_dir"
        return 1
    fi

    rm -rf "$tmp_dir"
    return 0
}

compile_glsl_to_mtl_single() {
    local stage="$1"
    local src_file="$2"
    local msl_version="$3"
    local base
    base="$(basename "$src_file")"

    local tmp_dir
    tmp_dir="$(mktemp -d)"
    local tmp_spv="$tmp_dir/$base.spv"

    local glslc_stage
    if [[ "$stage" == "f" ]]; then
        glslc_stage="fragment"
    else
        glslc_stage="vertex"
    fi

    if ! glslc -fshader-stage="$glslc_stage" "$src_file" -o "$tmp_spv"; then
        echo "Failed to compile GLSL to SPIR-V: $src_file"
        rm -rf "$tmp_dir"
        return 1
    fi

    local out_mtl="$OUT_DIR/$base.$MTL_EXT"
    if ! spirv-cross --msl --msl-version "$msl_version" "$tmp_spv" --output "$out_mtl"; then
        echo "Failed to cross-compile SPIR-V to MSL: $src_file"
        rm -rf "$tmp_dir"
        return 1
    fi

    if [[ "$MTL_REFLECT" == "1" ]]; then
        spirv-cross --msl --msl-version "$msl_version" --dump-resources "$tmp_spv" \
            > "$OUT_DIR/$base.msl.json" || true
    fi

    rm -rf "$tmp_dir"
    return 0
}

compile_all_glsl_to_dx() {
    ensure_out_dir
    echo "Compiling all GLSL -> HLSL -> DirectX (.$DX_EXT) shaders..."
    local failure=0
    local found=0

    for f in "$GLSL_SRC_DIR"/*.frag; do
        [[ -e "$f" ]] || continue
        found=1
        if ! compile_glsl_to_dx_single "f" "$f" "$DX_PS_PROFILE"; then
            failure=1
        fi
    done

    for v in "$GLSL_SRC_DIR"/*.vert; do
        [[ -e "$v" ]] || continue
        found=1
        if ! compile_glsl_to_dx_single "v" "$v" "$DX_VS_PROFILE"; then
            failure=1
        fi
    done

    if [[ $found -eq 0 ]]; then
        echo "No .frag or .vert files found in $GLSL_SRC_DIR."
        return 1
    fi

    if [[ $failure -eq 1 ]]; then
        echo "Some GLSL -> DirectX shaders failed to compile."
        return 1
    fi
    echo "GLSL -> DirectX shader compilation complete."
}

compile_all_glsl_to_mtl() {
    ensure_out_dir
    echo "Compiling all GLSL -> SPIR-V -> Metal (.$MTL_EXT) shaders..."
    local failure=0
    local found=0

    for f in "$GLSL_SRC_DIR"/*.frag; do
        [[ -e "$f" ]] || continue
        found=1
        if ! compile_glsl_to_mtl_single "f" "$f" "$MTL_VERSION"; then
            failure=1
        fi
    done

    for v in "$GLSL_SRC_DIR"/*.vert; do
        [[ -e "$v" ]] || continue
        found=1
        if ! compile_glsl_to_mtl_single "v" "$v" "$MTL_VERSION"; then
            failure=1
        fi
    done

    if [[ $found -eq 0 ]]; then
        echo "No .frag or .vert files found in $GLSL_SRC_DIR."
        return 1
    fi

    if [[ $failure -eq 1 ]]; then
        echo "Some GLSL -> Metal shaders failed to compile."
        return 1
    fi
    echo "GLSL -> Metal shader compilation complete."
}

usage() {
    cat <<EOF
Usage:
  $0                                Interactive batch compile (VK, DX, or Metal)
  $0 batch <vk|dx|mtl>              Batch compile all GLSL shaders
  $0 vk <f|v> <file>                Compile a single Vulkan GLSL shader (fragment or vertex)
  $0 dx <p|v> <file> [prof]         Compile a single DirectX HLSL shader (pixel or vertex, optional profile)
  $0 glsl2dx <f|v> <file> [prof]     Cross-compile a single GLSL shader to DirectX via SPIRV-Cross + DXC
  $0 glsl2mtl <f|v> <file> [msl_ver] Cross-compile a single GLSL shader to Metal MSL via SPIRV-Cross

Examples:
  $0
  $0 batch vk
  $0 batch dx
  $0 batch mtl
  $0 vk f basic.frag
  $0 dx p LitPS.hlsl
  $0 glsl2dx f basic.frag
  $0 glsl2mtl v basic.vert 20400
EOF
}

ensure_out_dir

# Interactive mode when called with 0 arguments
if [[ $# -eq 0 ]]; then
    echo "Select batch shader conversion target:"
    echo "  1) Vulkan (GLSL -> .spv)"
    echo "  2) DirectX (GLSL -> HLSL -> .$DX_EXT)"
    echo "  3) Metal (GLSL -> SPIR-V -> .$MTL_EXT)"
    read -p "Choice [1/2/3]: " TARGET

    case "$TARGET" in
        1|vk|VK|vulkan|Vulkan)
            compile_all_vulkan
            exit $?
            ;;
        2|dx|DX|directx|DirectX)
            compile_all_glsl_to_dx
            exit $?
            ;;
        3|mtl|MTL|metal|Metal|msl|MSL)
            compile_all_glsl_to_mtl
            exit $?
            ;;
        *)
            echo "Invalid selection: '$TARGET' (expected 1/vk, 2/dx, or 3/mtl)."
            exit 1
            ;;
    esac
fi

# Non-interactive batch mode: ./doshaders.sh batch <vk|dx|mtl>
if [[ "$1" == "batch" && $# -eq 2 ]]; then
    case "$2" in
        vk|vulkan)
            compile_all_vulkan
            exit $?
            ;;
        dx|directx)
            compile_all_glsl_to_dx
            exit $?
            ;;
        mtl|metal|msl)
            compile_all_glsl_to_mtl
            exit $?
            ;;
        *)
            echo "Error: Invalid batch target '$2' (use 'vk', 'dx', or 'mtl')."
            exit 1
            ;;
    esac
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

if [[ "$1" == "glsl2dx" && ( $# -eq 3 || $# -eq 4 ) ]]; then
    STAGE="$2"
    FILE="$GLSL_SRC_DIR/$3"
    if [[ ! -f "$FILE" ]]; then
        echo "Error: Shader file not found: $FILE"
        exit 1
    fi

    if [[ "$STAGE" == "f" ]]; then
        PROFILE="${4:-$DX_PS_PROFILE}"
    elif [[ "$STAGE" == "v" ]]; then
        PROFILE="${4:-$DX_VS_PROFILE}"
    else
        echo "Error: Invalid GLSL stage '$STAGE' (use 'f' or 'v')."
        exit 1
    fi

    compile_glsl_to_dx_single "$STAGE" "$FILE" "$PROFILE"
    exit $?
fi

if [[ "$1" == "glsl2mtl" && ( $# -eq 3 || $# -eq 4 ) ]]; then
    STAGE="$2"
    FILE="$GLSL_SRC_DIR/$3"
    if [[ ! -f "$FILE" ]]; then
        echo "Error: Shader file not found: $FILE"
        exit 1
    fi

    if [[ "$STAGE" != "f" && "$STAGE" != "v" ]]; then
        echo "Error: Invalid GLSL stage '$STAGE' (use 'f' or 'v')."
        exit 1
    fi

    MSLV="${4:-$MTL_VERSION}"
    compile_glsl_to_mtl_single "$STAGE" "$FILE" "$MSLV"
    exit $?
fi

usage
exit 1
