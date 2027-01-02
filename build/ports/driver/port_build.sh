#!/bin/sh
# Build one port without bsd.port.mk and without make as the orchestrator.
# usage: port_build.sh ENV.SH
# ENV.SH (written by the port_build rule) defines SYSTEM, SRCMARK, STAGE_OUT, the argument lists and the
# hook scripts; this driver is the whole of "extract, patch, configure, build, stage" for the supported
# build systems. Upstream build tools (gmake, cmake, ninja, meson, cargo, python) are run as the port's
# own build; bsd.port.mk and the port's Makefile are never run.
set -eu
. "$1"
EXECROOT=$(pwd)
abs() { case $1 in /*) printf '%s\n' "$1" ;; *) printf '%s/%s\n' "$EXECROOT" "$1" ;; esac; }

WRKDIR=$(mktemp -d "${TMPDIR:-/tmp}/port.XXXXXX")
trap 'cd /; rm -rf "${WRKDIR:?}"' EXIT HUP INT TERM
# The execroot differs per output base and WRKDIR is random: keep both out of what the compilers record (see build/rules/isolate.sh).
: "${SOURCE_DATE_EPOCH:=946684800}"
export SOURCE_DATE_EPOCH PYTHONHASHSEED=0
export CCC_OVERRIDE_OPTIONS="#+-ffile-prefix-map=$EXECROOT=/build +-ffile-prefix-map=$WRKDIR=/tmp/build +-Wno-unused-command-line-argument"
PREFIX=/usr/local
LOCALBASE=${PORT_LOCALBASE:-/usr/local}   # the host's Qt, cmake ... prefix (PORT_LOCALBASE, from --action_env, when it is not /usr/local)
STAGEDIR=$(abs "$STAGE_OUT")
mkdir -p "$STAGEDIR"
# The directories the ports framework's mtree creates in every stage.
# (Templates/BSD.local.dist of the ports tree, plus the man sections)
for _d in bin sbin lib libexec include etc share/man/man1 share/man/man3 share/man/man5 share/man/man8 share/doc share/examples share/info bin etc etc/devd etc/libmap.d etc/man.d etc/newsyslog.conf.d etc/pam.d etc/rc.d etc/rc.conf.d include include/X11 lib lib/debug lib/X11 lib/X11/app-defaults libdata libdata/ldconfig libdata/ldconfig32 libdata/pkgconfig libexec sbin share share/aclocal share/applications share/bash-completion share/bash-completion/completions share/dict share/doc share/doc/ja share/emacs share/emacs/site-lisp share/examples share/fish share/fish/vendor_completions.d share/icons share/info share/java share/java/classes share/locale share/locale/af share/locale/af/LC_MESSAGES share/locale/am share/locale/am/LC_MESSAGES share/locale/ar share/locale/ar/LC_MESSAGES share/locale/az share/locale/az/LC_MESSAGES share/locale/be share/locale/be/LC_MESSAGES share/locale/bg share/locale/bg/LC_MESSAGES share/locale/bn share/locale/bn/LC_MESSAGES share/locale/br share/locale/br/LC_MESSAGES share/locale/bs share/locale/bs/LC_MESSAGES share/locale/ca share/locale/ca/LC_MESSAGES share/locale/cs share/locale/cs/LC_MESSAGES share/locale/cy share/locale/cy/LC_MESSAGES share/locale/da share/locale/da/LC_MESSAGES share/locale/de share/locale/de/LC_MESSAGES share/locale/de_AT share/locale/de_AT/LC_MESSAGES share/locale/dk share/locale/dk/LC_MESSAGES share/locale/ee share/locale/ee/LC_MESSAGES share/locale/el share/locale/el/LC_MESSAGES share/locale/en share/locale/en/LC_MESSAGES share/locale/en_AU share/locale/en_AU/LC_MESSAGES share/locale/en_CA share/locale/en_CA/LC_MESSAGES share/locale/en_GB share/locale/en_GB/LC_MESSAGES share/locale/eo share/locale/eo/LC_MESSAGES share/locale/es share/locale/es/LC_MESSAGES share/locale/es_ES share/locale/es_ES/LC_MESSAGES share/locale/es_MX share/locale/es_MX/LC_MESSAGES share/locale/et share/locale/et/LC_MESSAGES share/locale/eu share/locale/eu/LC_MESSAGES share/locale/fa share/locale/fa/LC_MESSAGES share/locale/fa_IR share/locale/fa_IR/LC_MESSAGES share/locale/fi share/locale/fi/LC_MESSAGES share/locale/fr share/locale/fr/LC_MESSAGES share/locale/fr_FR share/locale/fr_FR/LC_MESSAGES share/locale/ga share/locale/ga/LC_MESSAGES share/locale/gl share/locale/gl/LC_MESSAGES share/locale/gu share/locale/gu/LC_MESSAGES share/locale/he share/locale/he/LC_MESSAGES share/locale/hi share/locale/hi/LC_MESSAGES share/locale/hr share/locale/hr/LC_MESSAGES share/locale/hu share/locale/hu/LC_MESSAGES share/locale/id share/locale/id/LC_MESSAGES share/locale/is share/locale/is/LC_MESSAGES share/locale/it share/locale/it/LC_MESSAGES share/locale/ja share/locale/ja/LC_MESSAGES share/locale/ka share/locale/ka/LC_MESSAGES share/locale/kn share/locale/kn/LC_MESSAGES share/locale/ko share/locale/ko/LC_MESSAGES share/locale/li share/locale/li/LC_MESSAGES share/locale/lt share/locale/lt/LC_MESSAGES share/locale/lv share/locale/lv/LC_MESSAGES share/locale/mk share/locale/mk/LC_MESSAGES share/locale/ml share/locale/ml/LC_MESSAGES share/locale/mn share/locale/mn/LC_MESSAGES share/locale/ms share/locale/ms/LC_MESSAGES share/locale/mt share/locale/mt/LC_MESSAGES share/locale/nb share/locale/nb/LC_MESSAGES share/locale/ne share/locale/ne/LC_MESSAGES share/locale/nl share/locale/nl/LC_MESSAGES share/locale/nn share/locale/nn/LC_MESSAGES share/locale/no share/locale/no/LC_MESSAGES share/locale/or share/locale/or/LC_MESSAGES share/locale/pa share/locale/pa/LC_MESSAGES share/locale/pl share/locale/pl/LC_MESSAGES share/locale/pt share/locale/pt/LC_MESSAGES share/locale/pt_BR share/locale/pt_BR/LC_MESSAGES share/locale/pt_PT share/locale/pt_PT/LC_MESSAGES share/locale/ro share/locale/ro/LC_MESSAGES share/locale/ru share/locale/ru/LC_MESSAGES share/locale/sk share/locale/sk/LC_MESSAGES share/locale/sl share/locale/sl/LC_MESSAGES share/locale/sq share/locale/sq/LC_MESSAGES share/locale/sr share/locale/sr/LC_MESSAGES share/locale/sr@Latn share/locale/sr@Latn/LC_MESSAGES share/locale/sv share/locale/sv/LC_MESSAGES share/locale/ta share/locale/ta/LC_MESSAGES share/locale/tg share/locale/tg/LC_MESSAGES share/locale/th share/locale/th/LC_MESSAGES share/locale/tk share/locale/tk/LC_MESSAGES share/locale/tr share/locale/tr/LC_MESSAGES share/locale/uk share/locale/uk/LC_MESSAGES share/locale/uz share/locale/uz/LC_MESSAGES share/locale/vi share/locale/vi/LC_MESSAGES share/locale/wa share/locale/wa/LC_MESSAGES share/locale/zh share/locale/zh/LC_MESSAGES share/locale/zh_CN share/locale/zh_CN/LC_MESSAGES share/locale/zh_CN.GB2312 share/locale/zh_CN.GB2312/LC_MESSAGES share/locale/zh_TW share/locale/zh_TW/LC_MESSAGES share/locale/zh_TW.Big5 share/locale/zh_TW.Big5/LC_MESSAGES share/man share/man/cat1 share/man/cat2 share/man/cat3 share/man/cat4 share/man/cat5 share/man/cat6 share/man/cat7 share/man/cat8 share/man/cat9 share/man/es share/man/es/man7 share/man/es/man8 share/man/fr share/man/fr/man7 share/man/it share/man/it/man7 share/man/it/man8 share/man/ja share/man/ja/man1 share/man/ja/man7 share/man/ja/man8 share/man/man1 share/man/man2 share/man/man3 share/man/man4 share/man/man5 share/man/man6 share/man/man7 share/man/man8 share/man/man9 share/man/manl share/man/mann share/man/ru.KOI8-R share/man/ru.KOI8-R/man1 share/misc share/nls share/nls/C share/nls/af_ZA.ISO8859-1 share/nls/af_ZA.ISO8859-15 share/nls/af_ZA.UTF-8 share/nls/am_ET.UTF-8 share/nls/be_BY.CP1131 share/nls/be_BY.CP1251 share/nls/be_BY.ISO8859-5 share/nls/be_BY.UTF-8 share/nls/bg_BG.CP1251 share/nls/bg_BG.UTF-8 share/nls/ca_ES.ISO8859-1 share/nls/ca_ES.ISO8859-15 share/nls/ca_ES.UTF-8 share/nls/cs_CZ.ISO8859-2 share/nls/cs_CZ.UTF-8 share/nls/da_DK.ISO8859-1 share/nls/da_DK.ISO8859-15 share/nls/da_DK.UTF-8 share/nls/de_AT.ISO8859-1 share/nls/de_AT.ISO8859-15 share/nls/de_AT.UTF-8 share/nls/de_CH.ISO8859-1 share/nls/de_CH.ISO8859-15 share/nls/de_CH.UTF-8 share/nls/de_DE.ISO8859-1 share/nls/de_DE.ISO8859-15 share/nls/de_DE.UTF-8 share/nls/el_GR.ISO8859-7 share/nls/el_GR.UTF-8 share/nls/en_AU.ISO8859-1 share/nls/en_AU.ISO8859-15 share/nls/en_AU.US-ASCII share/nls/en_AU.UTF-8 share/nls/en_CA.ISO8859-1 share/nls/en_CA.ISO8859-15 share/nls/en_CA.US-ASCII share/nls/en_CA.UTF-8 share/nls/en_GB.ISO8859-1 share/nls/en_GB.ISO8859-15 share/nls/en_GB.US-ASCII share/nls/en_GB.UTF-8 share/nls/en_IE.UTF-8 share/nls/en_NZ.ISO8859-1 share/nls/en_NZ.ISO8859-15 share/nls/en_NZ.US-ASCII share/nls/en_NZ.UTF-8 share/nls/en_US.ISO8859-1 share/nls/en_US.ISO8859-15 share/nls/en_US.UTF-8 share/nls/es_ES.ISO8859-1 share/nls/es_ES.ISO8859-15 share/nls/es_ES.UTF-8 share/nls/et_EE.ISO8859-15 share/nls/et_EE.UTF-8 share/nls/fi_FI.ISO8859-1 share/nls/fi_FI.ISO8859-15 share/nls/fi_FI.UTF-8 share/nls/fr_BE.ISO8859-1 share/nls/fr_BE.ISO8859-15 share/nls/fr_BE.UTF-8 share/nls/fr_CA.ISO8859-1 share/nls/fr_CA.ISO8859-15 share/nls/fr_CA.UTF-8 share/nls/fr_CH.ISO8859-1 share/nls/fr_CH.ISO8859-15 share/nls/fr_CH.UTF-8 share/nls/fr_FR.ISO8859-1 share/nls/fr_FR.ISO8859-15 share/nls/fr_FR.UTF-8 share/nls/he_IL.UTF-8 share/nls/hi_IN.ISCII-DEV share/nls/hr_HR.ISO8859-2 share/nls/hr_HR.UTF-8 share/nls/hu_HU.ISO8859-2 share/nls/hu_HU.UTF-8 share/nls/hy_AM.ARMSCII-8 share/nls/hy_AM.UTF-8 share/nls/is_IS.ISO8859-1 share/nls/is_IS.ISO8859-15 share/nls/is_IS.UTF-8 share/nls/it_CH.ISO8859-1 share/nls/it_CH.ISO8859-15 share/nls/it_CH.UTF-8 share/nls/it_IT.ISO8859-1 share/nls/it_IT.ISO8859-15 share/nls/it_IT.UTF-8 share/nls/ja_JP.SJIS share/nls/ja_JP.UTF-8 share/nls/ja_JP.eucJP share/nls/kk_KZ.PT154 share/nls/kk_KZ.UTF-8 share/nls/ko_KR.CP949 share/nls/ko_KR.UTF-8 share/nls/ko_KR.eucKR share/nls/la_LN.ISO8859-1 share/nls/la_LN.ISO8859-15 share/nls/la_LN.ISO8859-2 share/nls/la_LN.ISO8859-4 share/nls/la_LN.US-ASCII share/nls/lt_LT.ISO8859-13 share/nls/lt_LT.ISO8859-4 share/nls/lt_LT.UTF-8 share/nls/nl_BE.ISO8859-1 share/nls/nl_BE.ISO8859-15 share/nls/nl_BE.UTF-8 share/nls/nl_NL.ISO8859-1 share/nls/nl_NL.ISO8859-15 share/nls/nl_NL.UTF-8 share/nls/no_NO.ISO8859-1 share/nls/no_NO.ISO8859-15 share/nls/no_NO.UTF-8 share/nls/pl_PL.ISO8859-2 share/nls/pl_PL.UTF-8 share/nls/pt_BR.ISO8859-1 share/nls/pt_BR.UTF-8 share/nls/pt_PT.ISO8859-1 share/nls/pt_PT.ISO8859-15 share/nls/pt_PT.UTF-8 share/nls/ro_RO.ISO8859-2 share/nls/ro_RO.UTF-8 share/nls/ru_RU.CP1251 share/nls/ru_RU.CP866 share/nls/ru_RU.ISO8859-5 share/nls/ru_RU.KOI8-R share/nls/ru_RU.UTF-8 share/nls/sk_SK.ISO8859-2 share/nls/sk_SK.UTF-8 share/nls/sl_SI.ISO8859-2 share/nls/sl_SI.UTF-8 share/nls/sr_YU.ISO8859-2 share/nls/sr_YU.ISO8859-5 share/nls/sr_YU.UTF-8 share/nls/sv_SE.ISO8859-1 share/nls/sv_SE.ISO8859-15 share/nls/sv_SE.UTF-8 share/nls/tr_TR.ISO8859-9 share/nls/tr_TR.UTF-8 share/nls/uk_UA.ISO8859-5 share/nls/uk_UA.KOI8-U share/nls/uk_UA.UTF-8 share/nls/zh_CN.GB18030 share/nls/zh_CN.GB2312 share/nls/zh_CN.GBK share/nls/zh_CN.UTF-8 share/nls/zh_CN.eucCN share/nls/zh_HK.Big5HKSCS share/nls/zh_HK.UTF-8 share/nls/zh_TW.Big5 share/nls/zh_TW.UTF-8 share/pixmaps share/sgml share/skel share/xml share/zsh share/zsh/site-functions tests www; do
    mkdir -p "$STAGEDIR$PREFIX/$_d"
done

# DISTDIR: the distfiles, under DIST_SUBDIR, for recipes that install a distfile as it is.
DISTDIR="$WRKDIR/distfiles"
mkdir -p "$DISTDIR/${DIST_SUBDIR:-.}"
for f in $SRC_DISTS; do ln -s "$(abs "$f")" "$DISTDIR/${DIST_SUBDIR:-.}/$(basename "$f")"; done
# EXTRACT_ONLY: the distfiles the framework unpacks (all of them unless the port says otherwise).
extract_list() {
    if [ -z "${EXTRACT_ONLY_SET:-}" ]; then printf '%s\n' $SRC_DISTS; return; fi
    for _f in $SRC_DISTS; do for _e in ${EXTRACT_ONLY:-}; do [ "$(basename "$_f")" = "$_e" ] && printf '%s\n' "$_f"; done; done
    return 0
}
# Source tree: unpack the distfiles (all of them, as the ports framework does) into a work directory.
mkdir -p "$WRKDIR/work"
if [ -n "${SRCMARK:-}" ]; then
    # a native port: the repository holds the unpacked tree
    SRCDIR=$(dirname "$(abs "$SRCMARK")")
    cp -RLp "$SRCDIR/." "$WRKDIR/work/"
    rm -f "${WRKDIR:?}/work/.port_root"
else
    if [ "$SYSTEM" = gem ]; then
        # rubygems is part of ruby: a gem command that runs it
        mkdir -p "$WRKDIR/bin"
        printf '#!/bin/sh\nexec ruby -e %s -- "$@"\n' "'require \"rubygems\"; require \"rubygems/gem_runner\"; Gem::GemRunner.new.run(ARGV.to_a)'" >"$WRKDIR/bin/gem"
        chmod +x "$WRKDIR/bin/gem"
        PATH="$WRKDIR/bin:$PATH"; export PATH
        for f in $SRC_DISTS; do RB_USER_INSTALL=yes gem unpack --target="$WRKDIR/work" "$(abs "$f")" >/dev/null; done
    elif [ -n "${DO_EXTRACT:-}" ]; then
        # the port's own do-extract recipe unpacks (or copies) the distfiles; WRKSRC is where the Makefile says it is
        case ${WRKSRC_REL:-${DISTNAME_DIR:-}} in ""|.) WRKSRC="$WRKDIR/work" ;; *) WRKSRC="$WRKDIR/work/${WRKSRC_REL:-$DISTNAME_DIR}" ;; esac
        mkdir -p "$WRKSRC"
        echo "==> do-extract"
        printf '%s\n' "$DO_EXTRACT" >"$WRKDIR/hook.lines"
        while IFS= read -r line; do
            [ -n "$line" ] || continue
            ( cd "$WRKDIR/work" && WRKDIR="$WRKDIR/work" && eval "$line" ) || exit 1
        done <"$WRKDIR/hook.lines"
    elif [ -n "${EXTRACT_COPY:-}" ]; then
        # EXTRACT_CMD=${CP}: the distfiles are used as they are
        mkdir -p "$WRKDIR/work/$EXTRACT_COPY"
        for f in $(extract_list); do cp "$(abs "$f")" "$WRKDIR/work/$EXTRACT_COPY/"; done
    else
        # bsdtar converts the names of the archive to the locale: UTF-8 names fail in the C locale
        for f in $(extract_list); do LC_ALL=C.UTF-8 tar -xf "$(abs "$f")" -C "$WRKDIR/work"; done
    fi
fi
chmod -R u+w "$WRKDIR/work"
n=$(ls -A "$WRKDIR/work" | wc -l | tr -d ' ')
if [ "$n" = 1 ] && [ -d "$WRKDIR/work/$(ls -A "$WRKDIR/work")" ] && [ -z "${NO_STRIP_TOP:-}" ]; then
    WRKSRC="$WRKDIR/work/$(ls -A "$WRKDIR/work")"
else
    WRKSRC="$WRKDIR/work"
fi
if [ -n "${WRKSRC_TOP:-}" ]; then
    # several archives (GH_TUPLE, GL_TUPLE): the default one is WRKSRC, the others move below it (post-extract-gh-<group>)
    WRKSRC="$WRKDIR/work/$WRKSRC_TOP"
    for _m in ${SRC_MOVES:-}; do
        _top=${_m%%:*}; _sub=${_m#*:}
        [ -n "$_sub" ] || continue
        rmdir "$WRKSRC/$_sub" 2>/dev/null || :
        mkdir -p "$(dirname "$WRKSRC/$_sub")"
        mv "$WRKDIR/work/$_top" "$WRKSRC/$_sub"
        ln -s "$(basename "$WRKSRC")/$_sub" "$WRKDIR/work/$_top"
    done
fi
[ -z "${WRKSRC_SUBDIR:-}" ] || WRKSRC="$WRKSRC/$WRKSRC_SUBDIR"
# system recipe: the directory named DISTNAME is WRKSRC when the archive has it (other top-level entries may be beside it)
if [ -n "${DISTNAME_DIR:-}" ] && [ -d "$WRKDIR/work/$DISTNAME_DIR" ]; then WRKSRC="$WRKDIR/work/$DISTNAME_DIR"; fi
# system recipe: WRKSRC is what the Makefile says (WRKDIR/DISTNAME unless NO_WRKSUBDIR or WRKSRC is set)
if [ -n "${WRKSRC_REL:-}" ]; then
    case $WRKSRC_REL in .) WRKSRC="$WRKDIR/work" ;; *) WRKSRC="$WRKDIR/work/$WRKSRC_REL" ;; esac
    mkdir -p "$WRKSRC"
fi

# Files that recipes name by variable (IN_<name>) are given as execroot-relative paths.
for _v in ${NATIVE_INPUTS:-}; do eval "$_v=\$(abs \"\$$_v\")"; done

# FILESDIR: the port's files/ directory.
FILESDIR="$WRKDIR/files"
mkdir -p "$FILESDIR"
for f in ${FILES:-}; do cp "$(abs "$f")" "$FILESDIR/$(basename "$f")"; done

# Dependencies: the install trees of the port's dependencies merged into one prefix.
DEPROOT="$WRKDIR/deproot"
mkdir -p "$DEPROOT$PREFIX"
for d in ${DEP_TREES:-}; do cp -RLp "$(abs "$d")/." "$DEPROOT/"; done
DEPLOCAL="$DEPROOT$PREFIX"

# Java: the JDK (and ant, for USES=java:ant) are host tools of the build for now.  JAVA_HOME is the newest JDK of the
# host that the framework accepts (the Makefile's ${JAVA_HOME} is this variable); ANT_HOME follows the ant on PATH.
if [ -z "${JAVA_HOME:-}" ]; then
    for _v in 25 21 17 11 8; do
        for _b in "$LOCALBASE" /usr/local; do
            if [ -x "$_b/openjdk$_v/bin/javac" ]; then JAVA_HOME="$_b/openjdk$_v"; break 2; fi
        done
    done
fi
if [ -n "${JAVA_HOME:-}" ]; then export JAVA_HOME; PATH="$JAVA_HOME/bin:$PATH"; JAVACMD="$JAVA_HOME/bin/java"; export JAVACMD; fi
_ant=$(command -v ant 2>/dev/null) || _ant=
if [ -n "$_ant" ] && [ -z "${ANT_HOME:-}" ] && [ -d "$(dirname "$_ant")/../share/java/apache-ant" ]; then
    ANT_HOME=$(cd "$(dirname "$_ant")/../share/java/apache-ant" && pwd); export ANT_HOME
fi

# Tools: the toolchain ports (gmake, cmake, ninja, meson, python, cargo ...) are merged into a root of their own and
# put on PATH, with their libraries on LD_LIBRARY_PATH. Scripts in them name /usr/local/bin/<interpreter> in their
# #! line; the copies in this root are rewritten to name the interpreter in the same root.
TOOLROOT="$WRKDIR/toolroot"
TOOLLOCAL="$TOOLROOT$PREFIX"
mkdir -p "$TOOLLOCAL"
for d in ${TOOL_TREES:-}; do cp -RLp "$(abs "$d")/." "$TOOLROOT/"; done
chmod -R u+w "$TOOLROOT"
if [ -n "${TOOL_TREES:-}" ]; then
    for f in "$TOOLLOCAL"/bin/* "$TOOLLOCAL"/sbin/*; do
        [ -f "$f" ] && [ ! -L "$f" ] || continue
        case $(head -c 2 "$f") in
        '#!') sed -i .bak -E "1s,^#![[:space:]]*$PREFIX/,#!$TOOLLOCAL/," "$f"; rm -f "$f.bak" ;;
        esac
    done
fi

# Tool definitions that recipes of the port expect (bsd.port.mk names, defined here as plain commands).
SH=/bin/sh; SED=sed; LN=ln; RM=rm; MV=mv; CP=cp; ECHO=echo; ECHO_CMD=echo; TRUE=true; FIND=find; CHMOD=chmod; TOUCH=touch
MKDIR="mkdir -p"; RMDIR="rmdir"; STRIP_CMD=strip; GMAKE=gmake; CAT=cat; TR=tr; GREP=grep
INSTALL_PROGRAM="install -m 555"; INSTALL_SCRIPT="install -m 555"; INSTALL_DATA="install -m 0644"; INSTALL_MAN="install -m 0644"
INSTALL_LIB="install -m 0644"
SETENV=env
AWK=awk; MAKEINFO=makeinfo; PERL=perl; PYTHON_CMD=python3.12; GREP_CMD=grep; SORT=sort; BASENAME=basename; DIRNAME=dirname
mkdir -p "$WRKDIR/shim"
printf '#!/bin/sh\nexec sed -i "" "$@"\n' >"$WRKDIR/shim/reinplace"; chmod +x "$WRKDIR/shim/reinplace"
REINPLACE_CMD=reinplace
DOCSDIR="$PREFIX/share/doc/${DOCSDIR_NAME:-$PORTNAME}"
EXAMPLESDIR="$PREFIX/share/examples/${DOCSDIR_NAME:-$PORTNAME}"
DATADIR="$PREFIX/share/${DATADIR_NAME:-$PORTNAME}"
ETCDIR="$PREFIX/etc/${PORTNAME}"
WWWDIR="$PREFIX/www/${PORTNAME}"
TEST_WRKSRC=$WRKSRC
# directories the Makefile moved (DATADIR=${PREFIX}/share/foo ...): "NAME=relative/to/prefix" lines
while IFS='=' read -r _k _v; do
    [ -n "$_k" ] || continue
    eval "$_k=\"$PREFIX/$_v\""
done <<EOD
${DIRS:-}
EOD
# COPYTREE_SHARE SRC DEST: copy a tree below DEST (the ports framework macro).
COPYTREE_SHARE='_cpt'
# (as Mk/bsd.port.mk: copy with cpio, then modes 755 for directories and 644 for files; $1 and $3 are word-split on purpose)
_cpt() {
    # shellcheck disable=SC2086
    find -Ed $1 ${3:-} | cpio -dumpl "$2" >/dev/null 2>&1 || return 1
    # shellcheck disable=SC2086
    find -Ed $1 ${3:-} \( -type d -exec sh -c 'cd "$0" && chmod 755 "$@"' "$2" {} + -o -type f -exec sh -c 'cd "$0" && chmod 644 "$@"' "$2" {} + \)
}
export PREFIX LOCALBASE STAGEDIR WRKDIR WRKSRC DISTDIR FILESDIR DOCSDIR EXAMPLESDIR DATADIR ETCDIR

JOBS=${PORT_JOBS:-4}
# need TOOL [PORT]: the tool must come from a toolchain port. With host_tools set (transition) the host PATH may
# provide it; otherwise a missing tool is an error that names the toolchain port to add.
need() {
    p=$(command -v "$1" 2>/dev/null) || p=
    case $p in
    "$TOOLROOT"/*) return 0 ;;
    esac
    if [ -n "$p" ] && [ -n "${HOST_TOOLS:-}" ]; then
        echo "port_build: note: host tool '$1' ($p) is used; not yet a toolchain port" >&2
        return 0
    fi
    # GNU make builds itself without make (its build.sh), so the first gmake needs no host tool: it is built in
    # a copy of the source tree and only used for the real build of the same tree.
    if [ "$1" = gmake ] && [ -x "$WRKSRC/build.sh" ]; then
        echo "==> bootstrapping gmake with build.sh"
        mkdir -p "$WRKDIR/boot/bin" "$WRKDIR/bootsrc"
        cp -Rp "$WRKSRC/." "$WRKDIR/bootsrc/"
        ( cd "$WRKDIR/bootsrc" && CONFIG_SHELL=/bin/sh ./configure --disable-nls --without-guile >/dev/null && ./build.sh >/dev/null ) || exit 2
        cp "$WRKDIR/bootsrc/make" "$WRKDIR/boot/bin/gmake"
        rm -rf "$WRKDIR/bootsrc"
        PATH="$WRKDIR/boot/bin:$PATH"; export PATH
        return 0
    fi
    echo "port_build: tool '$1' is not provided by a toolchain port (add ${2:-$1} to TOOLCHAIN in bazel/toolchain.bzl)" >&2
    exit 2
}

# python3 and python name the interpreter of the python framework (python 3.12)
mkdir -p "$WRKDIR/shim"
if command -v python3.12 >/dev/null 2>&1; then
    for _n in python3 python; do ln -sf "$(command -v python3.12)" "$WRKDIR/shim/$_n"; done
fi
PATH="$WRKDIR/shim:$PATH"; export PATH

# Compiler environment as the ports framework sets it, with dependency prefixes first.
CC=${CC:-cc}; CXX=${CXX:-c++}
CFLAGS="${PORT_CFLAGS:--O2 -pipe}${CFLAGS_EXTRA:+ $CFLAGS_EXTRA}"
CXXFLAGS="$CFLAGS${CXXFLAGS_EXTRA:+ $CXXFLAGS_EXTRA}"
# the dependency trees first, then the host's /usr/local (dependencies of the port not converted yet are installed there)
CPPFLAGS="-I$DEPLOCAL/include -I$LOCALBASE/include${CPPFLAGS_EXTRA:+ $CPPFLAGS_EXTRA}"
LDFLAGS="-L$DEPLOCAL/lib -L$LOCALBASE/lib${LDFLAGS_EXTRA:+ $LDFLAGS_EXTRA}"
PKG_CONFIG_PATH="$DEPLOCAL/libdata/pkgconfig:$DEPLOCAL/lib/pkgconfig:$DEPLOCAL/share/pkgconfig:$LOCALBASE/libdata/pkgconfig:$LOCALBASE/share/pkgconfig"
PATH="$TOOLLOCAL/bin:$TOOLLOCAL/sbin:$DEPLOCAL/bin:$PATH:/sbin:/usr/sbin"
LD_LIBRARY_PATH="$TOOLLOCAL/lib:$DEPLOCAL/lib${PORT_LOCALBASE:+:$PORT_LOCALBASE/lib}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
PYTHONPATH="$DEPLOCAL/lib/python3.12/site-packages${PYTHONPATH:+:$PYTHONPATH}"
export CC CXX CFLAGS CXXFLAGS CPPFLAGS LDFLAGS PKG_CONFIG_PATH PATH LD_LIBRARY_PATH PYTHONPATH
# perl modules of the dependencies
PERL5LIB="$DEPLOCAL/lib/perl5/site_perl:$DEPLOCAL/lib/perl5/site_perl/mach/${PERL_VER:-5.42}${PERL5LIB:+:$PERL5LIB}"
export PERL5LIB PERL_USE_UNSAFE_INC=1
SITE_PERL_REL=lib/perl5/site_perl; SITE_ARCH_REL=lib/perl5/site_perl/mach/${PERL_VER:-5.42}
GEM_HOME_DEPS="$DEPLOCAL/lib/ruby/gems/${RUBY_VER:-3.4}"
# MAKE_ENV / CONFIGURE_ENV style variables
eval "${ENV_EXPORTS:-:}"

run_hooks() { # name script
    [ -n "$2" ] || return 0
    echo "==> $1"
    printf '%s\n' "$2" >"$WRKDIR/hook.lines"
    while IFS= read -r line; do
        [ -n "$line" ] || continue
        ( cd "$WRKSRC" && WRKDIR="$WRKDIR/work" && eval "$line" ) || exit 1
    done <"$WRKDIR/hook.lines"
}

# GO_MODULE (Mk/Uses/go.mk go-post-extract, before the patches so that they can patch vendor/): the dependency modules
# pinned in bazel/golock are a file:// module proxy, and tidy and vendor read that and nothing else
if [ -n "${GOMODULE:-}" ]; then
    _go=go$(printf %s "${GO_VERSION:-1.27}" | tr -d .)
    command -v "$_go" >/dev/null 2>&1 || _go=go
    need "$_go" "go$(printf %s "${GO_VERSION:-1.27}" | tr -d .)"
    echo "==> vendoring the Go modules"
    mkdir -p "$WRKDIR/goproxy"
    for f in ${GOMODFILES:-}; do
        rel=${f#*/gomod/}
        mkdir -p "$WRKDIR/goproxy/$(dirname "$rel")"
        cp "$(abs "$f")" "$WRKDIR/goproxy/$rel"
        case $rel in
        *.mod) printf '{"Version":"%s","Time":"2000-01-01T00:00:00Z"}' "$(basename "$rel" .mod)" >"$WRKDIR/goproxy/${rel%.mod}.info" ;;
        esac
    done
    ( cd "$WRKSRC" && GOPATH="$WRKDIR/gopath" GOCACHE="$WRKDIR/gocache" GOTMPDIR="$WRKDIR" GOFLAGS=-modcacherw GOPROXY="file://$WRKDIR/goproxy" \
        GOSUMDB=off GOTOOLCHAIN=local GO111MODULE=on "$_go" mod tidy -e && \
      GOPATH="$WRKDIR/gopath" GOCACHE="$WRKDIR/gocache" GOTMPDIR="$WRKDIR" GOFLAGS=-modcacherw GOPROXY="file://$WRKDIR/goproxy" \
        GOSUMDB=off GOTOOLCHAIN=local GO111MODULE=on \
        sh -c 'if [ -n "$1" ]; then exec "$0" mod vendor -e; fi' "$_go" "${GOMODFILES:-}" ) || exit 1
    chmod -R u+w "$WRKDIR/gopath" 2>/dev/null || :
