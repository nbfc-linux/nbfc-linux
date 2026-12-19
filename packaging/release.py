#!/usr/bin/env python3

import os
import sys
import glob
import argparse
import subprocess

parser = argparse.ArgumentParser()

parser.add_argument('--podman-root',
    help='Podman storage root directory (podman --root)')

parser.add_argument('--podman-run-root',
    help='Podman run root directory (podman --runroot)')

parser.add_argument('--cache-dir',
    help='Directory for the package manager cache')

parser.add_argument('--package-dir', required=True,
    help='Directory where packages will be stored')

parser.add_argument('--tag', required=True,
    help='Tag for the release')

parser.add_argument('--release-notes-file', required=True,
    help='File with the release notes')

OPTS = parser.parse_args()

SCRIPT_PATH = os.path.abspath(sys.argv[0])
SCRIPT_DIR = os.path.dirname(SCRIPT_PATH)
os.chdir(SCRIPT_DIR)

def run(*args):
    result = subprocess.run(
        args,
        stderr=sys.stderr,
        stdout=sys.stdout,
        check=False)

    if result.returncode != 0:
        raise Exception('Command `%s` failed' % ' '.join(args))

# Only forward the optional arguments when they were given, so build.py and
# podman fall back to their own defaults otherwise.
build_args = ['./build.py', 'build.yaml', '--package-dir', OPTS.package_dir]
if OPTS.podman_root is not None:
    build_args += ['--podman-root', OPTS.podman_root]
if OPTS.podman_run_root is not None:
    build_args += ['--podman-run-root', OPTS.podman_run_root]
if OPTS.cache_dir is not None:
    build_args += ['--cache-dir', OPTS.cache_dir]

run(*build_args)

files = sorted(glob.glob('%s/*' % OPTS.package_dir))

run('gh', 'release', 'create', OPTS.tag,
    '--notes-file', OPTS.release_notes_file, *files)
