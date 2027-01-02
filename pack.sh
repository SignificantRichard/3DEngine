#!/bin/bash

# packs files

# output here
if [[ ! -d ./project_build ]]; then
    mkdir -p project_build
else
    rm -r project_build/*
fi

# clean build of engine
if [[ $# -gt 0 ]]; then
    ./cnst.sh $1
else
    ./cnst.sh
fi

# copy bin
if [[ $# -gt 0 && $1 == "-w" ]]; then
    cp ./build-win64/Engine.exe ./project_build/
    cp ./build-win64/SDL3_ttf.dll ./project_build/
    cp ./build-win64/SDL3.dll ./project_build/
    cp ./build-win64/libEngine.dll.a ./project_build/
else
    cp ./build/Engine ./project_build/Engine
fi

# create folders for res
if [[ ! -d ./project_build/source/res ]]; then
    mkdir -p project_build/source/res
fi

if [[ ! -d ./project_build/source/res/images ]]; then
    mkdir -p project_build/source/res/images
fi

if [[ ! -d ./project_build/source/res/shaders ]]; then
    mkdir -p project_build/source/res/shaders
fi

if [[ ! -d ./project_build/source/res/raw_shaders ]]; then
    mkdir -p project_build/source/res/raw_shaders
fi

if [[ ! -d ./project_build/source/res/models ]]; then
    mkdir -p project_build/source/res/models
fi

if [[ ! -d ./project_build/source/res/sounds ]]; then
    mkdir -p project_build/source/res/sounds
fi

if [[ ! -d ./project_build/source/res/level ]]; then
    mkdir -p project_build/source/res/level
fi

if [[ ! -d ./project_build/source/res/html ]]; then
    mkdir -p project_build/source/res/html
fi

IN="./source/res/"
OUT="./project_build/source/res/"

cp -r "$IN"shaders/* "$OUT"shaders/
cp -r "$IN"models/* "$OUT"models/
cp -r "$IN"images/* "$OUT"images/
cp -r source/shaders/* "$OUT"raw_shaders/
cp -r "$IN"sounds/* "$OUT"sounds/
cp -r "$IN"level/* "$OUT"level/
cp -r "$IN"html/* "$OUT"html/

if [[ ! -d ./project_build/source/lua ]]; then
    mkdir -p project_build/source/lua
fi

LUA_IN="./source/lua"
LUA_OUT="./project_build/source/lua" # Change to ./project_build/res/lua if your engine loads from res/
mkdir -p "$LUA_OUT"

read -r -p "Obfuscate lua? (Y/n) " OBF
echo "[WARNING] LUA can still be deobfuscated! This is NOT an anti-piracy method!"
echo "See Steam SDK or other packages for actual DRM protections!"
OBF="${OBF:-Y}" # Default to Y if the user just hits Enter

if [[ "$OBF" == "Y" || "$OBF" == "y" ]]; then
    echo "Obfuscating Lua files..."
    while IFS= read -r -d '' file; do
        rel_path="${file#"$LUA_IN"/}"
        dest_file="$LUA_OUT/$rel_path"
        mkdir -p "$(dirname "$dest_file")"
        ./help/obfuscate_lua.sh -i "$file" -o "$dest_file" --strip-comments
    done < <(find "$LUA_IN" -type f -name "*.lua" -print0)
else
    cp -r "$LUA_IN"/. "$LUA_OUT"/
fi

# add desktop entry templates and installers
./help/createdesktop_lin.sh > ./project_build/desktop_linux.desktop
cat ./source/proj_settings/project_name.txt > ./project_build/display_name
cp ./help/lin_installer.sh ./project_build/

echo "Done!"