fi
run_hooks post-extract "${POST_EXTRACT:-}"
run_hooks pre-patch "${PRE_PATCH:-}"
# USES=dos2unix (Mk/Uses/dos2unix.mk, order 200, before the patches): "all", "files F...", "regex R" or "glob G..." of DOS2UNIX
if [ -n "${DOS2UNIX:-}" ]; then
    echo "==> dos2unix"
    _cr=$(printf '\r')
    set -- $DOS2UNIX
    _mode=$1; shift
    case $_mode in
    all) find "$WRKSRC" -type f -print0 | xargs -0 sed -i '' -e "s/$_cr\$//" ;;
    files) ( cd "$WRKSRC" && echo "$@" | xargs sed -i '' -e "s/$_cr\$//" ) ;;
    regex) find -E "$WRKSRC" -type f -iregex "$1" -print0 | xargs -0 sed -i '' -e "s/$_cr\$//" ;;
    glob) for _g in "$@"; do find "$WRKSRC" -type f -name "$_g" -print0 | xargs -0 sed -i '' -e "s/$_cr\$//"; done ;;
    esac
fi
# Patches: port files/patch-* (-p0, relative to WRKSRC) then PATCHFILES with their own strip option.
find "$WRKDIR/work" -type f -name '*.orig' 2>/dev/null | sort >"$WRKDIR/orig.before"
for e in ${EXTRA_PATCHES:-}; do   # EXTRA_PATCHES: files of files/, before the patch-* files
    echo "==> patch $e"
    patch -d "$WRKSRC" -E -t -s -p0 <"$FILESDIR/$e"
