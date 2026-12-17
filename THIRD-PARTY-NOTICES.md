# Third-party notices

SysOverlay's own source code (main.cpp) is licensed under the MIT License
(see LICENSE). The components below are third-party works and remain under
their own licenses.

## PawnIO module: AMDFamily17.bin (embedded in amd_module.h)

- Project: PawnIO.Modules by namazso
- Source: https://github.com/namazso/PawnIO.Modules
- Version embedded: 0.2.12, unmodified signed binary
- License: GNU Lesser General Public License v2.1 or later
  (LGPL-2.1-or-later). Full text: https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html
- The module is a separate work loaded through the PawnIO driver's IOCTL
  interface. Its source code is available from the project above.

## PawnIO driver (not bundled)

- Project: PawnIO by namazso — https://github.com/namazso/PawnIO
- SysOverlay does not bundle or redistribute the PawnIO driver. Users who
  want CPU temperature install it themselves from https://pawnio.eu.
- The driver is licensed GPL-2.0 with an exception permitting independent
  programs that communicate with it solely through its IOCTL interface.
  SysOverlay only talks to the driver through that interface.
