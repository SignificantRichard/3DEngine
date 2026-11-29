#!/bin/bash

if [[ -f ./desktop_linux_template.desktop ]]; then
    echo "existing entry!"
    exit 1
fi

OUT=./desktop_linux_template.desktop

echo '[Desktop Entry]'
echo 'Type=Application'
echo 'Version=1.0'
echo "Name=$(cat ./project_name.txt)"
echo "Path=/games/$(cat ./project_name.txt)/Engine"