done
for p in ${PATCHES:-}; do
    echo "==> patch $(basename "$p")"
    patch -d "$WRKSRC" -E -t -s -p0 <"$(abs "$p")"
done
for e in ${DIST_PATCHES:-}; do # file=-p1
    f=${e%%=*}; o=${e#*=}
    echo "==> patch $(basename "$f") $o"
    case $f in
    *.gz) gzip -dc "$(abs "$f")" ;;
    *.bz2) bzip2 -dc "$(abs "$f")" ;;
    *.xz) xz -dc "$(abs "$f")" ;;
    *) cat "$(abs "$f")" ;;
    esac | patch -d "$WRKSRC" -E -t -s $o
done
# patch(1) leaves .orig backups of what it changed; they are not part of the sources
find "$WRKDIR/work" -type f -name '*.orig' 2>/dev/null | sort | comm -13 "$WRKDIR/orig.before" - | while IFS= read -r _b; do rm -f "${_b:?}"; done
for g in ${SHEBANG_FILES:-}; do
    for f in "$WRKSRC"/$g; do   # SHEBANG_FILES may name globs
        [ -f "$f" ] || continue
        sed -i .bak -E "1s,^#![[:space:]]*[^[:space:]]*(python[0-9.]*|perl[0-9.]*|env[[:space:]]+python[0-9.]*),#!/usr/local/bin/${SHEBANG_INTERP:-python3.12}," "$f"
        rm -f "$f.bak"
    done
