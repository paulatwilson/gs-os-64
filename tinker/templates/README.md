# Tinker project templates

`tinker init TEMPLATE NAME` and Tinker Workshop's New Project copy one of
these folders to make a new project (docs/workshop-spec.md, "The project
folder"). The Makefile puts them in the tinker package,
`System/Commands/tinker/Libraries/Templates/`. People's own templates go
in `/Home/Documents/Tinker/Templates/`, laid out the same way.

- `template.info`: `description = ...`, shown when choosing. Not copied.
- Everything else is copied. In Tinker files and the icon (TNKR, TNKL, SVG), `%NAME%`
  becomes the project's name.
- On GS/OS, Tinker files have no ending: `source/main.tnkr` here is
  `source/main` (type TNKR) there.
