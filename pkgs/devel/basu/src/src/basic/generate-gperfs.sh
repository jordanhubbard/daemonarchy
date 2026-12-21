#!/bin/sh
# Generate %-from-name.gperf from %-list.txt (POSIX sh replacement of generate-gperfs.py: no Python at build time).
set -eu
name=$1 prefix=$2 input=$3
cat <<EOT
%{
#if __GNUC__ >= 7
_Pragma("GCC diagnostic ignored \\"-Wimplicit-fallthrough\\"")
#endif
%}
struct ${name}_name { const char* name; int id; };
%null-strings
%%
EOT
while IFS= read -r line || [ -n "$line" ]; do
    printf '%s, %s%s\n' "$line" "$prefix" "$line"
done < "$input"
