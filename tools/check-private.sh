#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Stop a commit or a push that holds anything personal: paths of this Mac, e-mail addresses, keys, passwords, device
# numbers. Your own words (names, Wi-Fi) go one a line in ~/.config/fm1-private-words, which never leaves this Mac.
#   tools/check-private.sh       (tools/hooks runs it by itself: git config core.hooksPath tools/hooks)
set -eu
cd "$(git rev-parse --show-toplevel)"
T="$(mktemp)"; trap 'rm -f "$T"' EXIT
{
    echo "$HOME"; hostname -s
    scutil --get ComputerName 2>/dev/null || true
    git config --global user.email 2>/dev/null | grep -v noreply || true
    cat "$HOME/.config/fm1-private-words" 2>/dev/null || true
} | awk 'length > 3' > "$T"
bad=0
if git grep --cached -nIiF -f "$T" -- .; then echo "^ a private word or a path of this Mac" >&2; bad=1; fi
if git grep --cached -nIE '/(Users|home)/[A-Za-z]|BEGIN [A-Z ]*PRIVATE KEY|gh[pousr]_[A-Za-z0-9]{20}|github_pat_|AKIA[0-9A-Z]{16}|sk-[A-Za-z0-9_-]{20}|xox[abp]-|[Pp]assword *[=:] *["'"'"'][^"'"'"']+["'"'"']' -- . ':!tools/check-private.sh'; then echo "^ a path, a key or a password" >&2; bad=1; fi
if git grep --cached -nIoE '[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.(com|net|org|io|dev|me|in|edu)' -- . ':!core/licenses' ':!core/firmware' ':!core/LICENS*' ':!LICENSE-rust-libraries.txt'; then echo "^ an e-mail address" >&2; bad=1; fi
if git ls-files | grep -E '\.(jks|keystore|p12|p8|pem|mobileprovision|cer|env|apk|ipa)$|(^|/)(local\.properties|\.env.*)$'; then echo "^ a file that never belongs in a repository" >&2; bad=1; fi
for who in "$(git var GIT_AUTHOR_IDENT)" "$(git var GIT_COMMITTER_IDENT)"; do
    case "$who" in *@users.noreply.github.com*) ;; *) echo "the commit would carry a real e-mail address" >&2; bad=1 ;; esac
done
[ "$bad" = 0 ] && echo "private data: none found" || { echo "STOPPED: nothing was committed or pushed." >&2; exit 1; }
