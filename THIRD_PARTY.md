# Third-party components

## Qt 6

NSCalculator uses Qt 6 Core, Gui, Widgets, Concurrent, Network, and the Qt
platform/image-format plugins deployed by `windeployqt`.

- Project: <https://www.qt.io/>
- Licensing: <https://www.qt.io/licensing/>
- LGPL obligations: <https://www.qt.io/licensing/open-source-lgpl-obligations>

The Qt distribution used for a release determines the applicable license for
each module and plugin. Before redistribution, include the license notices and
texts supplied with that Qt distribution and satisfy the corresponding LGPL,
GPL, or commercial-license terms.

## Fonts

NSCalculator names operating-system fonts as fallbacks (including Segoe UI,
Noto, DejaVu Sans, and Arial Unicode MS). No font files are currently bundled;
the application uses fonts already installed on the user's system.

## Other components

No other third-party runtime libraries or font assets are intentionally
bundled by this source tree. Windows compiler runtimes and Qt runtime files
may be copied into release builds by `windeployqt`; review the resulting
deployment directory and include the notices shipped with those components.

The application itself has no project-level `LICENSE` declaration in this
repository. Confirm its license before publishing a redistributable release.
