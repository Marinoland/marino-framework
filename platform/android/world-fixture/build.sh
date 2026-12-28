#!/bin/sh
# Build the JVM snapshot command. It uses GraphicsWorld.kt and does not need
# the Android SDK. The result is ./world-fixture in this directory.
set -eu
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
"$here/../gradlew" -p "$here" installFixture
