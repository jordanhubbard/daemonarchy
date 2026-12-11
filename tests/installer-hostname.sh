#!/usr/bin/env bash
# The installer asks for the hostname whether the vendored Omarchy setup form
# prompts for it (<= 4.5) or only generates one (4.6, omarchy_generate_hostname).
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
eval "$(sed -n '/^daemonarchy_prompt_hostname() {$/,/^}$/p' "$here/overlay/usr/local/libexec/daemonarchy-installer/configurator")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export TMPDIR=$work

omarchy_form_text() { printf '%s' "$1"; }
notice() { printf '%s\n' "$1" >>"$work/notices"; }
kenv() {
  case $2 in
    smbios.system.maker) echo 'Apple Inc.' ;;
    smbios.system.product) echo 'MacBookPro16,1' ;;
    smbios.system.version) echo '1.0' ;;
  esac
}
# gum input: record the offered default, answer from the queue.
# gum runs inside $(...), so the answer queue lives in a file.
answers() { printf '%s\n' "$@" >"$work/answers"; }
gum() {
  local value='' answer
  while (($#)); do
    if [[ $1 == --value ]]; then value=$2; fi
    shift
  done
  printf '%s\n' "$value" >>"$work/offered"
  [[ -s $work/answers ]] || return 1
  answer=$(head -n 1 "$work/answers")
  sed -i.bak 1d "$work/answers"
  [[ $answer == ESC ]] && return 1
  printf '%s\n' "$answer"
}

# 4.6 form: a generated default from the SMBIOS strings, then the user's answer.
OMARCHY_HOSTNAME_PATTERN='^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?$'
OMARCHY_HOSTNAME_DEFAULT=daemonarchy
username=alex
omarchy_generate_hostname() {
  local vendor product
  vendor=$(<"$OMARCHY_DMI_DIR/sys_vendor")
  product=$(<"$OMARCHY_DMI_DIR/product_name")
  [[ $vendor == 'Apple Inc.' && $product == MacBookPro16,1 ]]
  hostname="$username-apple-macbookpro16"
}
answers '-bad-' 'my-host'
daemonarchy_prompt_hostname
[[ $hostname == my-host ]]
[[ $(head -1 "$work/offered") == alex-apple-macbookpro16 ]]
grep -qx setupForm.hostnameInvalid "$work/notices"
[[ -z $(find "$work" -name 'daemonarchy-dmi.*') ]]

# Accepting the offered default keeps it; Esc goes back to the form.
answers 'alex-apple-macbookpro16'
daemonarchy_prompt_hostname
[[ $hostname == alex-apple-macbookpro16 ]]
answers ESC
if daemonarchy_prompt_hostname; then echo "Esc did not go back" >&2; exit 1; fi

# No generator at all: the fixed default is offered.
unset -f omarchy_generate_hostname
: >"$work/offered"
answers 'box'
daemonarchy_prompt_hostname
[[ $hostname == box && $(cat "$work/offered") == daemonarchy ]]

# An older form that still prompts is used as it is.
omarchy_prompt_hostname() { hostname=from-form; }
daemonarchy_prompt_hostname
[[ $hostname == from-form ]]
echo 'ok: installer hostname step works with and without the form prompt'
