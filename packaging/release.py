#!/usr/bin/env python3

import os
import sys
import glob
import argparse
import subprocess

parser = argparse.ArgumentParser()

parser.add_argument('--podman-dir', required=True,
    help='Directory for podman')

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

run('./build.py',
    '--podman-dir', OPTS.podman_dir,
    '--package-dir', OPTS.package_dir)

files = sorted(glob.glob('%s/*' % OPTS.package_dir))

run('gh', 'release', 'create', OPTS.tag,
    '--notes-file', OPTS.release_notes_file, *files)
