#!/usr/bin/env bash
exec bash "$(dirname "$0")/flash_common.sh" arduino backup "$@"
