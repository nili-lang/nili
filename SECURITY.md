# Security

## Reporting a problem

Please don't open an issue for it. Use [Report a vulnerability](https://github.com/nili-lang/nili/security/advisories/new)
under the Security tab, only the people who look after Nili can read that. A small program or the steps that show the
problem help the most, with what `nili --version` says and the system you are on.

You get an answer there, usually within a week. When it is fixed there is a new release and an advisory that says what
was wrong, with your name if you like. Please keep it to yourself until then.

## What counts

- A program without `ikwid` that reads or writes memory it should not, or a data race in one.
- `std` doing something unsafe with input from outside: http, tls, websockets, json, toml, zip, gzip and the like.
- `nili get`, `nili add`, `nili install` or `nili update` fetching or running something other than what `nili.lock` says,
  or writing outside of their directories.
- `nili caps` not telling that a program reaches files, the network, other programs or the environment.
- `nili check`, `nili fmt`, `nili docs` or the language server running code of the file they look at.
- The installers and the files of a release.

A panic is how Nili stops a program that went wrong, so one is an ordinary bug, and so is a compiler that crashes.
What a program does inside `ikwid`, and in the C code it calls, is up to that program. `nili run`, `nili test` and
`nili install` run or build code on purpose, so only use them on code you trust.

## Versions

Fixes go into the newest release. Older ones don't get them, `nili --version` says which one you have.
