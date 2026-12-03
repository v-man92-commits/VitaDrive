#!/bin/sh
# Host tests (no Vita needed).
set -e
cd "$(dirname "$0")/.."
cc -std=gnu17 -Wall -Wextra -fsanitize=address,undefined -g tests/imageinfo_test.c app/imageinfo.c -o /tmp/vd_imageinfo_test
/tmp/vd_imageinfo_test
