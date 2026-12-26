#!/usr/bin/env python3

import os
import sys
import glob
import shutil
import argparse
import tempfile
import subprocess
import errno
import fcntl
import time

import yaml

parser = argparse.ArgumentParser()

parser.add_argument('config', nargs='?', default=None,
    help='YAML file describing the project and its builds '
         '(default: build.yaml next to this script)')

parser.add_argument('--podman-root',
    help='Podman storage root directory (podman --root)')

parser.add_argument('--podman-run-root',
    help='Podman run root directory (podman --runroot)')

parser.add_argument('--cache-dir',
    help='Directory for the package manager cache')

parser.add_argument('--package-dir', default=os.getcwd(),
    help='Directory where packages will be stored')

parser.add_argument('--ignore-errors', action='store_true',
    help='Ignore errors')

parser.add_argument('--recreate', action='store_true',
    help='Recreate containers before building')

parser.add_argument('--os', action='append',
    help='Only build for OS. Can be specified multiple times')

parser.add_argument('--dry', action='store_true',
    help='Only print out what would be built')

parser.add_argument('--local', action='store_true',
    help='Use the local project tree as source instead of cloning from GitHub')

OPTS = parser.parse_args()

if OPTS.config is None:
    OPTS.config = os.path.join(os.path.dirname(os.path.abspath(__file__)),
        'build.yaml')

if not os.path.isfile(OPTS.config):
    parser.error('YAML file not found: %s' % OPTS.config)

with open(OPTS.config) as f:
    CONFIG = yaml.safe_load(f)

if not isinstance(CONFIG, dict) or not isinstance(CONFIG.get('builds'), list) \
        or 'project' not in CONFIG:
    parser.error('%s: YAML file must contain a "project" key and a "builds" list'
        % OPTS.config)

PROJECT = CONFIG['project']
CONFIG_DIR = os.path.dirname(os.path.abspath(OPTS.config))

if OPTS.local:
    # --local: use the local project tree (the parent of the YAML file's
    # directory) as source instead of cloning from GitHub. package() copies
    # the whole tree into every container; podman cp merges a directory
    # source into an existing destination as <dest>/<basename>, so the tree
    # lands at /tmp/<basename of the project root> and the build script
    # receives it via --source (see package()).
    PROJECT_ROOT = os.path.dirname(CONFIG_DIR)
    LOCAL_SRC = '/tmp/%s' % os.path.basename(PROJECT_ROOT)
else:
    PROJECT_ROOT = None
    LOCAL_SRC = None

def run(*args):
    result = subprocess.run(
        args,
        stderr=sys.stderr,
        stdout=sys.stdout,
        check=False)

    if result.returncode != 0:
        raise Exception('Command `%s` failed' % ' '.join(args))

# Per-distribution-family package manager cache settings.
#
# cache_dir: in-container path of the package manager's cache; mounted from the
#   host when --cache-dir is given so repeat builds reuse downloaded packages.
# exec_before: shell command run inside the container before the build script.
#   apt, dnf and zypper delete their download cache after installing packages
#   by default; the commands below disable that deletion so the mounted cache
#   actually survives between builds (fast repeat builds, no re-downloads).
#   pacman keeps its cache by default, so arch-linux needs none.
CACHE_SETTINGS = {
    # apt: docker images ship /etc/apt/apt.conf.d/docker-clean, whose
    #   Post-Invoke hooks run "apt-get clean" after every dpkg run; removing
    #   those hook lines keeps /var/cache/apt/archives populated.
    'debian': ('/var/cache/apt',
        "sed -i '/Post-Invoke/d' /etc/apt/apt.conf.d/docker-clean"),
    # dnf5: keepcache defaults to False, so downloaded RPMs are deleted after
    #   install; keepcache=True retains them under /var/cache/libdnf5.
    'fedora': ('/var/cache/libdnf5',
        "sed -i '/^[[]main/a keepcache=True' /etc/dnf/dnf.conf"),
    # zypper: keeppackages defaults to 0, so downloaded RPMs are deleted after
    #   install; modifyrepo --keep-packages --all sets keeppackages=1 on every
    #   repo so /var/cache/zypp/packages stays populated.
    'opensuse': ('/var/cache/zypp',
        'zypper modifyrepo --keep-packages --all'),
    # pacman: keeps all downloads by default (CleanMethod only governs manual
    #   `pacman -Sc`), so there is nothing to disable here.
    'arch-linux': ('/var/cache/pacman/pkg', ''),
    # xbps: keeps all downloads by default (xbps.conf: cachedir=var/cache/xbps,
    #   relative to rootdir /), so there is nothing to disable here. Note that
    #   xbps-src installs its build dependencies through a separate cache
    #   (hostdir/repocache-<arch>); void.sh points that at the mounted cache
    #   too (xbps-src -H) so those downloads survive as well.
    'void': ('/var/cache/xbps', ''),
    # apk-tools 3: caches repository indexes by default but deletes the
    #   downloaded package files after installing ("Package cache is not
    #   enabled."); symlinking /etc/apk/cache to /var/cache/apk turns that
    #   directory into the package cache, so the mounted cache survives.
    'alpine': ('/var/cache/apk',
        'ln -sfn /var/cache/apk /etc/apk/cache'),
}

