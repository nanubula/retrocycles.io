// The release key of this build (L2), alone in this file. It is a release label, not a secret that protects anything by itself.
//
// Writable data on purpose: the image view (gIntegrityImage.h) takes only code and read-only data, so the key is not in the view, the key does not
// change the view, and no challenge can name it. A build from source has the same code and no key.
//
// gIntegrityReleaseKey.inc is empty in the source. desktop/release/l2_release_key.sh writes it for a release: only the key is secret, no build setting is.

#include "gIntegrityClientKey.h"

#include "gIntegrityReleaseKey.inc"