done
find "$WRKSRC" -type f \( -name '*.bak' -o -name '*.orig' \) 2>/dev/null | sort >"$WRKDIR/bak.before"
run_hooks post-patch "${POST_PATCH:-}"
# backups made by the post-patch recipes (sed -i .bak) are not part of the sources
find "$WRKSRC" -type f \( -name '*.bak' -o -name '*.orig' \) 2>/dev/null | sort | comm -13 "$WRKDIR/bak.before" - | while IFS= read -r _b; do rm -f "$_b"; done
run_hooks pre-configure "${PRE_CONFIGURE:-}"

# USES=autoreconf: Mk/Uses/autoreconf.mk (order 470, before patch-libtool): regenerate configure.
if [ -n "${AUTORECONF:-}" ]; then
    echo "==> autoreconf"
    need autoreconf
    for _f in AUTHORS ChangeLog INSTALL NEWS README; do [ -e "$WRKSRC/$_f" ] || touch "$WRKSRC/$_f"; done
    ( cd "$WRKSRC" && DEFAULT_AUTOCONF="$AUTORECONF" autoreconf -f -i ${AUTORECONF_ARGS:-} ) || exit 1
fi

# USES=libtool: what Mk/Uses/libtool.mk does before configure (patch-libtool, order 480): configure and ltconfig learn
# FreeBSD's ELF shared libraries, ltmain.sh the version style. Without it old libtool builds static libraries only.
if [ -n "${LIBTOOL:-}" ]; then
    echo "==> patch-libtool"
    cat >"$WRKDIR/libtool-configure.sed" <<'LTEOF'
