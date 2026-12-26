#!/bin/bash
set -e

cd "$(dirname "$0")"
curl -fsSL https://raw.githubusercontent.com/nbfc-linux/build-tool/main/build.py -o build.py
chmod 775 build.py
