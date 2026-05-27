#!/usr/bin/env bash

set -euo pipefail

arduino-cli compile --fqbn esp32:esp32:esp32s3:PartitionScheme=huge_app .
