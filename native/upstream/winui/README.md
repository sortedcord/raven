# WinUI theme resources

`themeresources.xaml` holds the theme dictionaries (Default, HighContrast and Light) of the Windows Runtime's XAML theme resources,
selected from WinUI ([microsoft-ui-xaml](https://github.com/microsoft/microsoft-ui-xaml), MIT): its test resource
`dxaml/test/resources/res/native/tools/XbfResourceDictionaryTest.v2.1.xaml`. The lines are kept as they are, with their copyright and
licence notice; the styles and templates of the source and the entries the test adds that are not theme resources are left out.
`scripts/generate-xaml-theme.py` makes the file from the pinned revision and checks it (`--check`); `provenance.json` records the
source, its hash, the selection and the hash of what was written. `LICENSE` is WinUI's licence at that revision.

raven-xaml carries the file (embedded at build time by `native/guest/raven-xaml/embed.cmake`) as the system's theme resources, where
markup finds `ApplicationPageBackgroundThemeBrush` and the other keys an app's styles name (`native/guest/raven-xaml/theme.c`). The values
are those of later Windows versions, which keep the keys of Windows 8.
