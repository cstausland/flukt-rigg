# Security

## What Rigg runs

Rigg reads and writes Flukt's files, and with `rigg check` sets them up, and with `--run` runs them, with Flukt's library. A design from someone else is therefore a Flukt configuration from someone else: what Flukt's `SECURITY.md` says of those holds here too, in particular of the Lua scripts a configuration may carry. Rigg loads no plugins.

Templates are data, but their starting files are Flukt files, which `rigg check` sets up and runs: treat a template from someone else as such files.

Rigg writes only the files a command names, and the data files beside a vehicle file that `rigg import` and `rigg new` say they write; it does not replace files that are there already unless told to (`--overwrite`).

## Reporting a vulnerability

Please report a vulnerability privately, through GitHub's private vulnerability reporting: the repository's Security tab, "Report a vulnerability". Please do not open a public issue for it. You will get an answer as soon as possible, and credit if you want it.

Fixes go into the newest version; versions before 1.0 are not maintained separately.
