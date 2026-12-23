#!/bin/bash
# Lets this Mac run the macOS jobs of one Build, while GitHub has no free Mac.
# Run it in a macOS account made for this, logged in on the screen, without personal files.
# See "Another Mac for Build" in docs/plugin-pipeline.md.
#
#   bash release-runner.sh [number of jobs, 4 for a whole Build]
#
# Each job gets a new copy of GitHub's runner, which signs off after that job.
set -euo pipefail
REPOSITORY=https://github.com/miyako/4d-plugin-4D-View
LABEL=view-release                       # the value of the repository variable MACOS_RELEASE_RUNNER
VERSION=2.339.1
SHA256=7858ee3f0b31047857e4d2a5ab1858ac57dc585152033cc3c806434376826962
ARCHIVE=actions-runner-osx-arm64-$VERSION.tar.gz
FOLDER="$HOME/view-runner"
JOBS=${1:-4}
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

[ "$(uname -m)" = arm64 ] || { echo "This script is for a Mac with Apple silicon." >&2; exit 1; }
[[ "$JOBS" =~ ^[1-9]$ ]] || { echo "Give the number of jobs, 1 to 9." >&2; exit 1; }
for tool in cmake gh python3 git xcrun; do
    command -v "$tool" > /dev/null || { echo "Missing on this Mac: $tool" >&2; exit 1; }
done
xcrun --find notarytool > /dev/null
xcrun --find stapler > /dev/null

mkdir -p "$FOLDER"
cd "$FOLDER"
if [ ! -f "$ARCHIVE" ]; then
    curl --fail --location --silent --show-error -o "$ARCHIVE.part" \
        "https://github.com/actions/runner/releases/download/v$VERSION/$ARCHIVE"
    mv "$ARCHIVE.part" "$ARCHIVE"
fi
echo "$SHA256  $ARCHIVE" | shasum -a 256 -c - > /dev/null || { echo "Not the expected file: $FOLDER/$ARCHIVE" >&2; exit 1; }

TOKEN=
ask() {
    echo "Copy the token from $REPOSITORY/settings/actions/runners/new (after --token)."
    read -r -s -p "Token: " TOKEN
    echo
    [ -n "$TOKEN" ] || { echo "No token." >&2; exit 1; }
}
ask
for ((job = 1; job <= JOBS; job++)); do
    place=$(mktemp -d "$FOLDER/job-XXXXXX")
    tar xzf "$ARCHIVE" -C "$place"
    # A token is good for an hour. Ask again when it is refused.
    until (cd "$place" && ACTIONS_RUNNER_INPUT_TOKEN="$TOKEN" ./config.sh --unattended --ephemeral --disableupdate \
            --no-default-labels --labels "$LABEL" --name "$LABEL-$(basename "$place")" --url "$REPOSITORY"); do
        ask
    done
    echo "Waiting for job $job of $JOBS. Leave this window open. Control-C stops."
    (cd "$place" && caffeinate -i ./run.sh)
done
unset TOKEN
echo "Done: $JOBS jobs. Delete the variable MACOS_RELEASE_RUNNER, then $FOLDER."
