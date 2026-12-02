#!/bin/bash
set -eu
exec bash "$(dirname -- "$0")/../4-C1/test.sh" mix
