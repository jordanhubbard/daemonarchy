# 1.7: help built into the desktop (HELP-170)

Daemonarchy is a desktop system, so its guide and handbook belong in the desktop: present without a network, matching the installed release,
and led by what the reader wants to do.

## Design

1. **One source.** User topics are Markdown in `docs/help/`; the reference is `docs/handbook/`. The `daemonarchy` package renders both while it
   is built, so the pages always describe the release that is installed.
2. **Offline pages.** Static HTML with one style sheet, one script and a search index, under `/usr/share/daemonarchy/help`. No service, no
   network requests.
3. **The reader drives.** A `## Choose: <question>` heading with `###` branches shows the branch the reader picks. Without JavaScript every
   branch is visible.
4. **Quick help in the menu.** A searchable "how do I" mode of the desktop menu, like the keybindings viewer, answering from the same index
   without opening a window.
5. **Live actions.** "Show me" buttons that read this machine's state or open the matching tool. A web page that can run commands is a security
   risk: actions come from a fixed list compiled into the opener, take no arguments from the page, and each asks for confirmation. No general
   command channel exists.
6. **Developer documentation** in the same viewer, linked to the component graph of the farm's web UI.

## Status

- Done (prototype): 1 to 3; **Learn > Daemonarchy Guide** and **Learn > Daemonarchy Handbook**; `daemonarchy-help [page]`; task pages for
  installation, the first login, updates and rollback, and networking; `//pkgs/x11-wm/daemonarchy/help:md2help_test`.
- Open: 4, 5 and 6. Verification on a running desktop (menu entries, browser opening the pages). User chapters of the handbook (installation,
  desktop, networking, storage and snapshots, jails, virtual machines, security).