/dragonfly\*/!s/^ *freebsd\*[ )]/dragonfly* | &/
/gcc_dir=\\`/s/gcc /$CC /
/gcc_ver=\\`/s/gcc /$CC /
/link_all_deplibs[0-9A-Z_]*=/s/=unknown/=no/
/archive_expsym_cmds[0-9A-Z_]*=.$CC.*-retain-/ { s/-retain-symbols-file/-version-script/; s/$export_symbols/$lib-ver/; s/$CC/echo "{ global:" > $lib-ver~ sed -e "s|$|;|" < $export_symbols >> $lib-ver~ echo "local: *; };" >> $lib-ver~&/; }
/objformat=/s/echo aout/echo elf/
/STRIP -V/s/"GNU strip"/"strip"/
/freebsd-elf\*)/,/;;/ { /deplibs_check_method=/s/=.*/=pass_all/; /library_names_spec=.*\.so/ s/=.*/='$libname$release.so$versuffix $libname$release.so$major $libname.so' soname_spec='$libname$release.so$major'/; /library_names_spec=.*shared_ext/ s/=.*/='$libname$release$shared_ext$versuffix $libname$release$shared_ext$major $libname$shared_ext' soname_spec='$libname$release$shared_ext$major'/; }
LTEOF
    cat >"$WRKDIR/libtool-ltmain.sed" <<'LTEOF'
/case $version_type in/,+2 s/darwin|linux|/darwin|freebsd-elf|linux|/
/freebsd-elf)/,+2 { /major=/s/=.*/=.$(($current - $age))/; /versuffix=/s/=.*/="$major.$age.$revision"/; }
/if.*linkmode.*prog.*mode.*!= relink/s/if.*;/if :;/
/if.*prog.*linkmode.*relink !=.*mode/s/if.*;/if :;/
/if.*linkmode.*prog.*mode.* = relink/s/||.*;/;/
/if.*prog.*linkmode.*relink = .*mode/s/||.*;/;/
s/|-p|-pg|/|-B*|-fstack-protector*|-fuse-ld=*|-p|-pg|/
LTEOF
    find "$WRKDIR" \( -name configure -o -name ltconfig \) -type f | while IFS= read -r _i; do
        sed -i .libtool.bak -f "$WRKDIR/libtool-configure.sed" "$_i" && touch -mr "$_i.libtool.bak" "$_i"
        rm -f "$_i.libtool.bak"
    done
    find "$WRKDIR" -type f -name ltmain.sh | while IFS= read -r _i; do
        sed -i '' -f "$WRKDIR/libtool-ltmain.sed" "$_i"
    done
fi

CONFIGURE_ARGV=${CONFIGURE_ARGS:-}
MAKE_ARGV=${MAKE_ARGS:-}
CMAKE_ARGV=${CMAKE_ARGS:-}
MESON_ARGV=${MESON_ARGS:-}

case $SYSTEM in
stage)
    :
    ;;
recipe)
    # No upstream build system: the port's own recipes (do-configure, do-build, do-install) are the whole build.
    # They are explicit command lines translated from the Makefile (Tools/bazel/recipes.py).
    run_hooks do-configure "${DO_CONFIGURE:-}"
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    run_hooks do-build "${DO_BUILD:-}"
    run_hooks post-build "${POST_BUILD:-}"
    ;;
