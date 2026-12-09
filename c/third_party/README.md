# Third party code

Vendored verbatim, each in its own folder with its licence. Built with its own warnings as published, not ours, and kept out of the comment check.

| Folder | Version | Source | Licence |
|---|---|---|---|
| `unity/` | 2.7.0 | [ThrowTheSwitch/Unity](https://github.com/ThrowTheSwitch/Unity/releases/tag/v2.7.0), `src/` and `LICENSE.txt` | MIT |
| `jsmn/` | commit `25647e6` (v1.1.0 and ten warning and typo fixes) | [zserge/jsmn](https://github.com/zserge/jsmn/tree/25647e692c7906b96ffd2b05ca54c097948e879c), `jsmn.h` and `LICENSE`; `jsmn.c` is ours and builds it with `JSMN_STRICT` | MIT |
| `monocypher/` | 4.0.3 | [LoupVaillant/Monocypher](https://github.com/LoupVaillant/Monocypher/tree/4.0.3), `src/monocypher.c`, `src/monocypher.h`, `src/optional/monocypher-ed25519.c`, `src/optional/monocypher-ed25519.h` and `LICENCE.md` | BSD 2-Clause or CC0, at our choice: BSD 2-Clause |

The host port takes SHA-256 from mbedTLS in the host image (`libmbedtls-dev`, pinned by the image digest), not vendored code: the public domain SHA-256 first chosen shifts a byte into the sign bit of an `int`, which UndefinedBehaviorSanitizer reports.
| `sensirion_gas_index/` | 3.2.2 (`12188f5`) | [Sensirion/gas-index-algorithm](https://github.com/Sensirion/gas-index-algorithm/tree/3.2.2), the fixed point `sensirion_gas_index_algorithm.c` and `.h` and `LICENSE`; the test vectors come from its Rust tests at `2ef9f13` and its Python data at the tag, whose algorithm files differ from the tag only in formatting | BSD 3-Clause |
