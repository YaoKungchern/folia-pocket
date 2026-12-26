#!/bin/bash
SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
exec bash "$SELF_DIR/folia/launcher.sh" "$@"