# Default package file glob per distribution family.
PACKAGE_GLOBS = {
    'debian': '*.deb',
    'fedora': '*.rpm',
    'opensuse': '*.rpm',
    'arch-linux': '*.pkg.tar.zst',
    'void': '*.xbps',
    'alpine': '*.apk',
}

def image_cache_subdir(image):
    # Use the image's name:tag (part after the last "/") as cache subdir name,
    # so every distinct image gets its own cache directory.
    return image.rsplit('/', 1)[-1]

def acquire_lock(image):
    # Non-blocking flock on <cache-dir>/locks/<image-cache-subdir>: returns
    # the open file descriptor, or None when another build already holds the
    # lock. Advisory locks are released by closing the fd (or on process
    # exit), so they never go stale. Locking only happens when --cache-dir
    # is given.
    name = image_cache_subdir(image)
    path = os.path.join(OPTS.cache_dir, 'locks', name)
    fd = os.open(path, os.O_CREAT | os.O_RDWR, 0o644)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError as e:
        os.close(fd)
        if e.errno != errno.EWOULDBLOCK:
            raise
        return None
    return fd

class PodMan:
    def __init__(self, root, run_root, name, image, cache_mount=None):
        self.root = root
        self.run_root = run_root
        self.name = name
        self.image = image
        self.cache_mount = cache_mount

    def _run(self, *args):
        # Only pass --root/--runroot when they were given; otherwise podman
        # uses its own default storage locations.
        base = ['podman']
        if self.root is not None:
            base += ['--root', self.root]
        if self.run_root is not None:
            base += ['--runroot', self.run_root]
        run(*(base + list(args)))

    def create(self):
        print('Creating container %s with image %s ...' % (self.name, self.image))
        # The cache mount uses the --mount long syntax: the host source path
        # contains the image reference (e.g. "debian:trixie") with a colon,
        # which the short -v syntax would misparse.
        args = ['create', '--name', self.name]
        if self.cache_mount is not None:
            src, dst = self.cache_mount
            args += ['--mount', 'type=bind,src=%s,dst=%s' % (src, dst)]
        args += [self.image, 'sleep', 'infinity']
        self._run(*args)

    def start(self):
        print('Starting container %s ...' % self.name)
        self._run('start', self.name)

    def stop(self):
        print('Stopping container %s ...' % self.name)
        self._run('stop', '-t', '1', self.name)

    def exec(self, *args):
        print('Container %s: executing ...' % self.name, args)
        self._run('exec', self.name, *args)

    def cp_to_container(self, source, dest):
        print('Copying %s to %s:%s ...' % (source, self.name, dest))
        self._run('cp', source, '%s:%s' % (self.name, dest))

    def cp_from_container(self, source, dest):
        print('Copying %s:%s to %s ...' % (self.name, source, dest))
        self._run('cp', '%s:%s' % (self.name, source), dest)

    def remove(self):
        print('Removing container %s ...' % self.name)
        self._run('rm', self.name)

