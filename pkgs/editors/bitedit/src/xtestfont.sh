#! /bin/bash

# Hacky way to test a font - make an xterm with the font in it

FILE="$1"
FONTSPEC="-x-x-x-r-x--20-200-75-75-c-100-x"

echo "1
$FILE $FONTSPEC" > fonts.dir
xset -fp `pwd`
xset +fp `pwd`
xset fp rehash
xterm	-geometry 20x6 \
	-font $FONTSPEC \
	-e /bin/bash -c 'cat ascii ; sleep 60'

