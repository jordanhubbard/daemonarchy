echo "$CC" -c '${1+"$@"}'
echo "$CC" $CCSO -o '${1%.c}'.so -c '${1+"$@"}'