class ProjectBuild:
    def __init__(self, os, build_script, family, image, project, package_glob):
        self.os = os
        self.build_script = build_script
        self.family = family
        self.image = image
        self.project = project
        self.package_glob = package_glob

        name = '%s-%s' % (self.os, self.project)

        # cache_dir/exec_before come from CACHE_SETTINGS (keyed by family); see
        # the comment there for why exec_before is necessary.
        self.cache_dir, self.exec_before = CACHE_SETTINGS[family]

        # When --cache-dir is given, mount <cache_dir>/<image> from the host
        # into the container's package manager cache directory. Built with
        # string formatting because the `os` parameter shadows the os module.
        self.host_cache = None
        cache_mount = None
        if OPTS.cache_dir is not None:
            self.host_cache = '%s/%s' % (OPTS.cache_dir, image_cache_subdir(image))
            cache_mount = (self.host_cache, self.cache_dir)

        self.podman = PodMan(OPTS.podman_root, OPTS.podman_run_root, name, image,
            cache_mount=cache_mount)

    def build(self):
        if OPTS.recreate:
            try:
                self.podman.remove()
            except:
                pass

        try:
            self.podman.create()
        except:
            pass

        self.package()
        self.copy_package()

    def package(self):
        self.podman.cp_to_container(self.build_script, '/root')

        try:
            self.podman.start()

            # The build script delivers its package to --package-dir and proves
            # it installable with --install --test (the dependency test of the
            # whole matrix).
            args = ['/root/%s' % os.path.basename(self.build_script),
                '--package-dir', '/tmp/packages',
                '--install', '--test']

            if OPTS.local:
                # Copy the whole working tree (including .git) into the
                # container. Remove leftovers of earlier runs first: podman cp
                # merges a directory source into the existing /tmp as
                # /tmp/<basename>, so a stale tree would nest deeper each run.
                self.podman.exec('rm', '-rf', LOCAL_SRC)
                self.podman.cp_to_container(PROJECT_ROOT, '/tmp')
                args += ['--source', LOCAL_SRC]

            # Start from an empty package directory: containers survive between
            # builds, so stale packages from earlier runs would otherwise end
            # up in the host --package-dir.
            self.podman.exec('rm', '-rf', '/tmp/packages')

            # Keep the package manager cache before building (see CACHE_SETTINGS).
            self.podman.exec('sh', '-c', self.exec_before)
            self.podman.exec(*args)
        finally:
            self.podman.stop()

    def copy_package(self):
        with tempfile.TemporaryDirectory() as tempdir:
            self.podman.cp_from_container('/tmp/packages', tempdir)

            pattern = '%s/packages/%s' % (tempdir, self.package_glob)
            files = glob.glob(pattern)

            if not files:
                raise Exception('No package found')
            if len(files) > 1:
                raise Exception('Too much packages found: %s' % files)

            package = files[0]
            package_basename = os.path.basename(package)
            print("Found package: ", package)
            dest_package = '%s/%s-%s' % (OPTS.package_dir, self.os, package_basename)
            print("Copying %s to %s" % (package, dest_package))
            shutil.copy(package, dest_package)

os.makedirs(OPTS.package_dir, exist_ok=True)

builds = []

for entry in CONFIG['builds']:
    for key in ('os', 'family', 'image'):
        if key not in entry:
            parser.error('%s: build entry is missing "%s": %s'
                % (OPTS.config, key, entry))

    family = entry['family']

    if family not in CACHE_SETTINGS:
        parser.error('%s: unknown family "%s" (known families: %s)'
            % (OPTS.config, family, ', '.join(sorted(CACHE_SETTINGS))))

    # Build scripts are resolved relative to the YAML file's directory; an
    # absolute script path is used as-is.
    script = entry.get('script', family + '.sh')
    script_path = os.path.join(CONFIG_DIR, script)

    if not os.path.isfile(script_path):
        parser.error('%s: build script not found: %s' % (OPTS.config, script_path))

    packages = entry.get('packages', PACKAGE_GLOBS[family])

    builds.append(ProjectBuild(entry['os'], script_path, family, entry['image'],
        PROJECT, packages))

if OPTS.cache_dir is not None:
    os.makedirs(OPTS.cache_dir, exist_ok=True)
    os.makedirs(os.path.join(OPTS.cache_dir, 'locks'), exist_ok=True)
    for build in builds:
        os.makedirs(build.host_cache, exist_ok=True)

selected_builds = builds

if OPTS.os:
    selected_builds = filter(lambda rule: rule.os in OPTS.os, selected_builds)

    # An --os value that matches no build entry is an error (rc 1), not a
    # silent no-op: without this check the filter empties the build list and
    # the script exits 0 having built nothing.
    known_os = sorted({rule.os for rule in builds})
    unknown_os = sorted(set(OPTS.os) - set(known_os))
    if unknown_os:
        sys.stderr.write('%s: unknown os: %s (known os: %s)\n'
            % (OPTS.config, ', '.join(unknown_os), ', '.join(known_os)))
        sys.exit(1)

# Bookkeeping of what still needs to be built: a build whose image lock is
# held by a parallel build is skipped for now and stays pending; once built
# (successfully or with errors) it leaves the pending set.
# The loop repeats until nothing is pending anymore, so every build is
# packaged in the end -- nothing is dropped, nothing hangs forever.
pending = list(selected_builds)
while pending:
    progressed = False
    still_pending = []
    for build in pending:
        print('Building %s for %s ...' % (build.project, build.os))
        if OPTS.dry:
            continue

        lock_fd = None
        if OPTS.cache_dir is not None:
            lock_fd = acquire_lock(build.image)
            if lock_fd is None:
                print('Skipping %s for %s: image %s is locked by another build'
                      % (build.project, build.os, build.image))
                still_pending.append(build)
                continue

        try:
            build.build()
        except Exception as e:
            if OPTS.ignore_errors:
                continue
            else:
                raise e
        finally:
            if lock_fd is not None:
                os.close(lock_fd)
        progressed = True

    pending = still_pending
    if pending and not progressed:
        # Everything still pending is locked by a parallel build: wait a
        # moment before the next round instead of spinning.
        time.sleep(1)