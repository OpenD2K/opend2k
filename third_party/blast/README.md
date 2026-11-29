# blast (zlib licence)

`blast.c` / `blast.h` version 1.3 by Mark Adler, from zlib 1.3.1's `contrib/blast`
(https://github.com/madler/zlib/tree/v1.3.1/contrib/blast), taken unmodified. They decode the PKWARE
Data Compression Library ("implode", DCL) format. Licence: the zlib licence, quoted at the head of both
files. Used by `src/formats/is3.cpp` to unpack the InstallShield 3 archive (`SETUP/SETUP.Z`) of the
original Dune 2000 CD.