make)
    need gmake
    run_hooks pre-build "${PRE_BUILD:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else
    echo "==> gmake ${BUILD_TARGET:-all}"
    ( cd "$WRKSRC/${BUILD_SUBDIR:-.}" && eval "gmake -j$JOBS $MAKE_ARGV ${BUILD_TARGET:-}" )
    fi
    run_hooks post-build "${POST_BUILD:-}"
    if [ -z "${DO_INSTALL:-}" ]; then
    echo "==> gmake ${INSTALL_TARGET:-install}"
    ( cd "$WRKSRC/${INSTALL_SUBDIR:-.}" && eval "gmake $MAKE_ARGV DESTDIR=\"$STAGEDIR\" ${INSTALL_TARGET:-install}" )
    fi
    ;;
gnu_configure)
    need gmake
    echo "==> configure"
    _gnu=
    [ -z "${GNU_ARGS:-}" ] || _gnu="--prefix=$PREFIX --mandir=$PREFIX/share/man --infodir=$PREFIX/share/info --build=$(uname -p | sed s/amd64/x86_64/)-portbld-freebsd16.0"
    ( cd "$WRKSRC/${CONFIGURE_SUBDIR:-.}" && CONFIG_SHELL=/bin/sh eval "./${CONFIGURE_SCRIPT:-configure} $_gnu $CONFIGURE_ARGV" ) \
        || { tail -50 "$WRKSRC/${CONFIGURE_SUBDIR:-.}/config.log" >&2 || true; exit 1; }
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else
    echo "==> gmake ${BUILD_TARGET:-all}"
    ( cd "$WRKSRC/${BUILD_SUBDIR:-.}" && eval "gmake -j$JOBS $MAKE_ARGV ${BUILD_TARGET:-}" )
    fi
    run_hooks post-build "${POST_BUILD:-}"
    if [ -z "${DO_INSTALL:-}" ]; then
    echo "==> gmake ${INSTALL_TARGET:-install}"
    ( cd "$WRKSRC/${INSTALL_SUBDIR:-.}" && eval "gmake $MAKE_ARGV DESTDIR=\"$STAGEDIR\" ${INSTALL_TARGET:-install}" )
    fi
    ;;
cmake)
    need cmake; need ninja
    echo "==> cmake"
    BLD="$WRKDIR/build"
    eval "cmake -S \"$WRKSRC\" -B \"$BLD\" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$PREFIX \
        -DCMAKE_PREFIX_PATH=\"$DEPLOCAL${PORT_LOCALBASE:+;$PORT_LOCALBASE}\" ${KDE_VERSION:+-DCMAKE_MODULE_PATH=\"$DEPLOCAL;$LOCALBASE\"} -DFETCHCONTENT_FULLY_DISCONNECTED:BOOL=ON -DCMAKE_C_COMPILER=$CC -DCMAKE_CXX_COMPILER=$CXX \
        -DCMAKE_C_FLAGS=\"\$CFLAGS\" -DCMAKE_CXX_FLAGS=\"\$CXXFLAGS\" -DTHREADS_HAVE_PTHREAD_ARG:BOOL=YES -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=YES $CMAKE_ARGV"
    run_hooks post-configure "${POST_CONFIGURE:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else ninja -C "$BLD" -j"$JOBS"; fi
    run_hooks post-build "${POST_BUILD:-}"
    [ -n "${DO_INSTALL:-}" ] || DESTDIR="$STAGEDIR" ninja -C "$BLD" install
    ;;
meson)
    need meson; need ninja
    echo "==> meson setup"
    BLD="$WRKDIR/build"
    eval "meson setup \"$BLD\" \"$WRKSRC\" --prefix $PREFIX --localstatedir /var --infodir share/info --auto-features=enabled -Dpython.bytecompile=-1 --buildtype release --strip -Db_colorout=never $MESON_ARGV"
    run_hooks post-configure "${POST_CONFIGURE:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else ninja -C "$BLD" -j"$JOBS"; fi
    run_hooks post-build "${POST_BUILD:-}"
    [ -n "${DO_INSTALL:-}" ] || meson install -C "$BLD" --destdir "$STAGEDIR" --no-rebuild
    ;;
python_pep517)
    need python3.12 python312
    echo "==> PEP 517 build_wheel"
    WHL="$WRKDIR/dist"; mkdir -p "$WHL"
    # devel/py-wheel044 installs wheel below setuptools/_vendor (what setuptools itself imports it from)
    ( cd "$WRKSRC" && PYTHONPATH="$DEPLOCAL/lib/python3.12/site-packages:$DEPLOCAL/lib/python3.12/site-packages/setuptools/_vendor" python3.12 "$(abs "$PYINSTALL")" build "$WHL" )
    mkdir -p "$STAGEDIR$PREFIX/lib/python3.12/site-packages"
    python3.12 "$(abs "$PYINSTALL")" install "$WHL" "$STAGEDIR$PREFIX"
    # byte-compiled files are part of the package (autoplist), as the python framework makes them
    python3.12 -m compileall -q -d "$PREFIX/lib/python3.12/site-packages" -f "$STAGEDIR$PREFIX/lib/python3.12/site-packages"
    python3.12 -O -m compileall -q -d "$PREFIX/lib/python3.12/site-packages" -f "$STAGEDIR$PREFIX/lib/python3.12/site-packages"
    ;;
python_distutils)
    # USES=python with USE_PYTHON=distutils: setup.py config, build and install as Mk/Uses/python.mk runs them
    need python3.12 python312
    # Python 3.12 has no distutils; setuptools provides it through a .pth file, which a PYTHONPATH entry does not run
    # (and a child interpreter, byte_compile's, never sees): a sitecustomize in the path does the same in every process.
    mkdir -p "$WRKDIR/pyshim"
    cat >"$WRKDIR/pyshim/sitecustomize.py" <<'PYEOF'
import os
if os.environ.get("SETUPTOOLS_USE_DISTUTILS", "local") == "local":
    try:
        import _distutils_hack
        _distutils_hack.add_shim()
    except ImportError:
        pass
PYEOF
    PYTHONPATH="$WRKDIR/pyshim:$PYTHONPATH"; export PYTHONPATH
    pysetup() {
        LDSHARED="$CC -shared" PYTHONDONTWRITEBYTECODE= PYTHONOPTIMIZE= python3.12 -c 'import sys; import setuptools; __file__ = sys.argv[1]; sys.argv[0] = __file__; del sys.argv[1]; exec(compile(open(__file__, "rb").read().replace(b"\r\n", b"\n"), __file__, "exec"))' "${PYSETUP:-setup.py}" "$@"
    }
    echo "==> setup.py config"
    ( cd "$WRKSRC/${BUILD_SUBDIR:-.}" && eval "pysetup config $CONFIGURE_ARGV" )
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else
    echo "==> setup.py build"
    ( cd "$WRKSRC/${BUILD_SUBDIR:-.}" && eval "pysetup build $MAKE_ARGV" )
    fi
    run_hooks post-build "${POST_BUILD:-}"
    if [ -z "${DO_INSTALL:-}" ]; then
    echo "==> setup.py install"
    ( cd "$WRKSRC/${INSTALL_SUBDIR:-.}" && pysetup install --record "$WRKDIR/pkg.list" -c -O1 --prefix="$PREFIX" --single-version-externally-managed --root="$STAGEDIR" )
    fi
    ;;
