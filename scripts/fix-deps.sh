#!/usr/bin/env bash
set -u

export PATH=/ucrt64/bin:$PATH
cd /c/Users/20994/Desktop/mytool/build || exit 1

: > /tmp/mingw-deps.txt

for f in MyTool.exe *.dll platforms/*.dll styles/*.dll imageformats/*.dll iconengines/*.dll tls/*.dll; do
    [ -f "$f" ] || continue
    ldd "$f" 2>/dev/null || true
done | awk 'index($0,"/ucrt64/bin/") { print $3 }' | sort -u > /tmp/mingw-deps.txt

while IFS= read -r dep; do
    [ -n "$dep" ] || continue
    [ -f "$dep" ] || continue
    cp -f "$dep" .
done < /tmp/mingw-deps.txt

echo "copied MinGW dependencies:"
cat /tmp/mingw-deps.txt
