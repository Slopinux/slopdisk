# slopdisk status

Only verified facts, current state only: replace outdated text, do not add a log
([AGENTS.md §2](https://github.com/Slopinux/slopinux/blob/main/AGENTS.md)).

## In progress

| Agent / model | Since | Task |
|---|---|---|

## State

### slopdisk

- **State:** INTEGRATION-TESTED
- **Implemented:** `check`, `write`, `grow`, `flush` ([README.md](README.md))
- **Missing:** GPT, disks of 2 TiB or more, sectors of 4096 bytes
- **Builds:** `make slopdisk`; package `slopdisk` with `bin/slopdisk`
- **Tests:** `slopdisk-test` 1095 checks on each of two builds and `slopdisk-qemu-test` with 10 disks PASS
  2026-12-30, on Arch's kernel 7.3.10 and Slopinux's 7.4
- **Known problems:** see below

## Known issues

- After a failed `write` the disk is not empty, so the next try is refused. Slopinux has no tool that erases it.

## Next tasks

1. The release 0.1.1 with the changes since 0.1.0. Its recipe takes the C library from the package `sloplibc`, and it is made with
   SDK 5 ([D-288](https://github.com/Slopinux/slopinux/blob/main/docs/DECISIONS.md)). An owner sets the tag, signs the package and
   publishes it in `dev` and `core`, which have 0.1.0.