go)
    # USES=go:modules without GO_MODULE: the dependencies are vendored (GH_TUPLE into vendor/), nothing is fetched
    _go=go$(printf %s "${GO_VERSION:-1.27}" | tr -d .)
    command -v "$_go" >/dev/null 2>&1 || _go=go
    need "$_go" "go$(printf %s "${GO_VERSION:-1.27}" | tr -d .)"
    GOBIN_DIR="$WRKDIR/bin"; mkdir -p "$GOBIN_DIR"
    GO_WRKDIR_BIN="$GOBIN_DIR"
    export GOPATH="$WRKDIR/gopath" GOBIN="$GOBIN_DIR" GOCACHE="$WRKDIR/gocache" GOTMPDIR="$WRKDIR" GOFLAGS=-modcacherw \
        GOPROXY=off GOSUMDB=off GOTOOLCHAIN=local GO111MODULE=on GOMAXPROCS="$JOBS"
    export CGO_ENABLED="${CGO_ENABLED:-1}" CGO_CFLAGS="${CGO_CFLAGS:+$CGO_CFLAGS }-I$DEPLOCAL/include -I$LOCALBASE/include" \
        CGO_LDFLAGS="${CGO_LDFLAGS:+$CGO_LDFLAGS }-L$DEPLOCAL/lib -L$LOCALBASE/lib"
    # vendor/modules.txt of a tree whose dependencies were extracted into vendor/ (nothing happens when it has one)
    "$(abs "$NIXTOOL")" gomodtxt "$WRKSRC"
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else
    for t in $GO_TARGET; do
        out=$(basename "$(printf '%s\n' "$t" | sed -Ee 's/^[^:]*:([^:]+).*$/\1/' -e "s/^\.\$/$PORTNAME/")")
        pkg=$(printf '%s\n' "$t" | sed -Ee 's/^([^:]*).*$/\1/' -e "s/^$PORTNAME\$/./")
        echo "==> Building $out from $pkg"
        ( cd "$WRKSRC" && eval "$_go build $GO_BUILDFLAGS -o \"$GOBIN_DIR/$out\" \"\$pkg\"" )
    done
    fi
    run_hooks post-build "${POST_BUILD:-}"
    if [ -z "${DO_INSTALL:-}" ] || [ -n "${GO_DEFAULT_INSTALL:-}" ]; then
    for t in $GO_TARGET; do
        dst=$(printf '%s\n' "$t" | sed -Ee 's/^[^:]*:([^:]+).*$/\1/' -e "s/^\.\$/$PORTNAME/")
        src=$(basename "$dst")
        case $dst in
        /*) dst="$STAGEDIR$dst"; mkdir -p "$(dirname "$dst")" ;;
        *) dst="$STAGEDIR$PREFIX/bin/$src" ;;
        esac
        echo "==> Installing $src as $dst"
        install -m 555 "$GOBIN_DIR/$src" "$dst"
    done
    fi
    ;;
qmake)
    # USES=qmake (Mk/Uses/qmake.mk): qmake generates the makefiles, gmake builds; Qt is the one of the host's prefix
    need gmake
    QTREL=lib/qt${QT_VERSION:-6}
    QTARCH="$LOCALBASE/$QTREL"
    QMAKE_BIN="$QTARCH/bin/qmake"
    QMAKESPEC="$QTARCH/mkspecs/freebsd-clang"
    if [ "${QT_VERSION:-6}" = 6 ]; then QTTOOLS="$LOCALBASE/libexec/qt6"; else QTTOOLS="$QTARCH/bin"; fi
    QMAKE_ENV_EXPORTS=
    _inst=DESTDIR
    case " ${QMAKE_FLAGS:-} " in *' no_env '*) ;; *)
        export QTDIR="$QTARCH" QMAKE="$QMAKE_BIN" MOC="$QTTOOLS/moc" RCC="$QTTOOLS/rcc" UIC="$QTTOOLS/uic" QMAKESPEC
        _inst=INSTALL_ROOT ;;
    esac
    case " ${QMAKE_FLAGS:-} " in
    *' outsource '*) QBLD="$WRKDIR/.build"; QSRC="$WRKSRC" ;;
    *) QBLD="$WRKSRC/${CONFIGURE_SUBDIR:-.}"; QSRC= ;;
    esac
    case " ${QMAKE_FLAGS:-} " in *' norecursive '*) _rec= ;; *) _rec=-recursive ;; esac
    echo "==> qmake"
    mkdir -p "$QBLD"
    ( cd "$QBLD" && eval "\"$QMAKE_BIN\" -spec \"$QMAKESPEC\" QMAKE_CC=\"$CC\" QMAKE_CXX=\"$CXX\" QMAKE_LINK_C=\"$CC\" QMAKE_LINK_C_SHLIB=\"$CC\" \
        QMAKE_LINK=\"$CXX\" QMAKE_LINK_SHLIB=\"$CXX\" QMAKE_CFLAGS=\"\$CPPFLAGS \$CFLAGS\" QMAKE_CXXFLAGS=\"\$CPPFLAGS \$CXXFLAGS\" QMAKE_LFLAGS=\"\$LDFLAGS\" \
        QMAKE_LIBS=\"\" QMAKE_CFLAGS_DEBUG=\"\" QMAKE_CFLAGS_RELEASE=\"\" QMAKE_CXXFLAGS_DEBUG=\"\" QMAKE_CXXFLAGS_RELEASE=\"\" \
        PREFIX=\"$PREFIX\" CONFIG+=release CONFIG-=\"debug separate_debug_info\" $_rec $QMAKE_ARGS $QSRC \
        ${QMAKE_CONFIGURE_ARGS:+-- $QMAKE_CONFIGURE_ARGS}" )
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    if [ -n "${DO_BUILD:-}" ]; then run_hooks do-build "$DO_BUILD"; else
    echo "==> gmake ${BUILD_TARGET:-all}"
    ( cd "$QBLD/${BUILD_SUBDIR:-.}" && eval "gmake -j$JOBS $MAKE_ARGV ${BUILD_TARGET:-}" )
    fi
    run_hooks post-build "${POST_BUILD:-}"
    if [ -z "${DO_INSTALL:-}" ]; then
    echo "==> gmake ${INSTALL_TARGET:-install}"
    ( cd "$QBLD/${INSTALL_SUBDIR:-.}" && eval "gmake $MAKE_ARGV $_inst=\"$STAGEDIR\" ${INSTALL_TARGET:-install}" )
    fi
    ;;
perl_mm)
    need perl
    echo "==> perl $PERL_SCRIPT"
    ( cd "$WRKSRC" && PERL_EXTUTILS_AUTOINSTALL=--skipdeps PERL_MM_USE_DEFAULT=YES \
        eval "perl $PERL_SCRIPT INSTALLDIRS=site CC=\"$CC\" CCFLAGS=\"\$CFLAGS\" LD=\"$CC\" PREFIX=$PREFIX INSTALLPRIVLIB=$PREFIX/lib INSTALLARCHLIB=$PREFIX/lib $CONFIGURE_ARGV" )
    ( cd "$WRKSRC" && perl -pi -e 's/ doc_(perl|site|\$\(INSTALLDIRS\))_install$//' Makefile )
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    need gmake
    ( cd "$WRKSRC" && eval "gmake -j$JOBS $MAKE_ARGV ${BUILD_TARGET:-}" )
    run_hooks post-build "${POST_BUILD:-}"
    ( cd "$WRKSRC" && eval "gmake $MAKE_ARGV DESTDIR=\"$STAGEDIR\" ${INSTALL_TARGET:-install}" )
    ;;
perl_build)
    need perl
    echo "==> perl $PERL_SCRIPT"
    PMAN="$PREFIX/$SITE_PERL_REL"
    EXTRA=""
    case ${PERL_FLAVOR:-modbuild} in modbuild) EXTRA="--perl=$(command -v perl)" ;; esac
    ( cd "$WRKSRC" && PERL_MM_USE_DEFAULT=YES eval "perl $PERL_SCRIPT --install_path lib=\"$PREFIX/$SITE_PERL_REL\" --install_path arch=\"$PREFIX/$SITE_ARCH_REL\" \
        --install_path script=\"$PREFIX/bin\" --install_path bin=\"$PREFIX/bin\" --install_path libdoc=\"$PMAN/man/man3\" --install_path bindoc=\"$PMAN/man/man1\" \
        --destdir \"$STAGEDIR\" $EXTRA --create_packlist 1 CC=\"$CC\" CCFLAGS=\"\$CFLAGS\" LD=\"$CC\" PREFIX=$PREFIX INSTALLPRIVLIB=$PREFIX/lib INSTALLARCHLIB=$PREFIX/lib $CONFIGURE_ARGV" )
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    ( cd "$WRKSRC" && eval "perl ./Build ${BUILD_TARGET:-} $MAKE_ARGV" )
    run_hooks post-build "${POST_BUILD:-}"
    ( cd "$WRKSRC" && eval "perl ./Build ${INSTALL_TARGET:-install} $MAKE_ARGV" )
    ;;
gem)
    need ruby
    export RB_USER_INSTALL=yes
    GEMFILE=$(basename "$(abs "$(echo "$SRC_DISTS" | awk '{print $1}')")")
    echo "==> gem build"
    ( cd "$WRKSRC" && gem spec --ruby "$(abs "$(echo "$SRC_DISTS" | awk '{print $1}')")" >"$PORTNAME.gemspec" )
    run_hooks post-configure "${POST_CONFIGURE:-}"
    run_hooks pre-build "${PRE_BUILD:-}"
    ( cd "$WRKSRC" && gem build --force "$PORTNAME.gemspec" )
    run_hooks post-build "${POST_BUILD:-}"
    GEMS_BASE="$PREFIX/lib/ruby/gems/${RUBY_VER:-3.4}"
    echo "==> gem install"
    if [ -n "${GEM_DOCS:-}" ]; then GDOC="--document rdoc,ri"; else GDOC="--no-document"; fi
    ( cd "$WRKSRC" && eval "gem install -l --no-update-sources --install-dir \"$STAGEDIR$GEMS_BASE\" --ignore-dependencies --bindir=\"$STAGEDIR$PREFIX/bin\" $GDOC \"$GEMFILE\" -- $CONFIGURE_ARGV" )
    rm -rf "${STAGEDIR:?}$GEMS_BASE/build_info/"
    find "$STAGEDIR$GEMS_BASE" -type f -name '*.so' -exec strip {} + 2>/dev/null || true
    find "$STAGEDIR$GEMS_BASE" -type f \( -name mkmf.log -o -name gem_make.out \) -delete
    find "$STAGEDIR$GEMS_BASE/gems/$GEM_NAME/ext" -type f ! -name '*.so' -delete 2>/dev/null || true
    find "$STAGEDIR$GEMS_BASE/gems/$GEM_NAME/ext" -type d -empty -delete 2>/dev/null || true
    rm -rf "${STAGEDIR:?}$GEMS_BASE/cache" 2>/dev/null || true
    rmdir "$STAGEDIR$GEMS_BASE/extensions" 2>/dev/null || true
    rmdir "$STAGEDIR$GEMS_BASE/plugins" 2>/dev/null || true
    [ -n "${GEM_DOCS:-}" ] || rmdir "$STAGEDIR$GEMS_BASE/doc" 2>/dev/null || true
    ;;
cargo)
    need cargo cargo
    echo "==> cargo build"
    VENDOR="$WRKDIR/vendor"; mkdir -p "$VENDOR"
    for c in $CRATES; do
        cf=$(abs "$c"); cn=$(basename "$cf" .crate)
        tar -xf "$cf" -C "$VENDOR"
        sum=$(sha256 -q "$cf")
        printf '{"files":{},"package":"%s"}' "$sum" >"$VENDOR/$cn/.cargo-checksum.json"
    done
    CH="$WRKDIR/cargo-home"; mkdir -p "$CH"
    cat >"$CH/config.toml" <<EOT
[source.crates-io]
replace-with = "vendored-sources"
[source.vendored-sources]
directory = "$VENDOR"
[net]
offline = true
[build]
jobs = $JOBS
EOT
    export CARGO_HOME="$CH" CARGO_TARGET_DIR="$WRKDIR/target"
    for _cp in ${CARGO_PATHS:-.}; do
        ( cd "$WRKSRC" && eval "cargo install --offline --no-track --root \"$STAGEDIR$PREFIX\" --path \"$_cp\" ${CARGO_FLAGS:-} ${CARGO_FEATURES:+--features $CARGO_FEATURES} --locked" )
    done
    rm -f "${STAGEDIR:?}$PREFIX/.crates.toml" "${STAGEDIR:?}$PREFIX/.crates2.json"
    ;;
*)
    echo "port_build: unknown build system '$SYSTEM'" >&2; exit 2 ;;
esac

# Sub files (SUB_FILES): files/NAME.in with %%VAR%% replaced, written to WRKDIR for recipes to install.
printf '%s\n' "${SUB_SED:-}" >"$WRKDIR/sub.sed"
for s in ${SUB_FILES:-}; do
    if [ -f "$FILESDIR/$s.in" ]; then
        # shellcheck disable=SC2086
        sed -e "s|%%PREFIX%%|$PREFIX|g" -e "s|%%LOCALBASE%%|$LOCALBASE|g" -e "s|%%DATADIR%%|$DATADIR|g" -e "s|%%DOCSDIR%%|$DOCSDIR|g" \
            -e "s|%%EXAMPLESDIR%%|$EXAMPLESDIR|g" -e "s|%%WWWDIR%%|$WWWDIR|g" -e "s|%%ETCDIR%%|$ETCDIR|g" -e "s|%%RC_SUBR%%|/etc/rc.subr|g" \
            -e "s|%%PORTNAME%%|$PORTNAME|g" -f "$WRKDIR/sub.sed" -e '/^@comment /d' "$FILESDIR/$s.in" >"$WRKDIR/work/$s"
    else
        cp "$FILESDIR/$s" "$WRKDIR/work/$s"
    fi
done
# fixup-lib-pkgconfig: lib/pkgconfig moves to libdata/pkgconfig; USES=pathfix also patched the sources to install share/pkgconfig there.
if true; then
    for pcd in "$STAGEDIR$PREFIX/lib/pkgconfig" ${PATHFIX:+"$STAGEDIR$PREFIX/share/pkgconfig"}; do
        [ -d "$pcd" ] || continue
        mkdir -p "$STAGEDIR$PREFIX/libdata/pkgconfig"
        for f in "$pcd"/*; do mv "$f" "$STAGEDIR$PREFIX/libdata/pkgconfig/"; done
        rmdir "$pcd"
    done
fi
run_hooks pre-install "${PRE_INSTALL:-}"
run_hooks do-install "${DO_INSTALL:-}"
run_hooks post-install "${POST_INSTALL:-}"
run_hooks post-install-options "${POST_INSTALL_OPTIONS:-}"
run_hooks post-stage "${POST_STAGE:-}"
# USE_RC_SUBR: the rc.d scripts made from files/<name>.in
for i in ${RC_SUBR:-}; do
    mkdir -p "$STAGEDIR$PREFIX/etc/rc.d"
    install -m 555 "$WRKDIR/work/$i" "$STAGEDIR$PREFIX/etc/rc.d/${i%.sh}"
done

# USES=perl5: packlists name installed paths without the stage; empty .bs files and perllocal.pod are not packaged.
if [ -d "$STAGEDIR$PREFIX/$SITE_PERL_REL" ] || [ -d "$STAGEDIR$PREFIX/lib/perl5" ]; then
    find "$STAGEDIR" -name .packlist -exec sed -i .bak "s|^$STAGEDIR||" {} + 2>/dev/null || true
    find "$STAGEDIR" -name .packlist.bak -delete
    find "$STAGEDIR" -name '*.bs' -size 0 -delete 2>/dev/null || true
    rm -f "$STAGEDIR$PREFIX/lib/perl5/${PERL_VER:-5.42}/mach/perllocal.pod"* 2>/dev/null || true
    rmdir -p "$STAGEDIR$PREFIX/lib/perl5/${PERL_VER:-5.42}/mach" 2>/dev/null || true
    [ ! -d "$STAGEDIR$PREFIX/$SITE_PERL_REL/man/man3" ] || find "$STAGEDIR$PREFIX/$SITE_PERL_REL/man/man3" -name '*::README.3' -delete
    [ ! -d "$STAGEDIR$PREFIX/$SITE_PERL_REL" ] || find "$STAGEDIR$PREFIX/$SITE_PERL_REL" -name README.pod -delete
fi

# Manual pages are installed compressed, as the ports framework does (MANCOMPRESSED).
for md in "$STAGEDIR$PREFIX/share/man" "$STAGEDIR$PREFIX/man" "$STAGEDIR$PREFIX/$SITE_PERL_REL/man"; do
    [ -d "$md" ] || continue
    find "$md" -type f ! -name '*.gz' | while IFS= read -r f; do gzip -n -f "$f"; done
    find "$md" -type l ! -name '*.gz' | while IFS= read -r l; do
        t=$(readlink "$l"); rm -f "${l:?}"; ln -s "${t%.gz}.gz" "$l.gz"
    done
done
# INFO: info files are installed compressed, and the directory file is not packaged.
rm -f "${STAGEDIR:?}$PREFIX/share/info/dir"
for i in ${INFO:-}; do
    for f in "$STAGEDIR$PREFIX/share/info/$i.info"*; do [ -f "$f" ] && case $f in *.gz) ;; *) gzip -n -f "$f";; esac; done
done
[ -z "${REMOVE_LA:-}" ] || find "$STAGEDIR" -name '*.la' -delete
# USES=libtool:keepla keeps the .la files but not their dependency_libs
[ -z "${KEEPLA:-}" ] || find "$STAGEDIR" -type f -name '*.la' -exec sed -i '' -e "/dependency_libs=/s/=.*/=''/" {} +
true
