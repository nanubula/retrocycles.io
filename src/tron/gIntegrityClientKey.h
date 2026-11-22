#ifndef ArmageTron_GINTEGRITYCLIENTKEY_H
#define ArmageTron_GINTEGRITYCLIENTKEY_H

// See gIntegrityReleaseKey.cpp. Not const: a const array would go into read-only data, and so into the image view.

extern char gIntegrityReleaseId[ 33 ];                //!< "desktop.N", empty in a build from source
extern unsigned char gIntegrityReleaseSeed[ 32 ];     //!< the Ed25519 seed of this release

#endif
