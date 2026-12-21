#!/bin/sh
# Default ELF outputs must not link the optional libraries: Kerberos/GSSAPI (krb5, gssapi, k5crypto, gssrpc, kadm5,
# com_err) and tcp_wrappers (libwrap) are not part of the default image (operator 2026-12-21).
# usage: no_optional_needed_test.sh ELF...   (the host readelf or llvm-readelf reads DT_NEEDED)
RE='krb5|gssapi|k5crypto|gssrpc|kadm5|com_err|libwrap'
RE_READELF=""
for r in readelf llvm-readelf /usr/bin/readelf /usr/bin/llvm-readelf /usr/local/bin/llvm-readelf; do
	if command -v "$r" >/dev/null 2>&1; then RE_READELF=$r; break; fi
done
[ -n "$RE_READELF" ] || { echo "no readelf or llvm-readelf found" >&2; exit 1; }
[ $# -gt 0 ] || { echo "usage: $0 ELF..." >&2; exit 2; }
bad=0
for f in "$@"; do
	[ -f "$f" ] || { echo "$f: not a file" >&2; bad=1; continue; }
	needed=$("$RE_READELF" -d "$f" 2>/dev/null | grep NEEDED) || needed=""
	[ -n "$needed" ] || { echo "$f: no NEEDED entries read (not an ELF?)" >&2; bad=1; continue; }
	if echo "$needed" | grep -Eqi "$RE"; then
		echo "$f links an optional library:" >&2
		echo "$needed" | grep -Ei "$RE" >&2
		bad=1
	else
		echo "ok $f"
	fi
done
exit $bad
