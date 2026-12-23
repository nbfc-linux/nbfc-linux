#!/usr/bin/env python3

"""Generate endpoints/addons.json from the GitHub releases of the addon repos.

For every repo in REPOS the latest release is fetched; its assets are matched
against the per-family package patterns to build the Packages entries. The
Generic entries point at the family build scripts on the main branch.
"""

import json
import re
import sys

import requests

ORG = "nbfc-linux"
BRANCH = "main"

REPOS = [
    "cinnamon-applet-nbfc",
    "gnome-shell-extension-nbfc",
    "mate-applet-nbfc",
    "nbfc-gtk",
    "nbfc-lxqt-tray",
    "nbfc-plasma",
    "nbfc-qt",
    "nbfc-tray",
    "nbfc-xfce4-tray",
    "waybar-nbfc",
]

# Shown after a successful install; taken from the project READMEs.
POST_INSTALL = {
    "cinnamon-applet-nbfc": "Add the applet via right-click on the panel -> 'Add applets to the panel', then enable 'NBFC Linux'.",
    "gnome-shell-extension-nbfc": "Enable the extension: gnome-extensions enable nbfc-linux@localhost",
    "mate-applet-nbfc": "Restart the MATE panel (killall mate-panel; mate-panel &), then right-click -> Add to Panel -> NBFC.",
    "nbfc-lxqt-tray": "Restart the panel (lxqt-panel -q & lxqt-panel &), then add 'NBFC' via Panel preferences -> Add plugins.",
    "nbfc-xfce4-tray": "Restart the panel (xfce4-panel -r), then right-click -> Panel -> Add new items -> NBFC.",
    "nbfc-plasma": "Right-click the task bar -> 'Add Widgets' -> search for 'NBFC'.",
    "waybar-nbfc": "Add the module to ~/.config/waybar/config.jsonc, then restart Waybar.",
    "nbfc-tray": "",
    "nbfc-gtk": "",
    "nbfc-qt": "",
}

# ID_LIKE_REGEX is transcribed from the case patterns of the family build
# scripts; the install command mirrors their install step.
FAMILIES = [
    ("debian",     "debian|ubuntu", "apt install -y ./<FILE>"),
    ("fedora",     "fedora",        "dnf install -y --setopt=tsflags= ./<FILE>"),
    ("opensuse",   "opensuse",      "zypper -n install --allow-unsigned-rpm ./<FILE>"),
    ("arch-linux", "arch",          "pacman -U --noconfirm <FILE>"),
    ("void",       "void",          "xbps-install -y -R . <PKGNAME>"),
    ("alpine",     "alpine",        "apk add --allow-untrusted ./<FILE>"),
]

# Debian-family assets carry a distro tag; the client matches them against the
# ID/VERSION_ID fields of /etc/os-release. Other families match on ID only.
DEBIAN_OS = [
    ("debian",    "13",    r"^debian-trixie-.*\.deb$"),
    ("debian",    "12",    r"^debian-bookworm-.*\.deb$"),
    ("ubuntu",    "22.04", r"^ubuntu-jammy-.*\.deb$"),
    ("ubuntu",    "24.04", r"^ubuntu-noble-.*\.deb$"),
    ("ubuntu",    "26.04", r"^ubuntu-resolute-.*\.deb$"),
    ("linuxmint", "21",    r"^linux-mint-21-.*\.deb$"),
    ("linuxmint", "22",    r"^linux-mint-22-.*\.deb$"),
]

FEDORA_OS = [
    ("fedora", "45", r"^fedora-45-.*\.rpm$"),
    ("fedora", "44", r"^fedora-44-.*\.rpm$"),
    ("fedora", "43", r"^fedora-43-.*\.rpm$"),
]

SUSE_OS    = [("opensuse-tumbleweed", None, r"^opensuse-.*\.rpm$")]
ARCH_OS    = [("arch",                None, r"^arch-linux-.*\.pkg\.tar\.zst$")]
VOID_OS    = [("void",                None, r"^void-.*\.xbps$")]
ALPINE_OS  = [("alpine",              None, r"^alpine-.*\.apk$")]

FAMILY_OS = {
    "debian":     DEBIAN_OS,
    "fedora":     FEDORA_OS,
    "opensuse":   SUSE_OS,
    "arch-linux": ARCH_OS,
    "void":       VOID_OS,
    "alpine":     ALPINE_OS,
}


def fail(msg):
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(1)


def get_json(url):
    res = requests.get(url)
    if res.status_code != 200:
        fail(f"{url}: HTTP {res.status_code}")
    return res.json()


def build_addon(repo):
    release = get_json(f"https://api.github.com/repos/{ORG}/{repo}/releases/latest")

    version = release.get("tag_name")
    if not version:
        fail(f"{repo}: latest release has no tag")

    assets = release.get("assets") or []
    if not assets:
        fail(f"{repo}: latest release has no assets")

    packages = []
    for family, _id_like_regex, command in FAMILIES:
        for os_id, version_id, pattern in FAMILY_OS[family]:
            rx = re.compile(pattern)
            matches = [a for a in assets if rx.match(a["name"] or "")]
            if len(matches) != 1:
                fail(f"{repo}: {len(matches)} assets match {pattern}")
            asset = matches[0]
            entry = {"ID": os_id}
            if version_id is not None:
                entry["VERSION_ID"] = version_id
            entry["URL"] = asset["browser_download_url"]
            entry["Command"] = (command
                .replace("<FILE>", asset["name"])
                .replace("<PKGNAME>", repo))
            packages.append(entry)

    generics = []
    for family, id_like_regex, _command in FAMILIES:
        url = f"https://raw.githubusercontent.com/{ORG}/{repo}/{BRANCH}/packaging/{family}.sh"
        generics.append({
            "ID_LIKE_REGEX": id_like_regex,
            "URL": url,
            "Command": f"./{family}.sh --install",
        })

    description = get_json(f"https://api.github.com/repos/{ORG}/{repo}").get("description") or ""

    return {
        "Name": repo,
        "Description": description,
        "Version": version,
        "PostInstallComment": POST_INSTALL[repo],
        "Packages": packages,
        "Generic": generics,
    }


def main():
    addons = [build_addon(repo) for repo in REPOS]
    path = "endpoints/addons.json"
    with open(path, "w") as f:
        json.dump({"Addons": addons}, f, indent=2)
        f.write("\n")
    print("wrote %s (%d addons)" % (path, len(addons)))


if __name__ == "__main__":
    main()
