#!/bin/bash

# launch installer window or something here

NAME=$(echo ./display_name)
ln -s "./$NAME" "~/.local/share/applications/$NAME.desktop"
