#pragma once
// One version for the whole project (scripts/check_versions.py checks it against the release tag).
// A build can override it (the [env:cyd_otatest] image, to see an update take effect on the bench).
#ifndef CYD_VERSION
#define CYD_VERSION "0.5.1-rc1"
#endif
