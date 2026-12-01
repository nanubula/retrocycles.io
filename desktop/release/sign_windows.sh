#!/bin/bash
# Authenticode signs Windows files with Azure Artifact Signing (formerly Trusted Signing), through jsign on Linux.
#
#   sign_windows.sh <file or folder>...       a folder: every .exe and .dll under it
#
# Without the service's secrets it signs nothing and says so: a build must work for anyone with the public source, and a release that is
# not signed is only flagged by SmartScreen. Needs the variables below, from the signing account.
#   AZURE_SIGNING_ENDPOINT   e.g. eus.codesigning.azure.net
#   AZURE_SIGNING_ACCOUNT    the signing account
#   AZURE_SIGNING_PROFILE    the certificate profile
#   AZURE_SIGNING_TOKEN      an access token for https://codesigning.azure.net
#   JSIGN_JAR                path to jsign.jar
# REQUIRE_AUTHENTICODE=1: without them it stops with an error (the release workflow, README.md "Code signatures").
set -e
if [ -z "$AZURE_SIGNING_TOKEN" ] || [ -z "$AZURE_SIGNING_ENDPOINT" ] || [ -z "$AZURE_SIGNING_ACCOUNT" ] || [ -z "$AZURE_SIGNING_PROFILE" ]; then
  if [ "${REQUIRE_AUTHENTICODE:-0}" = 1 ]; then
    echo "::error::Authenticode is required, but the Azure Artifact Signing secrets are missing: $*"
    exit 1
  fi
  echo "AUTHENTICODE SKIPPED: no Azure Artifact Signing secrets in this run. These files stay unsigned: $*"
  exit 0
fi
list=()
for target in "$@"; do
  if [ -d "$target" ]; then
    while IFS= read -r -d '' f; do list+=("$f"); done < <(find "$target" -type f \( -name '*.exe' -o -name '*.dll' \) -print0)
  else
    list+=("$target")
  fi
done
[ ${#list[@]} -gt 0 ] || { echo "nothing to sign in: $*"; exit 1; }
java -jar "$JSIGN_JAR" --storetype TRUSTEDSIGNING --keystore "$AZURE_SIGNING_ENDPOINT" --storepass "$AZURE_SIGNING_TOKEN" \
  --alias "$AZURE_SIGNING_ACCOUNT/$AZURE_SIGNING_PROFILE" --alg SHA-256 --tsaurl http://timestamp.acs.microsoft.com --tsmode RFC3161 \
  --replace "${list[@]}"
echo "signed ${#list[@]} files"
