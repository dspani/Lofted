#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p include
{
  echo '#pragma once'
  echo 'static const char kAirportRsaPem[] = R"PEM('
  curl -fsSL https://raw.githubusercontent.com/juhovh/shairplay/master/airport.key
  echo ')PEM";'
} > include/airport_key.h
echo "Wrote include/airport_key.h"
