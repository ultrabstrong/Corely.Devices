# Third party code

Vendored verbatim, each in its own folder with its licence. Built with its warnings off and its headers included as system headers, so our warnings apply to our code alone, and kept out of the comment check.

| Folder | Version | Source | Licence |
|---|---|---|---|
| `unity/` | 2.7.0 | [ThrowTheSwitch/Unity](https://github.com/ThrowTheSwitch/Unity/releases/tag/v2.7.0), `src/` and `LICENSE.txt` | MIT |
| `bme280/` | bme280_v3.5.1 (`3ba9abb`) | [boschsensortec/BME280_SensorAPI](https://github.com/boschsensortec/BME280_SensorAPI/tree/bme280_v3.5.1), `bme280.c`, `bme280.h`, `bme280_defs.h` and `LICENSE`; built with `BME280_32BIT_ENABLE`, its integer compensation | BSD 3-Clause |
| `bmp5/` | v1.5.0 (`3bd7c26`) | [boschsensortec/BMP5_SensorAPI](https://github.com/boschsensortec/BMP5_SensorAPI/tree/v1.5.0), `bmp5.c`, `bmp5.h`, `bmp5_defs.h` and `LICENSE`; built in its default floating point mode, since its fixed point mode builds only in the Linux kernel (`div_s64` from `linux/math64.h`) and gives whole degrees | BSD 3-Clause |
| `jsmn/` | commit `25647e6` (v1.1.0 and ten warning and typo fixes) | [zserge/jsmn](https://github.com/zserge/jsmn/tree/25647e692c7906b96ffd2b05ca54c097948e879c), `jsmn.h` and `LICENSE`; `jsmn.c` is ours and builds it with `JSMN_STRICT` | MIT |
| `littlefs/` | v2.11.3 (`6cb4e86`) | [littlefs-project/littlefs](https://github.com/littlefs-project/littlefs/tree/v2.11.3), `lfs.c`, `lfs.h`, `lfs_util.c`, `lfs_util.h` and `LICENSE.md`; built only by the Pico port, with `LFS_NO_MALLOC` | BSD 3-Clause |
| `monocypher/` | 4.0.3 | [LoupVaillant/Monocypher](https://github.com/LoupVaillant/Monocypher/tree/4.0.3), `src/monocypher.c`, `src/monocypher.h`, `src/optional/monocypher-ed25519.c`, `src/optional/monocypher-ed25519.h` and `LICENCE.md` | BSD 2-Clause or CC0, at our choice: BSD 2-Clause |
| `sensirion_gas_index/` | 3.2.2 (`12188f5`) | [Sensirion/gas-index-algorithm](https://github.com/Sensirion/gas-index-algorithm/tree/3.2.2), the fixed point `sensirion_gas_index_algorithm.c` and `.h` and `LICENSE`; the test vectors come from its Rust tests at `2ef9f13` and its Python data at the tag, whose algorithm files differ from the tag only in formatting | BSD 3-Clause |
| `sensirion_i2c/` | embedded-i2c-sht4x 1.1.0 (`8e16a39`) | [Sensirion/embedded-i2c-sht4x](https://github.com/Sensirion/embedded-i2c-sht4x/tree/1.1.0), `sensirion_common.c` and `.h`, `sensirion_config.h`, `sensirion_i2c.c` and `.h`, `sensirion_i2c_hal.h` and `LICENSE`: the shared layer for all three Sensirion drivers, since two copies cannot link into one image; the SGP drivers use only functions it keeps. `c/src/sensors/sensirion_hal.c` is ours and implements the HAL on the I2C port | BSD 3-Clause |
| `sht4x/` | 1.1.0 (`8e16a39`) | [Sensirion/embedded-i2c-sht4x](https://github.com/Sensirion/embedded-i2c-sht4x/tree/1.1.0), `sht4x_i2c.c` and `.h` and `LICENSE` | BSD 3-Clause |
| `sgp40/` | commit `00b90df` (no release tags) | [Sensirion/embedded-i2c-sgp40](https://github.com/Sensirion/embedded-i2c-sgp40/tree/00b90df363195df6afe3c946b1b89dd6153a23a7), `sgp40_i2c.c` and `.h` and `LICENSE` | BSD 3-Clause |
| `sgp41/` | 1.0.0 (`d7ca9fc`) | [Sensirion/embedded-i2c-sgp41](https://github.com/Sensirion/embedded-i2c-sgp41/tree/1.0.0), `sgp41_i2c.c` and `.h` and `LICENSE` | BSD 3-Clause |

The host port takes SHA-256 from mbedTLS in the host image (`libmbedtls-dev`, pinned by the image digest), not vendored code: the public domain SHA-256 first chosen shifts a byte into the sign bit of an `int`, which UndefinedBehaviorSanitizer reports.
