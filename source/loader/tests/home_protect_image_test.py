#!/usr/bin/env python3
"""Actual sparse MBR/FAT32 images, independent chain and sector oracle."""
from __future__ import annotations

import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SECTOR = 512
PART_START = 2048
RESERVED = 32
FAT_SECTORS = 513
FATS = 2
SPC = 64  # 32 KiB, as on the owner's cards
CLUSTERS = 65530  # FAT32 by the BPB's actual data-cluster count
PART_SECTORS = RESERVED + FATS * FAT_SECTORS + CLUSTERS * SPC
FAT_START = PART_START + RESERVED
DATA_START = FAT_START + FATS * FAT_SECTORS


def put16(buf: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<H", buf, offset, value)


def put32(buf: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<I", buf, offset, value)


def write_sector(f, lba: int, data: bytes) -> None:
    assert len(data) == SECTOR
    f.seek(lba * SECTOR)
    f.write(data)


def make_image(path: Path, fragment: bool, bad_copy: bool = False,
               too_many_runs: bool = False) -> tuple[list[int], list[int]]:
    game = ([5] + list(range(1000, 5100, 2)) if too_many_runs else
            [5, 130, 260] if fragment else [5, 6, 7])
    save = [10, 390] if fragment else [10, 11]
    unrelated = [600, 601]
    with path.open("wb") as f:
        f.truncate((PART_START + PART_SECTORS) * SECTOR)
        mbr = bytearray(SECTOR)
        mbr[0x1BE] = 0x80
        mbr[0x1C2] = 0x0C
        put32(mbr, 0x1C6, PART_START)
        put32(mbr, 0x1CA, PART_SECTORS)
        mbr[510:512] = b"\x55\xaa"
        write_sector(f, 0, mbr)

        boot = bytearray(SECTOR)
        boot[:3] = b"\xeb\x58\x90"
        boot[3:11] = b"MSDOS5.0"
        put16(boot, 11, SECTOR)
        boot[13] = SPC
        put16(boot, 14, RESERVED)
        boot[16] = FATS
        boot[21] = 0xF8
        put32(boot, 32, PART_SECTORS)
        put32(boot, 36, FAT_SECTORS)
        put32(boot, 44, 2)  # root directory cluster
        put16(boot, 48, 1)  # FSInfo
        put16(boot, 50, 6)  # backup boot sector
        boot[64] = 0x80
        boot[66] = 0x29
        put32(boot, 67, 0x26092601)
        boot[71:82] = b"HOME TEST  "
        boot[82:90] = b"FAT32   "
        boot[510:512] = b"\x55\xaa"
        write_sector(f, PART_START, boot)
        write_sector(f, PART_START + 6, boot)
        info = bytearray(SECTOR)
        put32(info, 0, 0x41615252)
        put32(info, 484, 0x61417272)
        put32(info, 488, CLUSTERS - 8)
        put32(info, 492, 62)
        put32(info, 508, 0xAA550000)
        write_sector(f, PART_START + 1, info)
        write_sector(f, PART_START + 7, info)

        fat = bytearray(FAT_SECTORS * SECTOR)
        def link(chain: list[int]) -> None:
            for current, following in zip(chain, chain[1:] + [0x0FFFFFFF]):
                put32(fat, current * 4, following)
        put32(fat, 0, 0x0FFFFFF8)
        put32(fat, 4, 0xFFFFFFFF)
        link([2])
        link(game)
        link(save)
        link(unrelated)
        for copy in range(FATS):
            data = bytearray(fat)
            if bad_copy and copy == 1:
                put32(data, game[-1] * 4, 0)
            f.seek((FAT_START + copy * FAT_SECTORS) * SECTOR)
            f.write(data)

        root = bytearray(SECTOR)
        for idx, (name, chain, size) in enumerate(
            [(b"GAME    NDS", game, len(game) * SPC * SECTOR - 1),
             (b"GAME    SAV", save, 2 * SPC * SECTOR),
             (b"OTHER   TXT", unrelated, 2 * SPC * SECTOR)]
        ):
            pos = idx * 32
            root[pos:pos + 11] = name
            root[pos + 11] = 0x20
            put16(root, pos + 20, chain[0] >> 16)
            put16(root, pos + 26, chain[0] & 0xFFFF)
            put32(root, pos + 28, size)
        write_sector(f, DATA_START, root)
        for chain, marker in [(game, b"G"), (save, b"S"), (unrelated, b"U")]:
            for idx, cluster in enumerate(chain):
                block = bytearray(SECTOR)
                block[:1] = marker
                put32(block, 4, idx)
                write_sector(f, DATA_START + (cluster - 2) * SPC, block)
    return game, save


def make_fat16_image(path: Path, bad_copy: bool = False) -> tuple[list[int], list[int], int, int]:
    """A separate real FAT16 volume exercises two-byte links and its fixed root."""
    clusters, reserved, fat_sectors, root_sectors = 5000, 1, 20, 32
    total = reserved + 2 * fat_sectors + root_sectors + clusters * SPC
    fat_start = PART_START + reserved
    root_start = fat_start + 2 * fat_sectors
    data_start = root_start + root_sectors
    game, save = [5, 300, 6], [10, 390]
    with path.open("wb") as f:
        f.truncate((PART_START + total) * SECTOR)
        mbr = bytearray(SECTOR)
        mbr[0x1BE] = 0x80
        mbr[0x1C2] = 0x06
        put32(mbr, 0x1C6, PART_START)
        put32(mbr, 0x1CA, total)
        mbr[510:512] = b"\x55\xaa"
        write_sector(f, 0, mbr)
        boot = bytearray(SECTOR)
        boot[:3] = b"\xeb\x3c\x90"
        boot[3:11] = b"MSDOS5.0"
        put16(boot, 11, SECTOR)
        boot[13] = SPC
        put16(boot, 14, reserved)
        boot[16] = 2
        put16(boot, 17, 512)
        boot[21] = 0xF8
        put16(boot, 22, fat_sectors)
        put32(boot, 32, total)
        boot[36] = 0x80
        boot[38] = 0x29
        boot[54:62] = b"FAT16   "
        boot[510:512] = b"\x55\xaa"
        write_sector(f, PART_START, boot)
        fat = bytearray(fat_sectors * SECTOR)
        put16(fat, 0, 0xFFF8)
        put16(fat, 2, 0xFFFF)
        for chain in (game, save):
            for current, following in zip(chain, chain[1:] + [0xFFFF]):
                put16(fat, current * 2, following)
        for copy in range(2):
            data = bytearray(fat)
            if bad_copy and copy == 1:
                put16(data, game[-1] * 2, 0)
            f.seek((fat_start + copy * fat_sectors) * SECTOR)
            f.write(data)
        root = bytearray(SECTOR)
        for idx, (name, chain, size) in enumerate(
            [(b"GAME    NDS", game, 3 * SPC * SECTOR - 1),
             (b"GAME    SAV", save, 2 * SPC * SECTOR)]
        ):
            pos = idx * 32
            root[pos:pos + 11] = name
            root[pos + 11] = 0x20
            put16(root, pos + 26, chain[0])
            put32(root, pos + 28, size)
        write_sector(f, root_start, root)
        for chain, marker in ((game, b"G"), (save, b"S")):
            for idx, cluster in enumerate(chain):
                block = bytearray(SECTOR)
                block[:1] = marker
                put32(block, 4, idx)
                write_sector(f, data_start + (cluster - 2) * SPC, block)
    return game, save, fat_start, root_start


def read_truth(path: Path) -> tuple[list[int], list[int], list[int]]:
    with path.open("rb") as f:
        f.seek(DATA_START * SECTOR)
        root = f.read(SECTOR)
        chains = []
        for pos in (0, 32, 64):
            cluster = struct.unpack_from("<H", root, pos + 26)[0]
            cluster |= struct.unpack_from("<H", root, pos + 20)[0] << 16
            chain = []
            while cluster < 0x0FFFFFF8:
                assert 2 <= cluster < CLUSTERS + 2 and cluster not in chain
                chain.append(cluster)
                f.seek(FAT_START * SECTOR + cluster * 4)
                cluster = struct.unpack("<I", f.read(4))[0] & 0x0FFFFFFF
            chains.append(chain)
        return chains[0], chains[1], chains[2]


def parse_output(output: str) -> tuple[list[int], set[int], list[tuple[int, int, int]]]:
    lines = output.splitlines()
    geometry = list(map(int, next(line for line in lines if line.startswith("GEOM ")).split()[1:]))
    runs = [tuple(map(int, line.split()[1:])) for line in lines if line.startswith("RUN ")]
    assert geometry[:8] == [PART_START, PART_SECTORS, FAT_START, FAT_SECTORS,
                            FATS, 4, DATA_START, SPC]
    assert geometry[8:12] == [CLUSTERS, PART_START + 1, 0, 0]
    assert geometry[12] == len(runs)
    assert runs == sorted(runs)
    protected = [cluster for first, count, _ in runs for cluster in range(first, first + count)]
    fat_sectors = {FAT_START + copy * FAT_SECTORS + cluster * 4 // SECTOR
                   for copy in range(FATS) for cluster in protected}
    return protected, fat_sectors, runs


def assert_oracle(protected: list[int], fat_sectors: set[int],
                  runs: list[tuple[int, int, int]], chains: list[list[int]]) -> None:
    truth = [cluster for chain in chains for cluster in chain]
    assert len(protected) == len(set(protected)), "duplicate protected cluster"
    assert set(protected) == set(truth), "missed or unrelated protected cluster"
    expected_fat = {FAT_START + copy * FAT_SECTORS + cluster * 4 // SECTOR
                    for copy in range(FATS) for cluster in truth}
    assert fat_sectors == expected_fat, "FAT sector coverage"
    expected_links = {cluster: chain[i + 1] if i + 1 < len(chain) else 0x0FFFFFFF
                      for chain in chains for i, cluster in enumerate(chain)}
    actual_links = {first + i: first + i + 1 if i + 1 < count else following
                    for first, count, following in runs for i in range(count)}
    assert actual_links == expected_links, "protected FAT links"


def must_fail_oracle(clusters: list[int], sectors: set[int],
                     runs: list[tuple[int, int, int]], chains: list[list[int]]) -> None:
    try:
        assert_oracle(clusters, sectors, runs, chains)
    except AssertionError:
        return
    raise AssertionError("negative control escaped the independent oracle")


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="home-protect-image-") as temp:
        d = Path(temp)
        executable = d / "build-list"
        subprocess.run(["clang", "-std=c11", "-D_XOPEN_SOURCE=700", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=address,undefined", "-I", str(ROOT / "retail/common/include"),
                        str(ROOT / "retail/bootloaderi/source/arm7/homeProtectBuilder.c"),
                        str(ROOT / "tests/home_protect_image_test.c"), "-o", str(executable)], check=True)
        for fragment in (False, True):
            image = d / ("fragmented.img" if fragment else "contiguous.img")
            game, save = make_image(image, fragment)
            truth_game, truth_save, unrelated = read_truth(image)
            assert (game, save) == (truth_game, truth_save)
            result = subprocess.run([str(executable), str(image), str(game[0]), str(save[0])],
                                    check=True, text=True, capture_output=True)
            clusters, sectors, runs = parse_output(result.stdout)
            chains = [game, save]
            assert_oracle(clusters, sectors, runs, chains)
            assert not set(unrelated) & set(clusters)
            # Named negative controls: a lost fragment, a false positive, and
            # omitting the second FAT's sector must each trip the independent oracle.
            must_fail_oracle([c for c in clusters if c != game[1]], sectors, runs, chains)
            must_fail_oracle(clusters + [unrelated[0]], sectors, runs, chains)
            second_fat = {lba for lba in sectors if lba >= FAT_START + FAT_SECTORS}
            must_fail_oracle(clusters, sectors - second_fat, runs, chains)
            wrong_link = runs.copy()
            first, count, _ = wrong_link[0]
            wrong_link[0] = (first, count, unrelated[0])
            must_fail_oracle(clusters, sectors, wrong_link, chains)
            print(f"{image.name}: {len(clusters)} exact clusters, {len(sectors)} FAT sectors, 4/4 oracle controls")
        corrupt = d / "bad-copy.img"
        game, save = make_image(corrupt, True, bad_copy=True)
        result = subprocess.run([str(executable), str(corrupt), str(game[0]), str(save[0])],
                                text=True, capture_output=True)
        assert result.returncode == 15 and "ERROR 5 MAGIC 0" in result.stdout, result
        result = subprocess.run([str(executable), str(corrupt), str(game[0]), str(save[0]), str(FAT_START)],
                                text=True, capture_output=True)
        assert result.returncode == 11 and "ERROR 1 MAGIC 0" in result.stdout, result
        print("bad FAT copy and injected FAT read failure: writes disabled")
        crowded = d / "too-many-runs.img"
        game, save = make_image(crowded, True, too_many_runs=True)
        result = subprocess.run([str(executable), str(crowded), str(game[0]), str(save[0])],
                                text=True, capture_output=True)
        assert result.returncode == 14 and "ERROR 4 MAGIC 0" in result.stdout, result
        print("more than 2048 runs: writes disabled")
        fat16 = d / "fragmented-fat16.img"
        game, save, fat_start, root_start = make_fat16_image(fat16)
        result = subprocess.run([str(executable), str(fat16), str(game[0]), str(save[0])],
                                check=True, text=True, capture_output=True)
        lines = result.stdout.splitlines()
        geom = list(map(int, next(line for line in lines if line.startswith("GEOM ")).split()[1:]))
        assert geom[0] == PART_START and geom[2:8] == [fat_start, 20, 2, 2, root_start + 32, SPC]
        assert geom[8:12] == [5000, 0, root_start, 32]
        runs = [tuple(map(int, line.split()[1:])) for line in lines if line.startswith("RUN ")]
        links = {first + i: first + i + 1 if i + 1 < count else following
                 for first, count, following in runs for i in range(count)}
        expected = {cluster: chain[i + 1] if i + 1 < len(chain) else 0x0FFFFFFF
                    for chain in (game, save) for i, cluster in enumerate(chain)}
        assert links == expected
        result = subprocess.run([str(executable), str(fat16), str(game[0]), str(save[0])],
                                text=True, capture_output=True)
        assert result.returncode == 0
        corrupt16 = d / "bad-fat16-copy.img"
        game, save, _, _ = make_fat16_image(corrupt16, bad_copy=True)
        result = subprocess.run([str(executable), str(corrupt16), str(game[0]), str(save[0])],
                                text=True, capture_output=True)
        assert result.returncode == 15 and "ERROR 5 MAGIC 0" in result.stdout, result
        print("FAT16 fixed-root fragmented image and mismatched copy: pass")


if __name__ == "__main__":
    main()
